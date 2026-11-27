# Contrat JSON Lines

Chaque message JSON tient sur une seule ligne terminee par `\n`.

## Commande

```json
{"request_id":"req-001","command":"search","directory":"/chemin/vers/logs","keyword":"ERROR","case_sensitive":false,"processes":2,"threads_per_process":2}
```

Commandes reconnues : `search`, `scan`, `analyze`, `duplicate`, `cancel`.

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

### error

```json
{"request_id":"req-001","event":"error","message":"unknown command"}
```

Le parsing utilise cJSON. Une ligne vide, un JSON invalide ou une commande inconnue produit un evenement `error`.
