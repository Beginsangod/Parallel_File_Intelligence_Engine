import { useState } from "react";
import { PageHeader } from "../components/PageHeader";
import { Job, useEngine } from "../engine/EngineContext";
import { jobSummary } from "../engine/summary";

// Date lisible en francais, ex. "31 dec. 2026, 23:35".
function formatDate(timestamp: number): string {
  return new Date(timestamp).toLocaleString("fr-FR", { dateStyle: "medium", timeStyle: "short" });
}

// Fait telecharger un texte comme fichier (lien temporaire vers un Blob).
function download(filename: string, content: string, mime: string) {
  const blob = new Blob([content], { type: mime });
  const url = URL.createObjectURL(blob);
  const link = document.createElement("a");
  link.href = url;
  link.download = filename;
  link.click();
  URL.revokeObjectURL(url);
}

// Export JSON : toutes les donnees du travail.
function toJson(job: Job): string {
  return JSON.stringify(
    {
      id: job.id,
      command: job.command,
      directory: job.directory,
      keyword: job.keyword,
      status: job.status,
      processed_files: job.processedFiles,
      total_matches: job.totalMatches,
      matches: job.matches,
      // Resultats propres a chaque commande (absents si la commande ne les produit pas)
      scan: job.scan,
      analysis: job.analysis,
      duplicate_groups: job.command === "duplicate" ? job.duplicateGroups : undefined
    },
    null,
    2
  );
}

// Une cellule CSV entre guillemets (les guillemets internes sont doubles).
function csvCell(value: string | number): string {
  return `"${String(value).replace(/"/g, '""')}"`;
}

// Export CSV : une ligne par correspondance (ou par fichier en double).
function toCsv(job: Job): string {
  // Doublons : une ligne par fichier, avec le numero de son groupe.
  if (job.command === "duplicate") {
    const rows = ["group,size,file"];
    job.duplicateGroups.forEach((group, index) => {
      for (const file of group.paths) rows.push([csvCell(index + 1), csvCell(group.size), csvCell(file)].join(","));
    });
    return rows.join("\n");
  }
  const lines = ["file,line,content"];
  for (const item of job.matches) {
    lines.push([csvCell(item.file), csvCell(item.line), csvCell(item.content)].join(","));
  }
  return lines.join("\n");
}

// Export texte : un en-tete, puis une ligne par resultat.
function toTxt(job: Job): string {
  const header = [
    `Rapport ${job.id}`,
    `Commande : ${job.command}`,
    `Repertoire : ${job.directory}`,
    `Mot : ${job.keyword || "-"}`,
    `Fichiers traites : ${job.processedFiles}`,
    `Resultat : ${jobSummary(job)}`,
    ""
  ];
  const body =
    job.command === "duplicate"
      ? job.duplicateGroups.flatMap((group, index) => [`Groupe ${index + 1} (${group.size} octets) :`, ...group.paths.map((file) => `  ${file}`)])
      : job.matches.map((item) => `${item.file}:${item.line}: ${item.content}`);
  return [...header, ...body].join("\n");
}

// Historique des travaux (filtrable), detail du travail choisi et exports.
export function Reports() {
  const { jobs } = useEngine();
  const [filter, setFilter] = useState("");
  const [selectedId, setSelectedId] = useState<string | null>(null);

  const query = filter.trim().toLowerCase();
  const visible = [...jobs]
    .reverse()
    .filter((job) => !query || job.keyword.toLowerCase().includes(query) || job.directory.toLowerCase().includes(query));

  const selected = jobs.find((job) => job.id === selectedId) ?? visible[0] ?? null;

  return (
    <main className="flex-1 p-8">
      <PageHeader title="Reports" description="Historique et export des analyses." />

      <div className="mb-4">
        <label className="block text-sm font-medium text-slate-700" htmlFor="filter">
          Filtrer l'historique
        </label>
        <input
          id="filter"
          value={filter}
          onChange={(event) => setFilter(event.target.value)}
          className="mt-2 w-full max-w-md rounded-md border border-slate-300 px-3 py-2"
          placeholder="Mot recherche ou repertoire"
        />
      </div>

      {jobs.length === 0 ? (
        <section className="rounded-lg border border-slate-200 bg-white p-5 text-sm text-slate-500">
          Aucun rapport disponible. Lancez un travail depuis la page Search ou Explorer.
        </section>
      ) : (
        <div className="flex flex-wrap items-start gap-4">
          <section className="min-w-0 flex-[2_1_480px] rounded-lg border border-slate-200 bg-white p-5">
            <h2 className="text-sm font-medium text-slate-700">Analyses enregistrees</h2>
            <div className="mt-3 overflow-x-auto rounded-md border border-slate-200">
              <table className="w-full border-separate border-spacing-0 text-left text-sm">
                <thead>
                  <tr className="bg-slate-50 text-xs text-slate-600">
                    <th className="px-3 py-2 font-medium">Date</th>
                    <th className="px-3 py-2 font-medium">Commande</th>
                    <th className="px-3 py-2 font-medium">Mot</th>
                    <th className="px-3 py-2 font-medium">Repertoire</th>
                    <th className="px-3 py-2 font-medium">Resultat</th>
                  </tr>
                </thead>
                <tbody>
                  {visible.map((job) => {
                    const isSelected = selected?.id === job.id;
                    return (
                      <tr
                        key={job.id}
                        onClick={() => setSelectedId(job.id)}
                        className={`cursor-pointer ${isSelected ? "bg-indigo-50 font-medium" : "hover:bg-slate-50"}`}
                      >
                        <td className="border-t border-slate-100 px-3 py-2">{formatDate(job.startedAt)}</td>
                        <td className="border-t border-slate-100 px-3 py-2">{job.command}</td>
                        <td className="border-t border-slate-100 px-3 py-2">{job.keyword || "-"}</td>
                        <td className="border-t border-slate-100 px-3 py-2 font-mono text-xs">{job.directory}</td>
                        <td className="border-t border-slate-100 px-3 py-2">{jobSummary(job)}</td>
                      </tr>
                    );
                  })}
                </tbody>
              </table>
            </div>
            {visible.length === 0 && <p className="mt-3 text-sm text-slate-500">Aucun resultat pour ce filtre.</p>}
          </section>

          {selected && (
            <section className="min-w-0 flex-[1_1_300px] rounded-lg border border-slate-200 bg-white p-5">
              <h2 className="text-sm font-medium text-slate-700">Rapport selectionne</h2>
              <div className="mt-1 text-base font-semibold text-slate-900">
                {selected.command} · {selected.keyword || "-"}
              </div>
              <div className="mt-4 space-y-3 text-sm">
                <div className="flex justify-between gap-3">
                  <span className="text-slate-500">Date</span>
                  <span className="font-medium text-slate-900">{formatDate(selected.startedAt)}</span>
                </div>
                <div className="flex justify-between gap-3">
                  <span className="text-slate-500">Repertoire</span>
                  <span className="font-mono text-xs font-medium text-slate-900">{selected.directory}</span>
                </div>
                <div className="flex justify-between gap-3">
                  <span className="text-slate-500">Fichiers traites</span>
                  <span className="font-medium text-slate-900">{selected.processedFiles}</span>
                </div>
                <div className="flex justify-between gap-3">
                  <span className="text-slate-500">Resultat</span>
                  <span className="text-right font-medium text-slate-900">{jobSummary(selected)}</span>
                </div>
              </div>

              <div className="mt-5 text-sm font-medium text-slate-700">Exporter ce rapport</div>
              <div className="mt-2 grid grid-cols-3 gap-2">
                <button
                  type="button"
                  onClick={() => download(`${selected.id}.json`, toJson(selected), "application/json")}
                  className="rounded-md bg-indigo-600 px-3 py-2 text-sm text-white hover:bg-indigo-700"
                >
                  JSON
                </button>
                <button
                  type="button"
                  onClick={() => download(`${selected.id}.csv`, toCsv(selected), "text/csv")}
                  className="rounded-md border border-slate-300 px-3 py-2 text-sm text-slate-700 hover:bg-indigo-50"
                >
                  CSV
                </button>
                <button
                  type="button"
                  onClick={() => download(`${selected.id}.txt`, toTxt(selected), "text/plain")}
                  className="rounded-md border border-slate-300 px-3 py-2 text-sm text-slate-700 hover:bg-indigo-50"
                >
                  TXT
                </button>
              </div>
            </section>
          )}
        </div>
      )}
    </main>
  );
}
