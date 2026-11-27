#!/usr/bin/env bash
set -euo pipefail

for tool in cmake cc node npm; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    echo "Erreur: '$tool' est requis mais introuvable dans le PATH." >&2
    exit 1
  fi
done

cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure

if [ -d desktop ] && [ -f desktop/package.json ]; then
  npm install
  npm run build
fi
