$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

@(
    (Join-Path $root "build"),
    (Join-Path $root "build-mingw"),
    (Join-Path $root "out"),
    (Join-Path $root "desktop/dist"),
    (Join-Path $root "desktop/dist-electron")
) | ForEach-Object {
    if (Test-Path $_) {
        Remove-Item -Recurse -Force $_
    }
}
