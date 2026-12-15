# Trace where a program writes to the registry.
#
# Takes before/after snapshots of HKCU\Software\Sysinternals and prints the
# difference. Start the program while the script waits, then close it.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\trace.ps1
#   powershell -ExecutionPolicy Bypass -File .\trace.ps1 -Key "HKCU\Software\Vendor\App"

param(
    [string]$Key = "HKCU\Software\Sysinternals",
    [int]$TimeoutSeconds = 600
)

$ErrorActionPreference = "Stop"

$before = Join-Path $env:TEMP "registry-before.reg"
$after  = Join-Path $env:TEMP "registry-after.reg"

function Snapshot($file) {
    & reg.exe export $Key $file /y 2>$null | Out-Null
    if (-not (Test-Path $file)) { "" } else { Get-Content $file -Raw }
}

"Snapshotting $Key ..."
$beforeText = Snapshot $before

"Run the program now, then close it."
$deadline = (Get-Date).AddSeconds($TimeoutSeconds)
while ((Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }

$afterText = Snapshot $after
"`n=== difference ==="

if ($beforeText -eq $afterText) {
    "No changes under $Key."
    exit 0
}

$beforeLines = @()
$afterLines = @()
if ($beforeText) { $beforeLines = $beforeText -split "`r?`n" }
if ($afterText)  { $afterLines  = $afterText  -split "`r?`n" }

"Added:"
$afterLines | Where-Object { $_ -and ($beforeLines -notcontains $_) } | ForEach-Object { "  + $_" }
"Removed:"
$beforeLines | Where-Object { $_ -and ($afterLines -notcontains $_) } | ForEach-Object { "  - $_" }

"`nFiles: $before, $after"