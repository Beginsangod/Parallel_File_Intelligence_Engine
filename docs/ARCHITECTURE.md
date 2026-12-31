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

Les deux implementations fournissent : threads, mutex, lancement d'un processus ouvrier relie par deux tuyaux (`pf_process_spawn_worker`), dossiers et horloge. Un ouvrier est toujours le moteur lui-meme relance avec `--worker` : `CreateProcess` sous Windows, `fork` puis `exec` sous Linux (apres un `fork` dans un programme multi-thread, l'enfant ne doit pas creer de threads avant un `exec`).

## Recherche parallele (`search`)

```
main.c (thread de travail)
  └─ scheduler_run_search
       ├─ processes <= 1 : thread_manager_run (threads_per_process threads)
       └─ processes > 1  : scheduler_assign_by_size (plus gros fichier -> processus le moins charge)
                           └─ process_manager_run_search
                                ├─ 1 processus ouvrier par numero qui a des fichiers
                                │    └─ thread_manager_run (threads_per_process threads)
                                └─ 1 thread "lien" par ouvrier : envoie le travail, lit les resultats
  └─ aggregator : compte et emet match / progress, puis completed ou cancelled
```

- Entre threads, chacun prend le fichier suivant libre sous un mutex (`thread_manager`).
- Entre processus, la repartition est faite a l'avance par taille (`scheduler`).
- Chef et ouvriers echangent une ligne JSON par message (format detaille dans `engine/include/process_manager.h`) : la commande, les fichiers, `{"end":true}` ; en retour `match`, `done`, `{"end":true}`. `{"cancel":true}` transmet l'annulation.
- Si aucun processus ne peut etre lance, la recherche se fait avec des threads seulement.
