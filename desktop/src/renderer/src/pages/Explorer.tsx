import { FormEvent, useState } from "react";
import { PageHeader } from "../components/PageHeader";
import { EngineCommand, latestJobOf, MAX_DUPLICATE_GROUPS, useEngine } from "../engine/EngineContext";
import { formatBytes, formatCount } from "../engine/summary";

// Les trois commandes lancees depuis cette page.
const EXPLORER_COMMANDS: EngineCommand[] = ["scan", "analyze", "duplicate"];

const actionLabel: Record<string, string> = {
  scan: "Parcours",
  analyze: "Analyse",
  duplicate: "Recherche de doublons"
};

// Page Explorer : trois actions sur un dossier (parcours, analyse, doublons)
// et l'affichage du dernier resultat de chacune.
export function Explorer() {
  // Le contexte partage avec Search, Monitor, etc. : c'est lui qui parle au moteur C.
  const { jobs, currentJob, start, cancel } = useEngine();
  const [directory, setDirectory] = useState("");
  const [threads, setThreads] = useState(4);
  const [formError, setFormError] = useState("");

  // Le moteur fait un travail a la fois, quelle que soit la page qui l'a lance.
  const running = currentJob?.status === "running";
  // Le travail en cours n'est suivi ici que s'il vient de cette page.
  const activeJob = currentJob && EXPLORER_COMMANDS.includes(currentJob.command) ? currentJob : null;

  // Chaque section affiche le dernier resultat de SA commande.
  const scanJob = latestJobOf(jobs, ["scan"]);
  const analyzeJob = latestJobOf(jobs, ["analyze"]);
  const duplicateJob = latestJobOf(jobs, ["duplicate"]);

    // Lance une des trois commandes sur le dossier saisi.
  async function launch(command: EngineCommand) {
    if (!directory.trim()) {
      setFormError("Entrez un repertoire.");
      return;
    }
    setFormError("");
    // keyword et processes ne servent pas ici, mais StartParams les exige.
    // threads sert a "analyze" (les fichiers sont repartis entre ces threads).
    await start({
      command,
      directory: directory.trim(),
      keyword: "",
      caseSensitive: false,
      processes: 1,
      threads: Math.max(1, threads)
    });
  }

    // Touche Entree dans le formulaire.
  function submit(event: FormEvent) {
    event.preventDefault();
    void launch("scan"); // Entree dans le champ = Parcourir
  }

  const percent =
    activeJob && activeJob.totalFiles > 0
      ? Math.round((activeJob.processedFiles / activeJob.totalFiles) * 100)
      : 0;

  return (
    <main className="flex-1 p-8">
      <PageHeader title="Explorer" description="Parcourir, analyser un repertoire et trouver ses doublons." />

      <form onSubmit={submit} className="rounded-lg border border-slate-200 bg-white p-5">
        <label className="block text-sm font-medium text-slate-700" htmlFor="directory">
          Repertoire
        </label>
        <input
          id="directory"
          value={directory}
          onChange={(event) => setDirectory(event.target.value)}
          className="mt-2 w-full rounded-md border border-slate-300 px-3 py-2"
          placeholder="C:\Users\...\dossier"
        />

        <div className="mt-4 flex flex-wrap items-end justify-between gap-4">
          <div className="w-40">
            <label className="block text-sm font-medium text-slate-700" htmlFor="explorer-threads">
              Threads (analyse)
            </label>
            <input
              id="explorer-threads"
              type="number"
              min={1}
              value={threads}
              onChange={(event) => setThreads(Number(event.target.value))}
              className="mt-2 w-full rounded-md border border-slate-300 px-3 py-2"
            />
          </div>
          <div className="flex flex-wrap gap-2">
            <button
              type="button"
              onClick={cancel}
              disabled={!running || !activeJob}
              className="rounded-md border border-slate-300 px-4 py-2 text-sm text-slate-700 disabled:opacity-50"
            >
              Annuler
            </button>
            <button
              type="submit"
              disabled={running}
              className="rounded-md bg-indigo-600 px-4 py-2 text-sm text-white hover:bg-indigo-700 disabled:opacity-50"
            >
              Parcourir
            </button>
            <button
              type="button"
              onClick={() => void launch("analyze")}
              disabled={running}
              className="rounded-md bg-indigo-600 px-4 py-2 text-sm text-white hover:bg-indigo-700 disabled:opacity-50"
            >
              Analyser
            </button>
            <button
              type="button"
              onClick={() => void launch("duplicate")}
              disabled={running}
              className="rounded-md bg-indigo-600 px-4 py-2 text-sm text-white hover:bg-indigo-700 disabled:opacity-50"
            >
              Doublons
            </button>
          </div>
        </div>
        {running && !activeJob && (
          <p className="mt-3 text-sm text-slate-500">Un autre travail est en cours (page Search) : attendez sa fin.</p>
        )}
      </form>

      {formError && (
        <div className="mt-4 rounded-md border border-red-200 bg-red-50 p-3 text-sm text-red-700">{formError}</div>
      )}

      {activeJob?.status === "running" && (
        <div className="mt-4 rounded-md border border-indigo-200 bg-indigo-50 p-3 text-sm text-indigo-700">
          <div className="flex justify-between gap-2">
            <span>{actionLabel[activeJob.command]} en cours...</span>
            <span>
              {activeJob.processedFiles} / {activeJob.totalFiles || "?"} fichiers
            </span>
          </div>
          <div className="mt-2 h-2 overflow-hidden rounded-full bg-indigo-200">
            <div className="h-full bg-indigo-700" style={{ width: `${percent}%` }} />
          </div>
        </div>
      )}
      {activeJob?.status === "cancelled" && (
        <div className="mt-4 rounded-md border border-amber-200 bg-amber-50 p-3 text-sm text-amber-700">
          {actionLabel[activeJob.command]} annule(e) apres {activeJob.processedFiles} fichier(s).
        </div>
      )}
      {activeJob?.status === "error" && (
        <div className="mt-4 rounded-md border border-red-200 bg-red-50 p-3 text-sm text-red-700">{activeJob.error}</div>
      )}

      {/* scanJob.scan est rempli par l'evenement "scan_result" du moteur (voir EngineContext). */}
      {scanJob?.scan && (
        <section className="mt-4 rounded-lg border border-slate-200 bg-white p-5">
          <h2 className="text-sm font-medium text-slate-700">Parcours</h2>
          <p className="mt-1 break-all text-sm text-slate-500">{scanJob.scan.directory}</p>
          <div className="mt-4 grid grid-cols-2 gap-4 md:grid-cols-4">
            <Stat label="Dossiers" value={formatCount(scanJob.scan.directories)} />
            <Stat label="Fichiers" value={formatCount(scanJob.scan.files)} />
            <Stat label="Taille totale" value={formatBytes(scanJob.scan.totalBytes)} />
            <Stat label="Duree" value={`${scanJob.scan.durationMs.toFixed(1)} ms`} />
          </div>
        </section>
      )}

      {/* analyzeJob.analysis est rempli par l'evenement "analyze_result". */}
      {analyzeJob?.analysis && (
        <section className="mt-4 rounded-lg border border-slate-200 bg-white p-5">
          <h2 className="text-sm font-medium text-slate-700">Analyse</h2>
          <p className="mt-1 break-all text-sm text-slate-500">
            {analyzeJob.directory} · {analyzeJob.threads} thread(s)
          </p>
          <div className="mt-4 grid grid-cols-2 gap-4 md:grid-cols-3">
            <Stat label="Fichiers lus" value={formatCount(analyzeJob.analysis.files)} />
            <Stat label="Lignes" value={formatCount(analyzeJob.analysis.totalLines)} />
            <Stat label="Mots" value={formatCount(analyzeJob.analysis.totalWords)} />
            <Stat label="Taille" value={formatBytes(analyzeJob.analysis.totalBytes)} />
            <Stat label="Fichiers binaires" value={formatCount(analyzeJob.analysis.binaryFiles)} />
            <Stat label="Illisibles" value={formatCount(analyzeJob.analysis.unreadableFiles)} />
          </div>
        </section>
      )}

      {/* Les groupes viennent des evenements "duplicate_group", le total de "completed". */}
      {duplicateJob?.status === "completed" && (
        <section className="mt-4 rounded-lg border border-slate-200 bg-white p-5">
          <div className="flex flex-wrap justify-between gap-2">
            <h2 className="text-sm font-medium text-slate-700">Doublons</h2>
            <span className="text-sm text-slate-500">
              {formatCount(duplicateJob.totalMatches)} fichier(s) en trop dans{" "}
              {formatCount(duplicateJob.duplicateGroupCount)} groupe(s)
            </span>
          </div>
          <p className="mt-1 break-all text-sm text-slate-500">{duplicateJob.directory}</p>
          {duplicateJob.duplicateGroupCount === 0 ? (
            <p className="mt-3 text-sm text-slate-500">Aucun fichier identique.</p>
          ) : (
            <div className="mt-3 max-h-96 space-y-3 overflow-auto">
              {duplicateJob.duplicateGroups.map((group, index) => (
                <div key={index} className="rounded-md border border-slate-200 p-3">
                  <div className="text-xs font-medium text-slate-600">
                    {group.paths.length} fichiers identiques · {formatBytes(group.size)} chacun
                  </div>
                  <ul className="mt-2 space-y-1">
                    {group.paths.map((file) => (
                      <li key={file} className="break-all font-mono text-xs text-slate-800">
                        {file}
                      </li>
                    ))}
                  </ul>
                </div>
              ))}
              {duplicateJob.duplicateGroupCount > MAX_DUPLICATE_GROUPS && (
                <p className="text-sm text-slate-500">
                  Affichage limite aux {MAX_DUPLICATE_GROUPS} premiers groupes.
                </p>
              )}
            </div>
          )}
        </section>
      )}
    </main>
  );
}

// Petite carte pour afficher une statistique.
function Stat({ label, value }: { label: string; value: string }) {
  return (
    <div className="rounded-md border border-slate-200 p-3">
      <div className="text-xs uppercase text-slate-500">{label}</div>
      <div className="mt-1 text-lg font-semibold text-slate-900">{value}</div>
    </div>
  );
}
