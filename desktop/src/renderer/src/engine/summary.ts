import type { Job } from "./EngineContext";

// Transforme un nombre d'octets en texte lisible : 1536 -> "1.5 Ko".
export function formatBytes(bytes: number): string {
  const units = ["octets", "Ko", "Mo", "Go", "To"];
  let value = bytes;
  let unit = 0;
  while (value >= 1024 && unit < units.length - 1) {
    value /= 1024;
    unit++;
  }
  return `${unit === 0 ? value : value.toFixed(1)} ${units[unit]}`;
}

// Nombre avec separateur de milliers : 1234567 -> "1 234 567".
export function formatCount(value: number): string {
  return value.toLocaleString("fr-FR");
}

// Le resultat d'un travail en une phrase, selon sa commande
// (pour les tableaux de Dashboard et Reports).
export function jobSummary(job: Job): string {
  if (job.status === "error") return job.error;
  if (job.status === "cancelled") return `Annule apres ${formatCount(job.processedFiles)} fichier(s)`;
  if (job.status === "running") return `${formatCount(job.processedFiles)} / ${job.totalFiles || "?"} fichiers`;
  switch (job.command) {
    case "search":
      return `${formatCount(job.totalMatches)} correspondance(s)`;
    case "scan":
      return job.scan
        ? `${formatCount(job.scan.files)} fichier(s), ${formatBytes(job.scan.totalBytes)}`
        : `${formatCount(job.processedFiles)} fichier(s)`;
    case "analyze":
      return job.analysis
        ? `${formatCount(job.analysis.totalLines)} ligne(s), ${formatCount(job.analysis.totalWords)} mot(s)`
        : `${formatCount(job.processedFiles)} fichier(s) analyse(s)`;
    case "duplicate":
      return `${formatCount(job.totalMatches)} doublon(s) dans ${formatCount(job.duplicateGroupCount)} groupe(s)`;
  }
}
