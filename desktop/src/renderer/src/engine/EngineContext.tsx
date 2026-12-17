import { createContext, ReactNode, useCallback, useContext, useEffect, useMemo, useState } from "react";
import type { EngineEvent } from "../types/engine";

export type JobStatus = "running" | "completed" | "error" | "cancelled";
export type EngineCommand = "search" | "scan" | "analyze" | "duplicate";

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
  totalMatches: number;
  matches: Match[];
  events: EngineEvent[];
  error: string;
  startedAt: number;
  // Rempli uniquement quand le moteur envoie l'evenement "scan_result".
  scan?: ScanStats;
}

export interface StartParams {
  command: EngineCommand;
  directory: string;
  keyword: string;
  caseSensitive: boolean;
  processes: number;
  threads: number;
}

interface EngineState {
  jobs: Job[];
  currentJob: Job | null;
  start: (params: StartParams) => Promise<void>;
  cancel: () => Promise<void>;
}

const EngineContext = createContext<EngineState | null>(null);

function applyEvent(job: Job, event: EngineEvent): Job {
  const events = [...job.events, event];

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
      const matches = [...job.matches, { file: event.file, line: event.line, content: event.content }];
      return { ...job, events, matches, totalMatches: matches.length };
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
    default:
      return { ...job, events };
  }
}

export function EngineProvider({ children }: { children: ReactNode }) {
  const [jobs, setJobs] = useState<Job[]>([]);

  // Une seule ecoute pour toute l'application : plus de perte d'evenements.
  useEffect(() => {
    if (!window.fileEngine) return;
    const unsubscribe = window.fileEngine.engine.onEvent((event) => {
      setJobs((current) =>
        current.map((job) => (job.id === event.request_id ? applyEvent(job, event) : job))
      );
    });
    return unsubscribe;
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
      startedAt: Date.now()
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

export function useEngine(): EngineState {
  const context = useContext(EngineContext);
  if (!context) throw new Error("useEngine doit etre utilise dans <EngineProvider>.");
  return context;
}
