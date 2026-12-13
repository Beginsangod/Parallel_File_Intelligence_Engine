import { PageHeader } from "../components/PageHeader";

export function Explorer() {
  return (
    <main className="flex-1 p-8">
      <PageHeader title="Explorer" description="Selectionnez un repertoire a parcourir." />
      <section className="rounded-lg border border-slate-200 bg-white p-5">
        <label className="block text-sm font-medium text-slate-700" htmlFor="directory">
          Repertoire
        </label>
        <div className="mt-2 flex gap-2">
          <input
            id="directory"
            className="flex-1 rounded-md border border-slate-300 px-3 py-2"
            placeholder="/chemin/vers/le/repertoire"
          />
          <button type="button" className="rounded-md bg-indigo-600 px-4 py-2 text-sm text-white hover:bg-indigo-700 disabled:opacity-50" disabled>
            Parcourir
          </button>
        </div>
        <p className="mt-4 text-sm text-slate-500">TODO: selection securisee et parcours du repertoire.</p>
      </section>
    </main>
  );
}
