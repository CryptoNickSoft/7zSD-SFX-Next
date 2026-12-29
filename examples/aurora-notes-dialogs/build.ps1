# Build the Aurora Notes example: setup = [dialog module] + wizard.ini + payload.7z
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1
#   powershell -ExecutionPolicy Bypass -File .\build.ps1 -Module "..\..\output\7zsd_LZMA_Dialogs_x64.sfx" -Out aurora-notes-setup-x64.exe

param(
    [string]$Module = "",
    [string]$SevenZip = "",
    [string]$Out = "aurora-notes-setup.exe",
    [string]$Password = "Aurora2026"
)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$root = Split-Path -Parent (Split-Path -Parent $here)
if (-not $Module) { $Module = Join-Path $root "output\7zsd_LZMA_Dialogs.sfx" }
if (-not (Test-Path $Module)) { throw "Module not found: $Module" }

if (-not $SevenZip) {
    foreach ($candidate in @(
        "C:\Program Files\7-Zip\7z.exe",
        (Join-Path $root "tools\7z.exe")
    )) {
        if (Test-Path $candidate) { $SevenZip = $candidate; break }
    }
}
if (-not $SevenZip) { throw "7z.exe not found, pass -SevenZip <path>" }

$archive = Join-Path $here "payload.7z"
$exe     = Join-Path $here $Out
$enc     = @()
if ($Password) { $enc = @("-p$Password", "-mhe=off") }

Remove-Item $archive -Force -ErrorAction SilentlyContinue
Push-Location (Join-Path $here "payload")
try {
    & $SevenZip a -t7z -m0=lzma -mx=5 -y @enc $archive "*" | Out-Null
}
finally { Pop-Location }
if (-not (Test-Path $archive)) { throw "archive build failed" }

Remove-Item $exe -Force -ErrorAction SilentlyContinue
cmd /c "copy /b `"$Module`" + `"$(Join-Path $here 'wizard.ini')`" + `"$archive`" `"$exe`"" | Out-Null
if (-not (Test-Path $exe)) { throw "setup build failed" }

"OK"
"  module : $Module"
"  archive: $archive ($((Get-Item $archive).Length) bytes)"
"  exe    : $exe ($((Get-Item $exe).Length) bytes, version $((Get-Item $exe).VersionInfo.FileVersion))"
