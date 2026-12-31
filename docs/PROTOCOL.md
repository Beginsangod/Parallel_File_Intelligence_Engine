# Contrat JSON Lines

Chaque message JSON tient sur une seule ligne terminee par `\n`.

## Commande

```json
{"request_id":"req-001","command":"search","directory":"/chemin/vers/logs","keyword":"ERROR","case_sensitive":false,"processes":2,"threads_per_process":2}
```

Commandes reconnues : `search`, `scan`, `analyze`, `duplicate`, `cancel`.

- `search` : `directory`, `keyword`, `case_sensitive`, `processes`, `threads_per_process`. Avec `processes` > 1, le travail est reparti entre plusieurs processus ouvriers (voir `docs/ARCHITECTURE.md`).
- `scan` : `directory`. Repond `scan_result`.
- `analyze` : `directory`, `threads_per_process`. Repond `analyze_result`.
- `duplicate` : `directory`. Repond un `duplicate_group` par groupe.
- `cancel` : `request_id` du travail a arreter (voir plus bas).

## Evenements

### started

```json
{"request_id":"req-001","event":"started"}
```

### progress

```json
{"request_id":"req-001","event":"progress","processed_files":25,"total_files":100}
```

### match

```json
{"request_id":"req-001","event":"match","file":"server.log","line":45,"content":"ERROR: Database connection failed"}
```

### completed

```json
{"request_id":"req-001","event":"completed","total_matches":1,"processed_files":100}
```

### cancelled

Le travail a ete arrete par la commande `cancel` (voir plus bas). `processed_files` = fichiers deja traites au moment de l'arret. Aucun `completed` n'est envoye apres.

```json
{"request_id":"req-001","event":"cancelled","processed_files":12,"total_files":100}
```

### scan_result (commande `scan`)

Statistiques du dossier, envoyees juste avant `completed`.

```json
{"request_id":"req-002","event":"scan_result","directory":"/logs","directories":2,"files":40,"total_bytes":123456,"duration_ms":3.2}
```

### analyze_result (commande `analyze`)

Totaux sur tous les fichiers lus, envoyes juste avant `completed` (pas envoye en cas d'annulation). `unreadable_files` = fichiers qui n'ont pas pu etre ouverts.

```json
{"request_id":"req-003","event":"analyze_result","files":40,"total_bytes":123456,"total_lines":2100,"total_words":15000,"binary_files":1,"unreadable_files":0}
```

### duplicate_group (commande `duplicate`)

Un evenement par groupe de fichiers identiques (meme taille et meme contenu), avant `completed`. Dans `completed`, `total_matches` = nombre de fichiers en trop (un groupe de 3 copies compte pour 2).

```json
{"request_id":"req-004","event":"duplicate_group","size":4,"paths":["/logs/a1.txt","/logs/a2.txt"]}
```

### error

```json
{"request_id":"req-001","event":"error","message":"unknown command"}
```

Le parsing utilise cJSON. Une ligne vide, un JSON invalide ou une commande inconnue produit un evenement `error`.

## Annulation (`cancel`)

Pour arreter un travail en cours, on renvoie **son** `request_id` avec la commande `cancel` :

```json
{"request_id":"req-001","command":"cancel"}
```

- Le moteur lit stdin dans son thread principal et execute chaque travail dans un thread de travail : il peut donc recevoir `cancel` pendant une recherche.
- `cancel` leve un drapeau ; le travail le verifie avant chaque fichier, puis envoie `cancelled`. Un fichier deja commence est lu jusqu'au bout.
- Pour `scan`, le parcours du dossier ne peut pas etre interrompu : le drapeau est verifie a la fin, et `scan_result` n'est pas envoye.
- Si aucun travail en cours n'a ce `request_id` (deja fini, ou inconnu), le moteur repond `error` avec le message `no running job with this request_id`.
- Un seul travail a la fois : une commande recue pendant un travail attend la fin de celui-ci.
