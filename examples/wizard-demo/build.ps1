# Build the Wizard UI demo: demo.exe = module + wizard.ini + payload.7z
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1
#   powershell -ExecutionPolicy Bypass -File .\build.ps1 -Module "C:\path\7zsd_Wizard.sfx"
#   powershell -ExecutionPolicy Bypass -File .\build.ps1 -Big
#     (-Big generates ~2000 small files so the progress page is visible)
#   powershell -ExecutionPolicy Bypass -File .\build.ps1 -Big -Password demo123
#     (encrypted archive with header encryption; the module asks for the password)

param(
    [string]$Module = "",
    [string]$SevenZip = "",
    [string]$Out = "",
    [switch]$Big,
    [string]$Password = ""
)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$root = Split-Path -Parent (Split-Path -Parent $here)
if (-not $Out) {
    if ($Password) { $Out = if ($Big) { "demo-big-password.exe" } else { "demo-password.exe" } }
    else { $Out = if ($Big) { "demo-big.exe" } else { "demo.exe" } }
}

if (-not $Module) {
    $Module = Join-Path $root "output\7zsd_Wizard.sfx"
}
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

$archiveName = if ($Big) { "payload-big.7z" } else { "payload.7z" }
if ($Password) { $archiveName = $archiveName.Replace(".7z", "-enc.7z") }
$archive = Join-Path $here $archiveName
$exe     = Join-Path $here $Out
$enc     = @()
if ($Password) { $enc = @("-p$Password", "-mhe=off") }

Remove-Item $archive -Force -ErrorAction SilentlyContinue
if ($Big) {
    $gen = Join-Path $env:TEMP "gigatool\wizard-demo-big-payload"
    Remove-Item $gen -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory $gen -Force | Out-Null
    Copy-Item (Join-Path $here "payload\*") $gen -Recurse -Force
    $rnd = New-Object System.Random 42
    $buf = New-Object byte[] 3072
    for ($d = 0; $d -lt 40; $d++) {
        $sub = Join-Path $gen ("data{0:D2}" -f $d)
        New-Item -ItemType Directory $sub -Force | Out-Null
        for ($f = 0; $f -lt 50; $f++) {
            $rnd.NextBytes($buf)
            [IO.File]::WriteAllBytes((Join-Path $sub ("file{0:D3}.bin" -f $f)), $buf)
        }
    }
    & $SevenZip a -t7z -mx=0 -mmt=on -y @enc $archive (Join-Path $gen "*") | Out-Null
}
else {
    Push-Location (Join-Path $here "payload")
    try {
        & $SevenZip a -t7z -m0=lzma2 -md=12 -mx=5 -y @enc $archive "*" | Out-Null
    }
    finally { Pop-Location }
}
if (-not (Test-Path $archive)) { throw "archive build failed" }

Remove-Item $exe -Force -ErrorAction SilentlyContinue
cmd /c "copy /b `"$Module`" + `"$(Join-Path $here 'wizard.ini')`" + `"$archive`" `"$exe`"" | Out-Null
if (-not (Test-Path $exe)) { throw "demo.exe build failed" }

"OK"
"  module : $Module"
"  archive: $archive ($((Get-Item $archive).Length) bytes)"
"  exe    : $exe ($((Get-Item $exe).Length) bytes, version $((Get-Item $exe).VersionInfo.FileVersion))"
