import { ChildProcessWithoutNullStreams, spawn } from "child_process";
import { existsSync, realpathSync } from "fs";
import path from "path";

export type EngineEvent =
  | { request_id: string; event: "started" }
  | { request_id: string; event: "progress"; processed_files: number; total_files: number }
  | { request_id: string; event: "match"; file: string; line: number; content: string }
  | { request_id: string; event: "completed"; total_matches: number; processed_files: number }
  | { request_id: string; event: "error"; message: string }
  // Envoye par le moteur quand un travail a ete arrete par la commande "cancel".
  | { request_id: string; event: "cancelled"; processed_files: number; total_files: number }
  // Commande "analyze" : totaux sur tous les fichiers lus (avant "completed").
  | {
      request_id: string;
      event: "analyze_result";
      files: number;
      total_bytes: number;
      total_lines: number;
      total_words: number;
      binary_files: number;
      unreadable_files: number;
    }
  // Commande "duplicate" : un groupe de fichiers identiques (un evenement par groupe).
  | { request_id: string; event: "duplicate_group"; size: number; paths: string[] }
  // Envoye par le moteur C (handle_scan dans main.c) avec les statistiques du dossier.
  | {
      request_id: string;
      event: "scan_result";
      directory: string;
      directories: number; // nombre de sous-dossiers parcourus
      files: number; // nombre de fichiers trouves
      total_bytes: number; // taille totale des fichiers, en octets
      duration_ms: number; // duree du scan, en millisecondes
    };

// Au-dela de ce nombre, les evenements "match" d'une recherche ne sont plus
// transmis a l'interface. Une recherche peut trouver des millions de lignes :
// les envoyer toutes figerait la fenetre, et personne ne les lit a l'ecran.
// Le total exact reste connu : il arrive dans "completed" (total_matches).
export const MAX_FORWARDED_MATCHES = 1000;

// Le lien entre Electron et le moteur C (processus "main" d'Electron) :
// - start() lance file_engine une seule fois et lit sa sortie ligne par ligne ;
// - send() verifie une commande puis l'ecrit sur l'entree du moteur ;
// - chaque ligne JSON recue est donnee a onEvent (puis envoyee a la fenetre).
export class EngineManager {
  private process: ChildProcessWithoutNullStreams | null = null;
  // Nombre de "match" deja transmis pour le travail en cours. Le moteur
  // traite un travail a la fois : on remet a zero a chaque "started".
  private forwardedMatches = 0;

    // onEvent : appele pour chaque evenement du moteur ; onError : pour les erreurs.
  constructor(
    private readonly onEvent: (event: EngineEvent) => void,
    private readonly onError: (error: Error) => void
  ) {}

    // Trouve l'executable (build/ ou build-mingw/, selon le compilateur), le
    // lance, puis decoupe sa sortie en lignes : une ligne = un evenement JSON.
    // Ce qui arrive sur stderr (diagnostics du moteur) est signale comme erreur.
  start(): void {
    if (this.process) return;

    const executableName = process.platform === "win32" ? "file_engine.exe" : "file_engine";
    const candidates = [
      path.resolve(process.cwd(), "build", "engine", executableName),
      path.resolve(process.cwd(), "build", executableName),
      path.resolve(process.cwd(), "build-mingw", "engine", executableName),
      path.resolve(process.cwd(), "build-mingw", executableName),
      path.resolve(process.cwd(), "..", "build", "engine", executableName),
      path.resolve(process.cwd(), "..", "build-mingw", "engine", executableName),
      path.resolve(process.cwd(), "..", "build-mingw", executableName)
    ];
    const executable = candidates.find((candidate) => existsSync(candidate));

    if (!executable) {
      this.onError(new Error("Moteur C introuvable. Executez d'abord le script de compilation."));
      return;
    }

    const realExecutable = realpathSync(executable);
    this.process = spawn(realExecutable, [], { stdio: ["pipe", "pipe", "pipe"], shell: false });
    this.process.on("error", this.onError);
    this.process.on("close", () => {
      this.process = null;
    });

    let partial = "";
    this.process.stdout.setEncoding("utf8");
    this.process.stdout.on("data", (chunk: string) => {
      partial += chunk;
      let newline = partial.indexOf("\n");
      while (newline >= 0) {
        const line = partial.slice(0, newline).trim();
        partial = partial.slice(newline + 1);
        // Test rapide sans JSON.parse : dans le texte JSON, la cle "event" n'a
        // pas de \ devant ses guillemets, contrairement a un contenu echappe.
        const isMatch = line.includes('"event":"match"');
        if (line && !(isMatch && this.forwardedMatches >= MAX_FORWARDED_MATCHES)) {
          try {
            const event = JSON.parse(line) as EngineEvent;
            if (event.event === "started") this.forwardedMatches = 0;
            if (isMatch) this.forwardedMatches++;
            this.onEvent(event);
          } catch {
            this.onError(new Error("Ligne JSONL invalide recue du moteur."));
          }
        }
        newline = partial.indexOf("\n");
      }
    });

    this.process.stderr.setEncoding("utf8");
    this.process.stderr.on("data", (chunk: string) => {
      this.onError(new Error(`Diagnostic moteur: ${chunk.trim()}`));
    });
  }

    // Verifie la commande venue de la fenetre AVANT de la donner au moteur :
    // la fenetre n'est pas de confiance (champs, types et commandes autorisees).
    // Rend le request_id, ou leve une erreur (renvoyee a la fenetre par l'IPC).
  send(command: unknown): string {
    this.start();
    if (!this.process) {
      throw new Error("Impossible de demarrer le moteur C.");
    }

    if (typeof command !== "object" || command === null) {
      throw new Error("Commande invalide.");
    }
    const candidate = command as Record<string, unknown>;
    if (typeof candidate.request_id !== "string" ||
        typeof candidate.command !== "string" ||
        candidate.request_id.length === 0 ||
        candidate.request_id.length > 128 ||
        candidate.command.length > 64) {
      throw new Error("request_id ou command invalide.");
    }

    const allowed = new Set(["search", "scan", "analyze", "duplicate", "cancel"]);
    if (!allowed.has(candidate.command)) {
      throw new Error("Commande non autorisee.");
    }

    if (candidate.directory !== undefined && typeof candidate.directory !== "string") {
      throw new Error("directory invalide.");
    }
    if (candidate.keyword !== undefined && typeof candidate.keyword !== "string") {
      throw new Error("keyword invalide.");
    }
    if (candidate.case_sensitive !== undefined && typeof candidate.case_sensitive !== "boolean") {
      throw new Error("case_sensitive invalide.");
    }
    if (candidate.processes !== undefined &&
        (!Number.isInteger(candidate.processes) || (candidate.processes as number) < 1)) {
      throw new Error("processes invalide.");
    }
    if (candidate.threads_per_process !== undefined &&
        (!Number.isInteger(candidate.threads_per_process) ||
         (candidate.threads_per_process as number) < 1)) {
      throw new Error("threads_per_process invalide.");
    }

    this.process.stdin.write(`${JSON.stringify(candidate)}\n`);
    return candidate.request_id;
  }

    // Ferme l'entree du moteur : il finit le travail en cours puis s'arrete.
  stop(): void {
    this.process?.stdin.end();
  }
}
