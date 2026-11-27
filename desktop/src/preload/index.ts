import { contextBridge, ipcRenderer } from "electron";

export type EngineEvent =
  | { request_id: string; event: "started" }
  | { request_id: string; event: "progress"; processed_files: number; total_files: number }
  | { request_id: string; event: "match"; file: string; line: number; content: string }
  | { request_id: string; event: "completed"; total_matches: number; processed_files: number }
  | { request_id: string; event: "error"; message: string };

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
