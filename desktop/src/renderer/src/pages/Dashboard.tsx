import { PageHeader } from "../components/PageHeader";

export function Dashboard() {
  return (
    <main className="flex-1 p-8">
      <PageHeader title="Dashboard" description="Vue d'ensemble locale des analyses." />
      <div className="mb-4 rounded-md border border-amber-200 bg-amber-50 p-3 text-sm text-amber-800">
        Donnees fictives - aucune analyse n'a encore ete executee.
      </div>
      <div className="grid gap-4 sm:grid-cols-2 xl:grid-cols-4">
        {[
          ["Repertoires", "0"],
          ["Fichiers analyses", "0"],
          ["Correspondances", "0"],
          ["Doublons", "0"]
        ].map(([label, value]) => (
          <article key={label} className="rounded-lg border border-slate-200 bg-white p-5">
            <div className="text-sm text-slate-500">{label}</div>
            <div className="mt-2 text-3xl font-semibold text-slate-900">{value}</div>
          </article>
        ))}
      </div>
    </main>
  );
}
