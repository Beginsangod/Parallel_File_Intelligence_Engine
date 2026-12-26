import { FormEvent, useState } from "react";
import { PageHeader } from "../components/PageHeader";
import { useEngine } from "../engine/EngineContext";

// Transforme un nombre d'octets en texte lisible : 1536 -> "1.5 Ko".
function formatBytes(bytes: number): string {
  const units = ["octets", "Ko", "Mo", "Go", "To"];
  let value = bytes;
  let unit = 0;
  while (value >= 1024 && unit < units.length - 1) {
    value /= 1024;
    unit++;
  }
  return `${unit === 0 ? value : value.toFixed(1)} ${units[unit]}`;
}

export function Explorer() {
  // Le contexte partage avec Search, Monitor, etc. : c'est lui qui parle au moteur C.
  const { currentJob, start } = useEngine();
  const [directory, setDirectory] = useState("");
  const [formError, setFormError] = useState("");

  // currentJob est le dernier travail lance, quelle que soit la page.
  // On ne l'affiche ici que si c'est un scan, sinon on montrerait une recherche.
  const scanJob = currentJob?.command === "scan" ? currentJob : null;
  const running = currentJob?.status === "running";

  async function submit(event: FormEvent) {
    event.preventDefault();
    if (!directory.trim()) {
      setFormError("Entrez un repertoire.");
      return;
    }
    setFormError("");

    // Envoie {"command":"scan","directory":...} au moteur (voir docs/PROTOCOL.md).
    // keyword, processes et threads ne servent pas au scan, mais StartParams les exige.
    await start({
      command: "scan",
      directory: directory.trim(),
      keyword: "",
      caseSensitive: false,
      processes: 1,
      threads: 1
    });
  }

  return (
    <main className="flex-1 p-8">
      <PageHeader title="Explorer" description="Selectionnez un repertoire a parcourir." />

      <form onSubmit={submit} className="rounded-lg border border-slate-200 bg-white p-5">
        <label className="block text-sm font-medium text-slate-700" htmlFor="directory">
          Repertoire
        </label>
        <div className="mt-2 flex gap-2">
          <input
            id="directory"
            value={directory}
            onChange={(event) => setDirectory(event.target.value)}
            className="flex-1 rounded-md border border-slate-300 px-3 py-2"
            placeholder="C:\Users\...\dossier"
          />
          <button
            type="submit"
            disabled={running}
            className="rounded-md bg-indigo-600 px-4 py-2 text-sm text-white hover:bg-indigo-700 disabled:opacity-50"
          >
            Parcourir
          </button>
        </div>
      </form>

      {formError && (
        <div className="mt-4 rounded-md border border-red-200 bg-red-50 p-3 text-sm text-red-700">{formError}</div>
      )}

      {scanJob?.status === "running" && (
        <div className="mt-4 rounded-md border border-indigo-200 bg-indigo-50 p-3 text-sm text-indigo-700">
          Parcours en cours...
        </div>
      )}

      {scanJob?.status === "error" && (
        <div className="mt-4 rounded-md border border-red-200 bg-red-50 p-3 text-sm text-red-700">
          {scanJob.error}
        </div>
      )}

      {/* scanJob.scan est rempli par l'evenement "scan_result" du moteur (voir EngineContext). */}
      {scanJob?.scan && (
        <section className="mt-4 rounded-lg border border-slate-200 bg-white p-5">
          <p className="break-all text-sm text-slate-500">{scanJob.scan.directory}</p>
          <div className="mt-4 grid grid-cols-2 gap-4 md:grid-cols-4">
            <Stat label="Dossiers" value={String(scanJob.scan.directories)} />
            <Stat label="Fichiers" value={String(scanJob.scan.files)} />
            <Stat label="Taille totale" value={formatBytes(scanJob.scan.totalBytes)} />
            <Stat label="Duree" value={`${scanJob.scan.durationMs.toFixed(1)} ms`} />
          </div>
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
