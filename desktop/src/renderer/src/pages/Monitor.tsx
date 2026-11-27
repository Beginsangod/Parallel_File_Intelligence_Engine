import { PageHeader } from "../components/PageHeader";

export function Monitor() {
  return (
    <main className="flex-1 p-8">
      <PageHeader title="Monitor" description="Etat des processus et threads." />
      <section className="rounded-lg border border-slate-200 bg-white p-5">
        <div className="text-sm text-slate-700">Aucun travail actif</div>
        <p className="mt-2 text-sm text-slate-500">
          TODO: afficher la progression et les workers lorsqu'ils seront implementes.
        </p>
      </section>
    </main>
  );
}
