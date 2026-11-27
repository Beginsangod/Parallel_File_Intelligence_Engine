# Architecture

## Responsabilites

### Renderer React

Le dossier `desktop/src/renderer` contient uniquement l'interface. Il utilise la liste explicite exposee par le preload et ne charge aucun module Node.js.

### Main Electron et preload

Le main process gere la fenetre, valide les commandes IPC et demarre le moteur C. Le preload expose une API minimisee via `contextBridge`.

### Moteur C

Le moteur est un executable independant. Il lit une ligne JSON par ligne sur `stdin`, emet les evenements sur `stdout` et reserve `stderr` aux diagnostics.

## Couches plate-forme

`engine/include/platform.h` definit l'interface commune. Les implementations Linux et Windows sont separees dans `engine/src/platform/`.

La creation de processus, l'attente, les threads, les mutex et les pipes restent TODO dans le premier squelette.
