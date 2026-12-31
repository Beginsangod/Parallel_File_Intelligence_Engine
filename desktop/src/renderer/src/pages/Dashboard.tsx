import { PageHeader } from "../components/PageHeader";
import { useEngine } from "../engine/EngineContext";
import { jobSummary } from "../engine/summary";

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

// Vue d'ensemble : totaux calcules sur tous les travaux, et les 5 derniers travaux.
export function Dashboard() {
  const { jobs } = useEngine();

  const directories = new Set(jobs.map((job) => job.directory)).size;
  const files = jobs.reduce((sum, job) => sum + job.processedFiles, 0);
  const matches = jobs
    .filter((job) => job.command === "search")
    .reduce((sum, job) => sum + job.totalMatches, 0);
  const duplicates = jobs
    .filter((job) => job.command === "duplicate")
    .reduce((sum, job) => sum + job.totalMatches, 0);

  const stats: [string, number][] = [
    ["Repertoires", directories],
    ["Fichiers analyses", files],
    ["Correspondances", matches],
    ["Doublons", duplicates]
  ];

  const lastJobs = [...jobs].reverse().slice(0, 5);

  return (
    <main className="flex-1 p-8">
      <PageHeader title="Dashboard" description="Vue d'ensemble locale des analyses." />

      {jobs.length === 0 && (
        <div className="mb-4 rounded-md border border-amber-200 bg-amber-50 p-3 text-sm text-amber-800">
          Aucune analyse n'a encore ete executee.
        </div>
      )}

      <div className="grid gap-4 sm:grid-cols-2 xl:grid-cols-4">
        {stats.map(([label, value]) => (
          <article key={label} className="rounded-lg border border-slate-200 bg-white p-5">
            <div className="text-sm text-slate-500">{label}</div>
            <div className="mt-2 text-3xl font-semibold text-slate-900">{value}</div>
          </article>
        ))}
      </div>

      <section className="mt-6 rounded-lg border border-slate-200 bg-white p-5">
        <h2 className="text-sm font-medium text-slate-700">Dernieres analyses</h2>
        {lastJobs.length === 0 ? (
          <p className="mt-2 text-sm text-slate-500">Rien a afficher pour le moment.</p>
        ) : (
          <div className="mt-3 overflow-x-auto rounded-md border border-slate-200">
            <table className="w-full border-separate border-spacing-0 text-left text-sm">
              <thead>
                <tr className="bg-slate-50 text-xs text-slate-600">
                  <th className="px-3 py-2 font-medium">Commande</th>
                  <th className="px-3 py-2 font-medium">Repertoire</th>
                  <th className="px-3 py-2 font-medium">Resultat</th>
                  <th className="px-3 py-2 font-medium">Etat</th>
                </tr>
              </thead>
              <tbody>
                {lastJobs.map((job) => (
                  <tr key={job.id}>
                    <td className="border-t border-slate-100 px-3 py-2">{job.command}</td>
                    <td className="border-t border-slate-100 px-3 py-2 font-mono text-xs">{job.directory}</td>
                    <td className="border-t border-slate-100 px-3 py-2">
                      {/* Resultat adapte a la commande (correspondances, fichiers, lignes, doublons) */}
                      {jobSummary(job)}
                    </td>
                    <td className="border-t border-slate-100 px-3 py-2">
                      <span className={`rounded-full border px-2 py-0.5 text-xs font-medium ${statusStyle[job.status]}`}>
                        {statusLabel[job.status]}
                      </span>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </section>
    </main>
  );
}
