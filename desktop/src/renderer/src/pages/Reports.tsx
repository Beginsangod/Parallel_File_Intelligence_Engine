import { PageHeader } from "../components/PageHeader";

export function Reports() {
  return (
    <main className="flex-1 p-8">
      <PageHeader title="Reports" description="Historique et export des analyses." />
      <section className="rounded-lg border border-slate-200 bg-white p-5 text-sm text-slate-500">
        Aucun rapport disponible. L'export JSON, CSV et TXT reste TODO.
      </section>
    </main>
  );
}
