import { contextBridge, ipcRenderer } from "electron";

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

// L'API exposee a la page, et RIEN d'autre (contextIsolation) :
// - send : envoie une commande au moteur (via le processus principal) ;
// - onEvent : ecoute les evenements du moteur ; rend une fonction pour
//   arreter l'ecoute.
const api = {
  engine: {
    send(command: unknown): Promise<{ requestId: string }> {
      return ipcRenderer.invoke("engine:send", command);
    },
    onEvent(listener: (event: EngineEvent) => void): () => void {
      const handler = (_ipcEvent: Electron.IpcRendererEvent, payload: EngineEvent) => listener(payload);
      ipcRenderer.on("engine:event", handler);
      return () => ipcRenderer.removeListener("engine:event", handler);
    }
  }
};

contextBridge.exposeInMainWorld("fileEngine", api);

declare global {
  interface Window {
    fileEngine: typeof api;
  }
}
