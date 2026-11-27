export type EngineEvent =
  | { request_id: string; event: "started" }
  | { request_id: string; event: "progress"; processed_files: number; total_files: number }
  | { request_id: string; event: "match"; file: string; line: number; content: string }
  | { request_id: string; event: "completed"; total_matches: number; processed_files: number }
  | { request_id: string; event: "error"; message: string };

declare global {
  interface Window {
    fileEngine: {
      engine: {
        send(command: unknown): Promise<{ requestId: string }>;
        onEvent(listener: (event: EngineEvent) => void): () => void;
      };
    };
  }
}

