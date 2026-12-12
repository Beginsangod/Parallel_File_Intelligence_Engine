import { FormEvent, useState } from "react";
import { PageHeader } from "../components/PageHeader";
import { useEngine } from "../engine/EngineContext";

export function Search() {
  const { currentJob, start, cancel } = useEngine();
  const [directory, setDirectory] = useState("");
  const [keyword, setKeyword] = useState("");
  const [processes, setProcesses] = useState(2);
  const [threads, setThreads] = useState(2);
  const [caseSensitive, setCaseSensitive] = useState(false);
  const [formError, setFormError] = useState("");

  const running = currentJob?.status === "running";

  async function submit(event: FormEvent) {
    event.preventDefault();
    if (!directory.trim()) {
      setFormError("Entrez un repertoire.");
      return;
    }
    if (!keyword.trim()) {
      setFormError("Entrez un mot ou une expression.");
      return;
    }
    setFormError("");
    await start({
      command: "search",
      directory: directory.trim(),
      keyword: keyword.trim(),
      caseSensitive,
      processes: Math.max(1, processes),
      threads: Math.max(1, threads)
    });
  }

  const percent =
    currentJob && currentJob.totalFiles > 0
      ? Math.round((currentJob.processedFiles / currentJob.totalFiles) * 100)
      : 0;

  return (
    <main className="flex-1 p-8">
      <PageHeader title="Search" description="Rechercher un mot dans les fichiers d'un repertoire." />

      <form onSubmit={submit} className="rounded-lg border border-slate-200 bg-white p-5">
        <label className="block text-sm font-medium text-slate-700" htmlFor="directory">
          Repertoire
        </label>
        <input
          id="directory"
          value={directory}
          onChange={(event) => setDirectory(event.target.value)}
          className="mt-2 w-full rounded-md border border-slate-300 px-3 py-2"
          placeholder="C:\Users\...\logs"
        />

        <div className="mt-4 flex flex-wrap gap-4">
          <div className="min-w-[220px] flex-1">
            <label className="block text-sm font-medium text-slate-700" htmlFor="keyword">
              Mot a rechercher
            </label>
            <input
              id="keyword"
              value={keyword}
              onChange={(event) => setKeyword(event.target.value)}
              className="mt-2 w-full rounded-md border border-slate-300 px-3 py-2"
              placeholder="ERROR"
            />
          </div>
          <div className="w-28">
            <label className="block text-sm font-medium text-slate-700" htmlFor="processes">
              Processus
            </label>
            <input
              id="processes"
              type="number"
              min={1}
              value={processes}
              onChange={(event) => setProcesses(Number(event.target.value))}
              className="mt-2 w-full rounded-md border border-slate-300 px-3 py-2"
            />
          </div>
          <div className="w-40">
            <label className="block text-sm font-medium text-slate-700" htmlFor="threads">
              Threads / processus
            </label>
            <input
              id="threads"
              type="number"
              min={1}
              value={threads}
              onChange={(event) => setThreads(Number(event.target.value))}
              className="mt-2 w-full rounded-md border border-slate-300 px-3 py-2"
            />
          </div>
        </div>

        <div className="mt-5 flex flex-wrap items-center justify-between gap-4">
          <label className="flex items-center gap-2 text-sm text-slate-700">
            <input
              type="checkbox"
              checked={caseSensitive}
              onChange={(event) => setCaseSensitive(event.target.checked)}
            />
            Respecter la casse
          </label>
          <div className="flex gap-2">
            <button
              type="button"
              onClick={cancel}
              disabled={!running}
              className="rounded-md border border-slate-300 px-4 py-2 text-sm text-slate-700 disabled:opacity-50"
            >
              Annuler
            </button>
            <button
              type="submit"
              disabled={running}
              className="rounded-md bg-indigo-600 px-4 py-2 text-sm text-white hover:bg-indigo-700 disabled:opacity-50"
            >
              Rechercher
            </button>
          </div>
        </div>
      </form>

      {formError && (
        <div className="mt-4 rounded-md border border-red-200 bg-red-50 p-3 text-sm text-red-700">{formError}</div>
      )}

      {currentJob && currentJob.status === "running" && (
        <div className="mt-4 rounded-md border border-indigo-200 bg-indigo-50 p-3 text-sm text-indigo-700">
          <div className="flex justify-between gap-2">
            <span>Recherche en cours...</span>
            <span>
              {currentJob.processedFiles} / {currentJob.totalFiles || "?"} fichiers
            </span>
          </div>
          <div className="mt-2 h-2 overflow-hidden rounded-full bg-indigo-200">
            <div className="h-full bg-indigo-700" style={{ width: `${percent}%` }} />
          </div>
        </div>
      )}
      {currentJob?.status === "completed" && (
        <div className="mt-4 rounded-md border border-green-200 bg-green-50 p-3 text-sm text-green-700">
          Recherche terminee : {currentJob.totalMatches} correspondance(s) dans {currentJob.processedFiles} fichier(s).
        </div>
      )}
      {currentJob?.status === "cancelled" && (
        <div className="mt-4 rounded-md border border-amber-200 bg-amber-50 p-3 text-sm text-amber-700">
          Recherche annulee.
        </div>
      )}
      {currentJob?.status === "error" && (
        <div className="mt-4 rounded-md border border-red-200 bg-red-50 p-3 text-sm text-red-700">
          {currentJob.error}
        </div>
      )}

      <div className="mt-4 rounded-lg border border-slate-200 bg-white p-4">
        <div className="flex justify-between text-sm font-medium text-slate-700">
          <span>Resultats</span>
          <span className="font-normal text-slate-500">
            {currentJob ? `${currentJob.matches.length} correspondance(s)` : ""}
          </span>
        </div>
        {!currentJob || currentJob.matches.length === 0 ? (
          <p className="mt-2 text-sm text-slate-500">Aucun resultat.</p>
        ) : (
          <div className="mt-3 max-h-96 overflow-auto rounded-md border border-slate-200">
            <table className="w-full border-separate border-spacing-0 text-left text-sm">
              <thead>
                <tr className="bg-slate-50 text-xs text-slate-600">
                  <th className="w-1/4 px-3 py-2 font-medium">Fichier</th>
                  <th className="w-16 px-3 py-2 text-right font-medium">Ligne</th>
                  <th className="px-3 py-2 font-medium">Contenu</th>
                </tr>
              </thead>
              <tbody>
                {currentJob.matches.map((item, index) => (
                  <tr key={index}>
                    <td className="border-t border-slate-100 px-3 py-2 font-mono text-xs">{item.file}</td>
                    <td className="border-t border-slate-100 px-3 py-2 text-right">{item.line}</td>
                    <td className="border-t border-slate-100 px-3 py-2 font-mono text-xs">{item.content}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </div>
    </main>
  );
}
