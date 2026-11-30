# Build the portable demo package: demo.exe = module + demo.ini + payload.7z
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1
#   powershell -ExecutionPolicy Bypass -File .\build.ps1 -Module "C:\path\7zsd_All.sfx"
#
param(
    [string]$Module = "",
    [string]$SevenZip = ""
)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot

if (-not $Module) {
    $Module = Join-Path $here "..\..\output\7zsd_LZMA.sfx"
}
if (-not (Test-Path $Module)) { throw "Module not found: $Module" }

if (-not $SevenZip) {
    foreach ($candidate in @(
        "C:\Program Files\7-Zip\7z.exe",
        (Join-Path $here "..\..\tools\7z.exe"),
        (Join-Path $here "..\..\tools\7z.exe")
    )) {
        if (Test-Path $candidate) { $SevenZip = $candidate; break }
    }
}
if (-not $SevenZip) { throw "7z.exe not found, pass -SevenZip <path>" }

$archive = Join-Path $here "payload.7z"
$exe     = Join-Path $here "demo.exe"

Remove-Item $archive -Force -ErrorAction SilentlyContinue
Push-Location (Join-Path $here "payload")
try {
    # LZMA keeps the archive readable by every module (LZMA, LZMA2, All, Dialogs)
    & $SevenZip a -t7z -m0=lzma -md=12 -mx=5 -y $archive "*" | Out-Null
}
finally { Pop-Location }
if (-not (Test-Path $archive)) { throw "archive build failed" }

Remove-Item $exe -Force -ErrorAction SilentlyContinue
cmd /c "copy /b `"$Module`" + `"$(Join-Path $here 'demo.ini')`" + `"$archive`" `"$exe`"" | Out-Null
if (-not (Test-Path $exe)) { throw "demo.exe build failed" }

if (-not (Test-Path (Join-Path $here "Data"))) {
    throw "Data folder is missing: it must stay next to demo.exe"
}

"OK"
"  module : $Module"
"  archive: $archive ($((Get-Item $archive).Length) bytes)"
"  exe    : $exe ($((Get-Item $exe).Length) bytes, version $((Get-Item $exe).VersionInfo.FileVersion))"
