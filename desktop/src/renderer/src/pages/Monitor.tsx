import { PageHeader } from "../components/PageHeader";
import { useEngine } from "../engine/EngineContext";

// Texte et couleurs de l'etiquette d'etat d'un travail.
const statusLabel = {
  running: "En cours",
  completed: "Termine",
  error: "Erreur",
  cancelled: "Annule"
} as const;

const statusStyle = {
  running: "border-indigo-200 bg-indigo-50 text-indigo-700",
  completed: "border-green-200 bg-green-50 text-green-700",
  error: "border-red-200 bg-red-50 text-red-700",
  cancelled: "border-amber-200 bg-amber-50 text-amber-700"
} as const;

// Suivi du dernier travail lance : progression, configuration
// (processus x threads) et journal des derniers evenements recus.
export function Monitor() {
  const { currentJob } = useEngine();

  if (!currentJob) {
    return (
      <main className="flex-1 p-8">
        <PageHeader title="Monitor" description="Etat des processus et threads." />
        <section className="rounded-lg border border-slate-200 bg-white p-5">
          <div className="text-sm text-slate-700">Aucun travail actif</div>
          <p className="mt-2 text-sm text-slate-500">Lancez un travail depuis la page Search ou Explorer.</p>
        </section>
      </main>
    );
  }

  const job = currentJob;
  const percent = job.totalFiles > 0 ? Math.round((job.processedFiles / job.totalFiles) * 100) : 0;

  return (
    <main className="flex-1 p-8">
      <PageHeader title="Monitor" description="Etat des processus et threads." />

      <section className="rounded-lg border border-slate-200 bg-white p-5">
        <div className="flex flex-wrap items-center justify-between gap-3">
          <div className="flex flex-wrap items-center gap-3">
            <h2 className="text-sm font-medium text-slate-700">Travail en cours</h2>
            <span className={`rounded-full border px-2 py-0.5 text-xs font-medium ${statusStyle[job.status]}`}>
              {statusLabel[job.status]}
            </span>
            <span className="font-mono text-xs text-slate-600">
              {job.id} · {job.command}
            </span>
          </div>
          <span className="text-sm font-medium text-slate-900">
            {job.processedFiles} / {job.totalFiles || "?"} fichiers
          </span>
        </div>

        <div
          role="progressbar"
          aria-label="Progression du travail"
          aria-valuemin={0}
          aria-valuemax={100}
          aria-valuenow={percent}
          className="mt-3 h-2 overflow-hidden rounded-full bg-slate-200"
        >
          <div className="h-full bg-indigo-600" style={{ width: `${percent}%` }} />
        </div>

        {job.status === "error" && <p className="mt-3 text-sm text-red-700">{job.error}</p>}

        <div className="mt-5 grid gap-4 sm:grid-cols-2 xl:grid-cols-4">
          <div>
            <div className="text-sm text-slate-500">Fichiers traites</div>
            <div className="mt-1 text-2xl font-semibold text-slate-900">{job.processedFiles}</div>
          </div>
          <div>
            <div className="text-sm text-slate-500">Correspondances</div>
            <div className="mt-1 text-2xl font-semibold text-slate-900">{job.totalMatches}</div>
          </div>
          <div>
            <div className="text-sm text-slate-500">Processus</div>
            <div className="mt-1 text-2xl font-semibold text-slate-900">{job.processes}</div>
          </div>
          <div>
            <div className="text-sm text-slate-500">Threads par processus</div>
            <div className="mt-1 text-2xl font-semibold text-slate-900">{job.threads}</div>
          </div>
        </div>
      </section>

      <h2 className="mb-3 mt-6 text-sm font-medium text-slate-700">Workers</h2>
      <section className="rounded-lg border border-slate-200 bg-white p-5">
        <p className="text-sm text-slate-700">
          Configuration : {job.processes} processus x {job.threads} threads = {job.processes * job.threads} workers.
        </p>
        <p className="mt-2 text-sm text-slate-500">
          Le detail de chaque worker (fichier en cours par thread) n'est pas encore disponible : le protocole actuel
          n'envoie aucun evenement par worker.
        </p>
      </section>

      <section className="mt-4 rounded-lg border border-slate-200 bg-white p-5">
        <h2 className="text-sm font-medium text-slate-700">Flux d'evenements</h2>
        {job.events.length === 0 ? (
          <p className="mt-2 text-sm text-slate-500">Aucun evenement.</p>
        ) : (
          <pre className="mt-3 max-h-64 overflow-auto text-xs text-slate-700">
            {job.events.map((item, index) => `${index + 1}: ${JSON.stringify(item)}\n`).join("")}
          </pre>
        )}
      </section>
    </main>
  );
}
