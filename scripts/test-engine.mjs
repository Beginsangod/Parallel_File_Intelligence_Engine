// Tests d'integration : on lance le vrai programme file_engine, on lui envoie
// des commandes JSON (une par ligne) et on verifie les evenements recus.
// Utilisation (depuis la racine du projet) : npm run test:engine
import { spawn } from "node:child_process";
import { existsSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import test from "node:test";
import assert from "node:assert/strict";

const candidates = [
  "build/engine/file_engine",
  "build/engine/file_engine.exe",
  "build-mingw/engine/file_engine.exe",
  "build/engine/Debug/file_engine.exe"
];
const exe = process.env.ENGINE_PATH ?? candidates.find((path) => existsSync(path));
assert.ok(exe, "Moteur introuvable : compile-le d'abord (ou definis ENGINE_PATH).");

// Envoie les commandes, ferme stdin, et renvoie tous les evenements recus.
function runEngine(commands) {
  return new Promise((resolve, reject) => {
    const child = spawn(exe, [], { stdio: ["pipe", "pipe", "inherit"] });
    let out = "";
    const timer = setTimeout(() => {
      child.kill();
      reject(new Error("Le moteur ne s'est pas termine en 10 s."));
    }, 10000);
    child.stdout.setEncoding("utf8");
    child.stdout.on("data", (chunk) => (out += chunk));
    child.on("error", reject);
    child.on("close", () => {
      clearTimeout(timer);
      const lines = out.split("\n").filter(Boolean);
      resolve(lines.map((line) => JSON.parse(line))); // echoue si une ligne n'est pas du JSON valide
    });
    for (const command of commands) child.stdin.write(JSON.stringify(command) + "\n");
    child.stdin.end();
  });
}

// Fabrique une commande "search" sur tests/fixtures (extra ajoute des champs).
const search = (id, keyword, extra = {}) => ({
  request_id: id,
  command: "search",
  directory: "tests/fixtures",
  keyword,
  ...extra
});
// Garde seulement les evenements d'un type (ex. only(events, "match")).
const only = (events, kind) => events.filter((event) => event.event === kind);

test("une commande inconnue produit un evenement error", async () => {
  const events = await runEngine([{ request_id: "u1", command: "nope" }]);
  assert.equal(events.at(-1).event, "error");
  assert.equal(events.at(-1).request_id, "u1");
});

test("search ERROR : started, progress, match, completed, dans l'ordre", async () => {
  const events = await runEngine([search("s1", "ERROR")]);
  assert.equal(only(events, "started").length, 1, "un seul evenement started");
  assert.equal(events[0].event, "started");
  assert.equal(events.at(-1).event, "completed");
  assert.equal(events[1].event, "progress");
  assert.equal(events[1].processed_files, 0);
  assert.equal(events[1].total_files, 2, "le total est connu des le premier progress");
  assert.ok(events.every((event) => event.request_id === "s1"));
});

test("search ERROR : une seule correspondance, ligne 2 de sample.txt", async () => {
  const events = await runEngine([search("s2", "ERROR")]);
  const matches = only(events, "match");
  assert.equal(matches.length, 1);
  assert.match(matches[0].file, /sample\.txt$/);
  assert.equal(matches[0].line, 2);
  assert.equal(matches[0].content, "ERROR: database connection failed");
  const done = events.at(-1);
  assert.equal(done.total_matches, matches.length, "total_matches = nombre d'evenements match");
  assert.equal(done.processed_files, 2);
});

test("tous les fichiers sont traites, y compris le sous-dossier", async () => {
  const events = await runEngine([search("s3", "nested")]); // present seulement dans other.txt
  const matches = only(events, "match");
  assert.equal(matches.length, 1);
  assert.match(matches[0].file, /other\.txt$/);
});

test("le dernier progress atteint total_files", async () => {
  const events = await runEngine([search("s4", "ERROR")]);
  const progress = only(events, "progress");
  assert.ok(progress.length >= 2);
  const last = progress.at(-1);
  assert.equal(last.processed_files, last.total_files);
  for (let i = 1; i < progress.length; i++) {
    assert.ok(progress[i].processed_files >= progress[i - 1].processed_files, "progress ne recule jamais");
  }
});

test("aucune correspondance : completed avec 0 match", async () => {
  const events = await runEngine([search("s5", "ZZZ_ABSENT")]);
  assert.equal(only(events, "match").length, 0);
  assert.equal(events.at(-1).event, "completed");
  assert.equal(events.at(-1).total_matches, 0);
  assert.equal(events.at(-1).processed_files, 2);
});

test("casse : ignoree par defaut, respectee sur demande", async () => {
  const loose = await runEngine([search("c1", "error", { case_sensitive: false })]);
  assert.equal(only(loose, "match").length, 1);
  const strict = await runEngine([search("c2", "error", { case_sensitive: true })]);
  assert.equal(only(strict, "match").length, 0);
});

test("mot vide, mot absent du JSON, dossier inconnu : error, jamais completed", async () => {
  const cases = [
    search("e1", ""),
    { request_id: "e2", command: "search", directory: "tests/fixtures" },
    { request_id: "e3", command: "search", keyword: "x" },
    { request_id: "e4", command: "search", directory: "dossier/qui/nexiste/pas", keyword: "x" }
  ];
  for (const command of cases) {
    const events = await runEngine([command]);
    assert.equal(events.at(-1).event, "error", `${command.request_id} doit finir par error`);
    assert.equal(only(events, "completed").length, 0, `${command.request_id} : pas de completed`);
  }
});

test("deux recherches de suite gardent chacune leur request_id", async () => {
  const events = await runEngine([search("a1", "ERROR"), search("a2", "nested")]);
  for (const id of ["a1", "a2"]) {
    const mine = events.filter((event) => event.request_id === id);
    assert.equal(mine.at(0).event, "started");
    assert.equal(mine.at(-1).event, "completed");
    assert.equal(only(mine, "match").length, 1);
  }
});

// ---------- Commande "scan" (page Data Explorer) ----------

const scan = (id, directory) => ({ request_id: id, command: "scan", directory });

test("scan : started, scan_result, completed, dans l'ordre", async () => {
  const events = await runEngine([scan("sc1", "tests/fixtures")]);
  assert.deepEqual(events.map((event) => event.event), ["started", "scan_result", "completed"]);
  assert.ok(events.every((event) => event.request_id === "sc1"));
});

test("scan tests/fixtures : 2 sous-dossiers, 2 fichiers", async () => {
  const events = await runEngine([scan("sc2", "tests/fixtures")]);
  const result = only(events, "scan_result")[0];
  assert.equal(result.directory, "tests/fixtures");
  assert.equal(result.directories, 2); // text/ et nested/
  assert.equal(result.files, 2);       // sample.txt et other.txt
  assert.ok(result.total_bytes > 0);
  assert.ok(result.duration_ms >= 0);
  assert.equal(events.at(-1).processed_files, 2);
});

test("scan d'un dossier sans sous-dossier : 0 dossier, 1 fichier", async () => {
  const events = await runEngine([scan("sc3", "tests/fixtures/text")]);
  const result = only(events, "scan_result")[0];
  assert.equal(result.directories, 0);
  assert.equal(result.files, 1);
});

test("scan sans dossier ou dossier inconnu : error, ni scan_result ni completed", async () => {
  const cases = [
    { request_id: "se1", command: "scan" },
    scan("se2", ""),
    scan("se3", "dossier/qui/nexiste/pas")
  ];
  for (const command of cases) {
    const events = await runEngine([command]);
    assert.equal(events.at(-1).event, "error", `${command.request_id} doit finir par error`);
    assert.equal(only(events, "scan_result").length, 0);
    assert.equal(only(events, "completed").length, 0);
  }
});

test("scan puis search a la suite : chaque commande garde son request_id", async () => {
  const events = await runEngine([scan("m1", "tests/fixtures"), search("m2", "ERROR")]);
  const first = events.filter((event) => event.request_id === "m1");
  const second = events.filter((event) => event.request_id === "m2");
  assert.equal(only(first, "scan_result").length, 1);
  assert.equal(first.at(-1).event, "completed");
  assert.equal(only(second, "match").length, 1);
  assert.equal(second.at(-1).event, "completed");
});

// ---------- Commande "cancel" ----------

// Un dossier temporaire avec beaucoup de fichiers : la recherche dure assez
// longtemps pour qu'un "cancel" arrive pendant qu'elle tourne.
function makeBigDirectory(fileCount) {
  const directory = mkdtempSync(path.join(tmpdir(), "pfie-cancel-"));
  for (let i = 0; i < fileCount; i++) {
    writeFileSync(path.join(directory, `f${i}.txt`), "ligne de test sans rien\n".repeat(40));
  }
  return directory;
}

test("cancel pendant une recherche : cancelled, jamais completed", async () => {
  const directory = makeBigDirectory(2000);
  try {
    // search puis cancel a la suite : le moteur lit "cancel" pendant qu'il
    // liste encore les fichiers, donc l'arret arrive avant la fin.
    const events = await runEngine([
      { request_id: "k1", command: "search", directory, keyword: "needle" },
      { request_id: "k1", command: "cancel" }
    ]);
    const mine = events.filter((event) => event.request_id === "k1");
    assert.equal(mine[0].event, "started");
    assert.equal(mine.at(-1).event, "cancelled", "le travail doit finir par cancelled");
    assert.equal(only(mine, "completed").length, 0, "pas de completed apres une annulation");
    assert.equal(only(mine, "error").length, 0, "le cancel a bien trouve le travail");
    const cancelled = mine.at(-1);
    assert.equal(cancelled.total_files, 2000);
    assert.ok(cancelled.processed_files < cancelled.total_files, "arrete avant la fin");
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});

test("apres un cancel, la recherche suivante marche normalement", async () => {
  const directory = makeBigDirectory(2000);
  try {
    const events = await runEngine([
      { request_id: "k2", command: "search", directory, keyword: "needle" },
      { request_id: "k2", command: "cancel" },
      search("k3", "ERROR") // le drapeau d'annulation doit avoir ete remis a zero
    ]);
    const next = events.filter((event) => event.request_id === "k3");
    assert.equal(next.at(-1).event, "completed");
    assert.equal(only(next, "match").length, 1);
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});

test("cancel d'un travail inconnu ou deja termine : error", async () => {
  const events = await runEngine([
    { request_id: "inconnu", command: "cancel" },
    search("k4", "ERROR"),
    { request_id: "k4", command: "cancel" } // k4 est sans doute deja fini
  ]);
  const unknown = events.filter((event) => event.request_id === "inconnu");
  assert.deepEqual(unknown.map((event) => event.event), ["error"]);
  // k4 finit soit par completed (cancel arrive trop tard -> error en plus),
  // soit par cancelled : jamais les deux.
  const k4 = events.filter((event) => event.request_id === "k4");
  assert.ok(only(k4, "completed").length + only(k4, "cancelled").length === 1);
});

// Fabrique n'importe quelle commande (name = search, scan, analyze...).
const command = (id, name, directory, extra = {}) => ({
  request_id: id, command: name, directory, ...extra
});

// Cree un dossier temporaire avec les fichiers donnes ({ nom: contenu }).
function makeTempDir(files) {
  const dir = mkdtempSync(path.join(tmpdir(), "pfie-"));
  for (const [name, content] of Object.entries(files)) {
    writeFileSync(path.join(dir, name), content);
  }
  return dir;
}

test("analyze sur les fixtures : progress 0/2 puis 2/2, completed sans match", async () => {
  const events = await runEngine([command("a1", "analyze", "tests/fixtures")]);
  assert.equal(events[0].event, "started");
  assert.equal(events[1].event, "progress");
  assert.equal(events[1].processed_files, 0);
  assert.equal(events[1].total_files, 2);
  const progress = only(events, "progress");
  assert.equal(progress.at(-1).processed_files, 2);
  assert.equal(only(events, "match").length, 0);
  const done = events.at(-1);
  assert.equal(done.event, "completed");
  assert.equal(done.total_matches, 0);
  assert.equal(done.processed_files, 2);
});

test("analyze : le progress ne recule jamais, avec 1, 2 et 4 threads", async () => {
  const files = {};
  for (let i = 0; i < 50; i++) files[`f${i}.txt`] = `contenu ${i}\n`;
  const dir = makeTempDir(files);
  try {
    for (const threads of [1, 2, 4]) {
      const events = await runEngine([
        command("a2", "analyze", dir, { threads_per_process: threads })
      ]);
      const values = only(events, "progress").map((event) => event.processed_files);
      assert.deepEqual(values, [...Array(51).keys()]);   // 0, 1, 2, ... 50
      assert.equal(events.at(-1).event, "completed");
      assert.equal(events.at(-1).processed_files, 50);
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("analyze et duplicate sur un dossier vide : 0/0 puis completed 0", async () => {
  const dir = makeTempDir({});
  try {
    for (const name of ["analyze", "duplicate"]) {
      const events = await runEngine([command("e1", name, dir)]);
      assert.equal(events[1].event, "progress");
      assert.equal(events[1].total_files, 0);
      assert.equal(events.at(-1).event, "completed");
      assert.equal(events.at(-1).total_matches, 0);
      assert.equal(events.at(-1).processed_files, 0);
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("duplicate : compte les fichiers en trop (2 groupes : 2 et 3 fichiers)", async () => {
  const dir = makeTempDir({
    "a1.txt": "aaaa", "a2.txt": "aaaa",
    "b1.txt": "bbbb", "b2.txt": "bbbb", "b3.txt": "bbbb",
    "c1.txt": "cccc"
  });
  try {
    const events = await runEngine([command("d1", "duplicate", dir)]);
    const progress = only(events, "progress");
    assert.equal(progress[0].processed_files, 0);
    assert.equal(progress[0].total_files, 6);
    assert.equal(progress.at(-1).processed_files, 6);
    const done = events.at(-1);
    assert.equal(done.event, "completed");
    assert.equal(done.total_matches, 3);       // (2-1) + (3-1)
    assert.equal(done.processed_files, 6);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("duplicate sur les fixtures : aucun doublon", async () => {
  const events = await runEngine([command("d2", "duplicate", "tests/fixtures")]);
  assert.equal(events.at(-1).total_matches, 0);
  assert.equal(events.at(-1).processed_files, 2);
});

test("analyze et duplicate sans dossier ou dossier inconnu : error, pas de completed", async () => {
  for (const name of ["analyze", "duplicate"]) {
    for (const directory of [undefined, "/dossier/qui/n/existe/pas"]) {
      const events = await runEngine([command("x1", name, directory)]);
      assert.equal(events.at(-1).event, "error");
      assert.equal(only(events, "completed").length, 0);
    }
  }
});

// ---------- Plusieurs processus (process_manager + scheduler_run_search) ----------

// Des fichiers de contenus et de tailles varies, pour que la repartition par
// taille entre processus ait du sens.
function makeVariedDirectory(fileCount) {
  const files = {};
  for (let i = 0; i < fileCount; i++) {
    const lines = [];
    for (let l = 0; l < (i * 7) % 60 + 1; l++) {
      lines.push(l % 3 === 0 ? `ERROR disque plein ${i}-${l}` : `info ${i}-${l}`);
    }
    files[`f${i}.log`] = lines.join("\n") + "\n";
  }
  return makeTempDir(files);
}

// Les correspondances, triees, pour comparer deux recherches.
const matchList = (events) =>
  only(events, "match")
    .map((event) => `${event.file}:${event.line}:${event.content}`)
    .sort();

test("search avec 1, 2 et 4 processus : exactement les memes correspondances", async () => {
  const dir = makeVariedDirectory(120);
  try {
    const reference = await runEngine([
      command("p0", "search", dir, { keyword: "error", processes: 1, threads_per_process: 1 })
    ]);
    const expected = matchList(reference);
    assert.ok(expected.length > 0);
    for (const [processes, threads] of [[2, 1], [2, 3], [4, 2]]) {
      const events = await runEngine([
        command("p1", "search", dir, { keyword: "error", processes, threads_per_process: threads })
      ]);
      assert.deepEqual(matchList(events), expected, `${processes} processus x ${threads} threads`);
      const done = events.at(-1);
      assert.equal(done.event, "completed");
      assert.equal(done.total_matches, expected.length);
      assert.equal(done.processed_files, 120);
      // progress : 0, 1, 2 ... 120, sans saut ni retour en arriere
      const values = only(events, "progress").map((event) => event.processed_files);
      assert.deepEqual(values, [...Array(121).keys()]);
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("plus de processus que de fichiers : resultat normal", async () => {
  const events = await runEngine([search("p2", "ERROR", { processes: 8, threads_per_process: 2 })]);
  assert.equal(events.at(-1).event, "completed");
  assert.equal(only(events, "match").length, 1);
  assert.equal(events.at(-1).processed_files, 2);
});

test("cancel avec plusieurs processus : cancelled, jamais completed", async () => {
  const directory = makeBigDirectory(2000);
  try {
    const events = await runEngine([
      { request_id: "p3", command: "search", directory, keyword: "needle", processes: 2, threads_per_process: 2 },
      { request_id: "p3", command: "cancel" },
      search("p4", "ERROR", { processes: 2 }) // le moteur repart normalement ensuite
    ]);
    const mine = events.filter((event) => event.request_id === "p3");
    assert.equal(mine.at(-1).event, "cancelled");
    assert.equal(only(mine, "completed").length, 0);
    assert.ok(mine.at(-1).processed_files < 2000, "arrete avant la fin");
    const next = events.filter((event) => event.request_id === "p4");
    assert.equal(next.at(-1).event, "completed");
    assert.equal(only(next, "match").length, 1);
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});

// ---------- Resultats detailles : analyze_result et duplicate_group ----------

test("analyze : analyze_result avec les totaux, juste avant completed", async () => {
  const dir = makeTempDir({ "a.txt": "un deux trois\nquatre\n", "b.txt": "cinq six\n" });
  try {
    const events = await runEngine([command("r1", "analyze", dir, { threads_per_process: 2 })]);
    assert.equal(events.at(-1).event, "completed");
    assert.equal(events.at(-2).event, "analyze_result");
    const result = events.at(-2);
    assert.equal(result.files, 2);
    assert.equal(result.total_lines, 3);
    assert.equal(result.total_words, 6);
    assert.equal(result.total_bytes, 30);
    assert.equal(result.binary_files, 0);
    assert.equal(result.unreadable_files, 0);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("duplicate : un duplicate_group par groupe, avec les chemins", async () => {
  const dir = makeTempDir({
    "a1.txt": "aaaa", "a2.txt": "aaaa",
    "b1.txt": "bbbb", "b2.txt": "bbbb", "b3.txt": "bbbb",
    "c1.txt": "cccc"
  });
  try {
    const events = await runEngine([command("r2", "duplicate", dir)]);
    const groups = only(events, "duplicate_group");
    assert.equal(groups.length, 2);
    const names = groups
      .map((group) => group.paths.map((file) => path.basename(file)).sort().join(","))
      .sort();
    assert.deepEqual(names, ["a1.txt,a2.txt", "b1.txt,b2.txt,b3.txt"]);
    assert.ok(groups.every((group) => group.size === 4));
    assert.equal(events.at(-1).event, "completed");
    assert.equal(events.at(-1).total_matches, 3);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
