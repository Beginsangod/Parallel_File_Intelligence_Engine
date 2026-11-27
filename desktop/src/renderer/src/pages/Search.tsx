import { FormEvent, useState } from "react";
import { PageHeader } from "../components/PageHeader";
import type { EngineEvent } from "../types/engine";

export function Search() {
  const [keyword, setKeyword] = useState("");
  const [status, setStatus] = useState<"idle" | "loading" | "success" | "error">("idle");
  const [message, setMessage] = useState("");
  const [events, setEvents] = useState<EngineEvent[]>([]);

  async function submit(event: FormEvent) {
    event.preventDefault();
    if (!keyword.trim()) {
      setStatus("error");
      setMessage("Entrez un mot ou une expression.");
      return;
    }

    setStatus("loading");
    setMessage("Connexion au moteur...");
    setEvents([]);
    const unsubscribe = window.fileEngine.engine.onEvent((payload) => {
      setEvents((current) => [...current, payload]);
      if (payload.event === "completed") setStatus("success");
      if (payload.event === "error") {
        setStatus("error");
        setMessage(payload.message);
      }
    });

    try {
      await window.fileEngine.engine.send({
        request_id: `req-${Date.now()}`,
        command: "search",
        directory: "",
        keyword: keyword.trim(),
        case_sensitive: false,
        processes: 1,
        threads_per_process: 1
      });
    } catch (error) {
      setStatus("error");
      setMessage(error instanceof Error ? error.message : "Erreur inconnue.");
    } finally {
      window.setTimeout(unsubscribe, 500);
    }
  }

  return (
    <main className="flex-1 p-8">
      <PageHeader title="Search" description="Envoyer une commande JSONL minimale au moteur." />
      <form onSubmit={submit} className="rounded-lg border border-slate-200 bg-white p-5">
        <label className="block text-sm font-medium text-slate-700" htmlFor="keyword">
          Mot a rechercher
        </label>
        <div className="mt-2 flex gap-2">
          <input
            id="keyword"
            value={keyword}
            onChange={(event) => setKeyword(event.target.value)}
            className="flex-1 rounded-md border border-slate-300 px-3 py-2"
            placeholder="ERROR"
          />
          <button type="submit" className="rounded-md bg-slate-900 px-4 py-2 text-sm text-white">
            Rechercher
          </button>
        </div>
      </form>
      {status !== "idle" && (
        <div className={`mt-4 rounded-md p-3 text-sm ${
          status === "error" ? "border border-red-200 bg-red-50 text-red-700" :
          status === "loading" ? "border border-blue-200 bg-blue-50 text-blue-700" :
          "border border-green-200 bg-green-50 text-green-700"
        }`}>
          {status === "success" ? "Commande terminee." : message}
        </div>
      )}
      <div className="mt-4 rounded-lg border border-slate-200 bg-white p-4">
        <div className="text-sm font-medium text-slate-700">Evenements</div>
        {events.length === 0 ? (
          <p className="mt-2 text-sm text-slate-500">Aucun evenement.</p>
        ) : (
          <pre className="mt-3 max-h-64 overflow-auto text-xs text-slate-700">
            {events.map((item, index) => `${index + 1}: ${JSON.stringify(item)}\n`).join("")}
          </pre>
        )}
      </div>
    </main>
  );
}
