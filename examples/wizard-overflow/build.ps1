# Build the Wizard overflow demo:
#   wizard-overflow.exe      = 7zsd_Wizard.sfx      + wizard.ini + payload-enc.7z
#   wizard-overflow-x64.exe  = 7zsd_Wizard_x64.sfx  + wizard.ini + payload-enc.7z
#
# The archive is data-encrypted (header readable), so the password page is
# shown by the wizard itself. Demo password: demo123.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1

param(
    [string]$ModuleX86 = "",
    [string]$ModuleX64 = "",
    [string]$SevenZip = "",
    [string]$Password = "demo123",
    [int]$ExtraFiles = 320
)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$root = Split-Path -Parent (Split-Path -Parent $here)

if (-not $ModuleX86) { $ModuleX86 = Join-Path $root "output\7zsd_Wizard.sfx" }
if (-not $ModuleX64) { $ModuleX64 = Join-Path $root "output\7zsd_Wizard_x64.sfx" }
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

# Stage the payload: base files from payload\ plus many long-named files for
# the archive contents page and the progress page.
$stage = Join-Path $env:TEMP "gigatool\wizard-overflow-payload"
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage -Force | Out-Null
Copy-Item (Join-Path $here "payload\*") $stage -Recurse -Force

$data = Join-Path $stage "data"
New-Item -ItemType Directory $data -Force | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
for ($i = 1; $i -le $ExtraFiles; $i++) {
    $folderName = "folder_{0:D2}_very_long_directory_name_for_testing_text_overflow_in_the_wizard_archive_list" -f (($i - 1) % 16)
    $folder = Join-Path $data $folderName
    if (-not (Test-Path $folder)) {
        New-Item -ItemType Directory $folder -Force | Out-Null
    }
    $leaf = "file_{0:D4}_very_long_file_name_for_testing_overflow_in_the_archive_contents_page_of_the_wizard.txt" -f $i
    $text = "Demo file $i. This file exists to make the archive contents list long enough to scroll and to show how the wizard handles long file names and a large number of entries."
    [IO.File]::WriteAllText((Join-Path $folder $leaf), $text, $utf8)
}

$archive = Join-Path $here "payload-enc.7z"
Remove-Item $archive -Force -ErrorAction SilentlyContinue
$enc = @("-p$Password", "-mhe=off")
Push-Location $stage
try {
    & $SevenZip a -t7z -m0=lzma2 -md=12 -mx=5 -y @enc $archive "*" | Out-Null
}
finally { Pop-Location }
if (-not (Test-Path $archive)) { throw "archive build failed" }

$config = Join-Path $here "wizard.ini"
$targets = @(
    @{ Module = $ModuleX86; Out = "wizard-overflow.exe" },
    @{ Module = $ModuleX64; Out = "wizard-overflow-x64.exe" }
)
foreach ($target in $targets) {
    $exe = Join-Path $here $target.Out
    Remove-Item $exe -Force -ErrorAction SilentlyContinue
    cmd /c "copy /b `"$($target.Module)`" + `"$config`" + `"$archive`" `"$exe`"" | Out-Null
    if (-not (Test-Path $exe)) { throw "exe build failed: $exe" }
    Write-Output ("OK: {0} ({1} bytes) <- {2}" -f $exe, (Get-Item $exe).Length, $target.Module)
}
Write-Output ("Password : {0}" -f $Password)
Write-Output ("Archive  : {0} ({1} bytes, {2} generated extra files)" -f $archive, (Get-Item $archive).Length, $ExtraFiles)
