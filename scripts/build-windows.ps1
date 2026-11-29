param(
    [ValidateSet("Auto", "MSVC", "MinGW")]
    [string]$Compiler = "Auto"
)

$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")

foreach ($tool in @("cmake", "node", "npm")) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        Write-Error "Erreur: '$tool' est requis mais introuvable dans le PATH."
        exit 1
    }
}

$cmakePath = $null
foreach ($candidate in (Get-Command cmake -All -ErrorAction SilentlyContinue)) {
    if ($candidate.CommandType -eq "Application") {
        & $candidate.Source --version *> $null
        if ($LASTEXITCODE -eq 0) {
            $cmakePath = $candidate.Source
            break
        }
    }
}
if (-not $cmakePath) {
    Write-Error "Erreur: aucune installation CMake fonctionnelle n'a ete trouvee dans le PATH."
    exit 1
}

$ctestPath = Join-Path (Split-Path $cmakePath) "ctest.exe"
if (-not (Test-Path $ctestPath)) {
    Write-Error "Erreur: 'ctest.exe' est introuvable a cote de CMake."
    exit 1
}

$cl = Get-Command cl -ErrorAction SilentlyContinue
$gcc = Get-Command gcc -ErrorAction SilentlyContinue
$make = Get-Command mingw32-make -ErrorAction SilentlyContinue

if ($Compiler -eq "Auto") {
    if ($cl) {
        $Compiler = "MSVC"
    }
    elseif ($gcc -and $make) {
        $Compiler = "MinGW"
    }
    else {
        Write-Error "Aucun compilateur pris en charge n'a ete trouve. Installez MSVC ou ajoutez gcc et mingw32-make au PATH."
        exit 1
    }
}

$buildDirectory = if ($Compiler -eq "MinGW") { "build-mingw" } else { "build" }
$configureArgs = @("-S", ".", "-B", $buildDirectory)

if ($Compiler -eq "MSVC") {
    if (-not $cl) {
        Write-Error "Erreur: le compilateur MSVC 'cl' est introuvable dans le PATH."
        exit 1
    }

    $configureArgs += @("-A", "x64")
}
else {
    if (-not $gcc) {
        Write-Error "Erreur: le compilateur MinGW 'gcc' est introuvable dans le PATH."
        exit 1
    }
    if (-not $make) {
        Write-Error "Erreur: 'mingw32-make' est introuvable dans le PATH."
        exit 1
    }

    $configureArgs += @("-G", "MinGW Makefiles", "-DCMAKE_C_COMPILER=$($gcc.Source)")
}

& $cmakePath @configureArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $cmakePath --build $buildDirectory --config Debug --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $ctestPath --test-dir $buildDirectory -C Debug --output-on-failure
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (Test-Path "desktop/package.json") {
    npm install
    npm run build
}
