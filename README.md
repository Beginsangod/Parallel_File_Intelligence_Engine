# Parallel File Intelligence Engine

Application de bureau multiplateforme pour explorer des repertoires, rechercher du texte et detecter des fichiers potentiellement identiques. Le moteur systeme est independant et implemente en C11.

## Etat actuel

Le depot contient une application fonctionnelle :

- le moteur C lit les commandes JSONL sur `stdin` et publie les evenements JSONL sur `stdout`;
- Electron/Main/Preload demarre le moteur et fournit une API IPC limitee;
- React affiche les pages Dashboard, Explorer (parcours, analyse, doublons), Search, Monitor et Reports (historique et export JSON/CSV/TXT), toutes branchees au moteur;
- `search` est parallele : `processes` processus ouvriers (repartition par taille) x `threads_per_process` threads, resultat consolide par l'aggregator (voir `docs/ARCHITECTURE.md`).

## Prerequis

- CMake 3.20 ou plus
- compilateur C C11 : GCC/Clang sur Linux ou Visual Studio/MSVC sur Windows
- pour MSYS2 sous Windows : `gcc` et `mingw32-make` accessibles dans le `PATH`
- Node.js 20 ou plus recommande
- npm

## Installation

```bash
npm install
```

## Compilation

Linux :

```bash
./scripts/build-linux.sh
```

Windows PowerShell :

```powershell
.\scripts\build-windows.ps1
```

Le script detecte MSVC ou MinGW depuis le `PATH`. Pour choisir explicitement MSYS2/MinGW :

```powershell
.\scripts\build-windows.ps1 -Compiler MinGW
```

Le build MinGW est place dans `build-mingw` et celui de MSVC dans `build`.

## Lancement

Linux :

```bash
./scripts/run-linux.sh
```

Windows :

```powershell
.\scripts\run-windows.ps1
```

## Tests C

```bash
ctest --test-dir build -C Debug --output-on-failure
```

Pour un build MinGW sous Windows :

```powershell
ctest --test-dir build-mingw --output-on-failure
```

## Limites actuelles

- `cancel` arrete `search` entre deux fichiers (un fichier commence est lu jusqu'au bout) ; pour `scan`, l'arret n'a lieu qu'a la fin du parcours (voir `docs/PROTOCOL.md`);
- seul `search` utilise plusieurs processus ; `analyze` utilise des threads seulement, `duplicate` et `scan` un seul thread;
- l'interface affiche au plus 1000 correspondances par recherche (le total exact reste affiche) et 500 groupes de doublons;
- le moteur envoie quand meme chaque correspondance : avec des centaines de milliers de resultats, plusieurs threads peuvent etre plus lents qu'un seul (l'aggregator ecrit chaque ligne sous verrou);
- l'historique des travaux est perdu a la fermeture de l'application;
- Electron lance uniquement le moteur configure par CMake.

## Dependances

Le moteur utilise [cJSON](https://github.com/DaveGamble/cJSON), sous licence MIT, telecharge par CMake via FetchContent a partir du tag v1.7.18. Il est reserve au protocole JSONL et ne fait pas partie de l'interface Electron.
