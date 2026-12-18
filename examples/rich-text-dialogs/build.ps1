# Build the RTF dialogs demo:
#   demo.exe      = 7zsd_LZMA_Dialogs.sfx      + demo.ini + payload.7z
#   demo-x64.exe  = 7zsd_LZMA_Dialogs_x64.sfx  + demo.ini + payload.7z
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1

param(
    [string]$ModuleX86 = "",
    [string]$ModuleX64 = "",
    [string]$SevenZip = ""
)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$root = Split-Path -Parent (Split-Path -Parent $here)

if (-not $ModuleX86) { $ModuleX86 = Join-Path $root "output\7zsd_LZMA_Dialogs.sfx" }
if (-not $ModuleX64) { $ModuleX64 = Join-Path $root "output\7zsd_LZMA_Dialogs_x64.sfx" }
foreach ($module in @($ModuleX86, $ModuleX64)) {
    if (-not (Test-Path $module)) { throw "Module not found: $module" }
}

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
Remove-Item $archive -Force -ErrorAction SilentlyContinue
Push-Location (Join-Path $here "payload")
try {
    & $SevenZip a -t7z -m0=lzma -md=12 -mx=5 -y $archive "*" | Out-Null
}
finally { Pop-Location }
if (-not (Test-Path $archive)) { throw "archive build failed" }

$config = Join-Path $here "demo.ini"
$targets = @(
    @{ Module = $ModuleX86; Out = "demo.exe" },
    @{ Module = $ModuleX64; Out = "demo-x64.exe" }
)
foreach ($target in $targets) {
    $exe = Join-Path $here $target.Out
    Remove-Item $exe -Force -ErrorAction SilentlyContinue
    cmd /c "copy /b `"$($target.Module)`" + `"$config`" + `"$archive`" `"$exe`"" | Out-Null
    if (-not (Test-Path $exe)) { throw "setup build failed: $exe" }
    Write-Output ("OK: {0} ({1} bytes) <- {2}" -f $exe, (Get-Item $exe).Length, $target.Module)
}
