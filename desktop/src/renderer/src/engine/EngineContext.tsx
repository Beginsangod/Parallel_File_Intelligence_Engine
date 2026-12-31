import { createContext, ReactNode, useCallback, useContext, useEffect, useMemo, useRef, useState } from "react";
import type { EngineEvent } from "../types/engine";

export type JobStatus = "running" | "completed" | "error" | "cancelled";
export type EngineCommand = "search" | "scan" | "analyze" | "duplicate";

// Limites de ce qu'on garde en memoire pour chaque travail. Le moteur peut
// envoyer des centaines de milliers d'evenements : tout garder ferait grossir
// la memoire et ralentirait chaque rafraichissement de l'ecran.
// (Le processus principal d'Electron ne transmet deja que les 1000 premiers
// "match" d'une recherche : voir MAX_FORWARDED_MATCHES dans engine-manager.ts.)
export const MAX_DISPLAYED_MATCHES = 1000; // correspondances affichees dans Search
export const MAX_LOGGED_EVENTS = 200;      // derniers evenements du journal (Monitor)
export const MAX_DUPLICATE_GROUPS = 500;   // groupes de doublons affiches dans Explorer

// L'ecran est rafraichi au plus toutes les 100 ms : les evenements recus
// entre-temps sont appliques d'un coup (un seul rendu React au lieu d'un par evenement).
const FLUSH_INTERVAL_MS = 100;

export interface Match {
  file: string;
  line: number;
  content: string;
}

// Statistiques renvoyees par la commande "scan" (page Explorer).
export interface ScanStats {
  directory: string;
  directories: number;
  files: number;
  totalBytes: number;
  durationMs: number;
}

// Totaux renvoyes par la commande "analyze" (evenement "analyze_result").
export interface AnalysisStats {
  files: number;
  totalBytes: number;
  totalLines: number;
  totalWords: number;
  binaryFiles: number;
  unreadableFiles: number;
}

// Un groupe de fichiers identiques (evenement "duplicate_group").
export interface DuplicateGroup {
  size: number;
  paths: string[];
}

export interface Job {
  id: string;
  command: EngineCommand;
  directory: string;
  keyword: string;
  processes: number;
  threads: number;
  status: JobStatus;
  processedFiles: number;
  totalFiles: number;
  // Pendant la recherche : nombre de "match" recus. A la fin : total exact
  // envoye par le moteur dans "completed" (peut depasser matches.length).
  // Pour "duplicate" : nombre de fichiers en trop.
  totalMatches: number;
  matches: Match[];          // au plus MAX_DISPLAYED_MATCHES
  events: EngineEvent[];     // les MAX_LOGGED_EVENTS derniers
  error: string;
  startedAt: number;
  // Rempli uniquement quand le moteur envoie l'evenement "scan_result".
  scan?: ScanStats;
  // Rempli uniquement quand le moteur envoie l'evenement "analyze_result".
  analysis?: AnalysisStats;
  duplicateGroups: DuplicateGroup[]; // au plus MAX_DUPLICATE_GROUPS
  duplicateGroupCount: number;       // nombre total de groupes recus
}

// Ce qu'une page donne a start() pour lancer un travail.
export interface StartParams {
  command: EngineCommand;
  directory: string;
  keyword: string;
  caseSensitive: boolean;
  processes: number;
  threads: number;
}

// Ce que useEngine() rend aux pages.
interface EngineState {
  jobs: Job[];
  currentJob: Job | null;
  start: (params: StartParams) => Promise<void>;
  cancel: () => Promise<void>;
}

const EngineContext = createContext<EngineState | null>(null);

// Ajoute un element a la fin d'une liste en ne gardant que les `max` derniers.
function appendLast<T>(list: T[], item: T, max: number): T[] {
  const next = list.length >= max ? list.slice(list.length - max + 1) : list.slice();
  next.push(item);
  return next;
}

// Le dernier travail lance parmi certaines commandes (ou null).
// Ex. latestJobOf(jobs, ["search"]) : la page Search n'affiche que les recherches,
// meme si un scan a ete lance depuis Explorer apres.
export function latestJobOf(jobs: Job[], commands: EngineCommand[]): Job | null {
  for (let i = jobs.length - 1; i >= 0; i--) {
    if (commands.includes(jobs[i].command)) return jobs[i];
  }
  return null;
}

// Calcule le nouvel etat d'un travail apres un evenement du moteur.
// Ne modifie jamais `job` : rend une copie (React detecte ainsi le changement).
function applyEvent(job: Job, event: EngineEvent): Job {
  const events = appendLast(job.events, event, MAX_LOGGED_EVENTS);

  // Annulation : le bouton "Annuler" passe le job en "cancelled" tout de suite,
  // sans attendre le moteur. Le moteur peut encore envoyer quelques
  // progress/match deja en route : on les garde dans le journal (events),
  // mais ils ne doivent pas changer le statut. Seul "cancelled" compte encore.
  if (job.status === "cancelled" && event.event !== "cancelled") {
    return { ...job, events };
  }

  switch (event.event) {
    case "progress":
      return { ...job, events, processedFiles: event.processed_files, totalFiles: event.total_files };
    case "match": {
      // On compte toujours, mais on ne garde que les MAX_DISPLAYED_MATCHES premiers.
      const matches =
        job.matches.length < MAX_DISPLAYED_MATCHES
          ? [...job.matches, { file: event.file, line: event.line, content: event.content }]
          : job.matches;
      return { ...job, events, matches, totalMatches: job.totalMatches + 1 };
    }
    case "completed":
      return {
        ...job,
        events,
        status: "completed",
        processedFiles: event.processed_files,
        totalMatches: event.total_matches
      };
    case "error":
      return { ...job, events, status: "error", error: event.message };
    case "cancelled":
      // Confirmation du moteur : il s'est arrete apres processed_files fichiers.
      return {
        ...job,
        events,
        status: "cancelled",
        processedFiles: event.processed_files,
        totalFiles: event.total_files
      };
    case "scan_result":
      // On convertit les noms du protocole (snake_case) vers ceux de l'interface (camelCase).
      // Le statut "completed" arrive juste apres, dans un evenement separe.
      return {
        ...job,
        events,
        scan: {
          directory: event.directory,
          directories: event.directories,
          files: event.files,
          totalBytes: event.total_bytes,
          durationMs: event.duration_ms
        }
      };
    case "analyze_result":
      return {
        ...job,
        events,
        analysis: {
          files: event.files,
          totalBytes: event.total_bytes,
          totalLines: event.total_lines,
          totalWords: event.total_words,
          binaryFiles: event.binary_files,
          unreadableFiles: event.unreadable_files
        }
      };
    case "duplicate_group": {
      const duplicateGroups =
        job.duplicateGroups.length < MAX_DUPLICATE_GROUPS
          ? [...job.duplicateGroups, { size: event.size, paths: event.paths }]
          : job.duplicateGroups;
      return { ...job, events, duplicateGroups, duplicateGroupCount: job.duplicateGroupCount + 1 };
    }
    default:
      return { ...job, events };
  }
}

// Applique d'un coup tous les evenements recus depuis le dernier rafraichissement.
function applyBatch(jobs: Job[], batch: EngineEvent[]): Job[] {
  const byJob = new Map<string, EngineEvent[]>();
  for (const event of batch) {
    const list = byJob.get(event.request_id);
    if (list) list.push(event);
    else byJob.set(event.request_id, [event]);
  }
  return jobs.map((job) => {
    const events = byJob.get(job.id);
    if (!events) return job;
    let next = job;
    for (const event of events) next = applyEvent(next, event); // dans l'ordre d'arrivee
    return next;
  });
}

// Garde la liste des travaux et parle au moteur. Place autour de toute
// l'application (App.tsx), il est partage par toutes les pages.
export function EngineProvider({ children }: { children: ReactNode }) {
  const [jobs, setJobs] = useState<Job[]>([]);
  // Evenements recus mais pas encore appliques (vides toutes les FLUSH_INTERVAL_MS).
  const pending = useRef<EngineEvent[]>([]);

  // Une seule ecoute pour toute l'application : plus de perte d'evenements.
  useEffect(() => {
    if (!window.fileEngine) return;
    const unsubscribe = window.fileEngine.engine.onEvent((event) => {
      pending.current.push(event);
    });
    const timer = window.setInterval(() => {
      if (pending.current.length === 0) return;
      const batch = pending.current;
      pending.current = [];
      setJobs((current) => applyBatch(current, batch));
    }, FLUSH_INTERVAL_MS);
    return () => {
      unsubscribe();
      window.clearInterval(timer);
    };
  }, []);

  const start = useCallback(async (params: StartParams) => {
    const id = `req-${Date.now()}`;
    const job: Job = {
      id,
      command: params.command,
      directory: params.directory,
      keyword: params.keyword,
      processes: params.processes,
      threads: params.threads,
      status: "running",
      processedFiles: 0,
      totalFiles: 0,
      totalMatches: 0,
      matches: [],
      events: [],
      error: "",
      startedAt: Date.now(),
      duplicateGroups: [],
      duplicateGroupCount: 0
    };
    setJobs((current) => [...current, job]);

    try {
      await window.fileEngine.engine.send({
        request_id: id,
        command: params.command,
        directory: params.directory,
        keyword: params.keyword,
        case_sensitive: params.caseSensitive,
        processes: params.processes,
        threads_per_process: params.threads
      });
    } catch (error) {
      const message = error instanceof Error ? error.message : "Erreur inconnue.";
      setJobs((current) =>
        current.map((item) => (item.id === id ? { ...item, status: "error", error: message } : item))
      );
    }
  }, []);

  const currentJob = jobs.length > 0 ? jobs[jobs.length - 1] : null;

  // Le moteur traite un travail a la fois : celui en cours est toujours le dernier lance.
  const cancel = useCallback(async () => {
    if (!currentJob || currentJob.status !== "running") return;
    const id = currentJob.id;
    setJobs((current) => current.map((item) => (item.id === id ? { ...item, status: "cancelled" } : item)));
    try {
      // Voir docs/PROTOCOL.md : on renvoie le request_id du travail a arreter,
      // avec la commande "cancel". Le moteur repond par l'evenement "cancelled".
      await window.fileEngine.engine.send({ request_id: id, command: "cancel" });
    } catch {
      // On ignore : le travail est deja marque comme annule dans l'interface.
      // (Si le moteur avait deja fini, il repond "error", ignore aussi : voir applyEvent.)
    }
  }, [currentJob]);

  const value = useMemo(() => ({ jobs, currentJob, start, cancel }), [jobs, currentJob, start, cancel]);

  return <EngineContext.Provider value={value}>{children}</EngineContext.Provider>;
}

// Utilise par les pages pour lire les travaux et lancer/annuler un travail.
export function useEngine(): EngineState {
  const context = useContext(EngineContext);
  if (!context) throw new Error("useEngine doit etre utilise dans <EngineProvider>.");
  return context;
}
