$ErrorActionPreference = "Stop"

foreach ($tool in @("cmake", "cl", "node", "npm")) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        Write-Error "Erreur: '$tool' est requis mais introuvable dans le PATH."
        exit 1
    }
}

cmake -S . -B build -A x64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
cmake --build build --config Debug --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
ctest --test-dir build -C Debug --output-on-failure
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (Test-Path "desktop/package.json") {
    npm install
    npm run build
}
