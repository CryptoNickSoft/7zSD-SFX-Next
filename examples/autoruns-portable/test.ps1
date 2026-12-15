# End-to-end test of the portable wrapper with the stub payload.
#
# Verifies:
#   1. the stub writes HKCU\Software\Sysinternals\Autoruns while it runs;
#   2. the wrapper removes that key when the application exits;
#   3. the log shows the snapshot restore;
#   4. a second run sees a clean registry again.
#
# Usage: powershell -ExecutionPolicy Bypass -File .\test.ps1
#        powershell -ExecutionPolicy Bypass -File .\test.ps1 -VcVars "C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"

param(
    [string]$VcVars = "",
    [string]$Module = "",
    [string]$SevenZip = ""
)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$key = "HKCU:\Software\Sysinternals\Autoruns"
$marker = Join-Path $env:TEMP "autoruns-stub-wrote.txt"
$log = Join-Path $env:TEMP "AutorunsPortableStub.log"
$exe = Join-Path $here "autoruns-portable-TEST-STUB.exe"
$backup = Join-Path $env:TEMP "autoruns-eula-backup.reg"
$hadKey = Test-Path $key

function Assert($condition, $message) {
    if (-not $condition) { throw "FAIL: $message" }
    "  PASS: $message"
}

# Back up a pre-existing EULA acceptance so the test does not destroy it.
if ($hadKey) {
    & reg.exe export "HKCU\Software\Sysinternals\Autoruns" "$backup" /y | Out-Null
}
Remove-Item $key -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item $marker, $log -Force -ErrorAction SilentlyContinue

try {
    "== build =="
    $buildArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", (Join-Path $here "build.ps1"), "-Stub")
    if ($VcVars)    { $buildArgs += @("-VcVars", $VcVars) }
    if ($Module)    { $buildArgs += @("-Module", $Module) }
    if ($SevenZip)  { $buildArgs += @("-SevenZip", $SevenZip) }
    & powershell @buildArgs
    if (-not (Test-Path $exe)) { throw "FAIL: $exe not built" }

    "== run 1: EULA accepted, registry written =="
    $env:AUTORUNS_STUB_AUTO = "1"
    $env:AUTORUNS_STUB_MARKER = $marker
    try {
        $p = Start-Process -FilePath $exe -PassThru -Wait
    }
    finally {
        Remove-Item Env:\AUTORUNS_STUB_AUTO -ErrorAction SilentlyContinue
        Remove-Item Env:\AUTORUNS_STUB_MARKER -ErrorAction SilentlyContinue
    }
    Assert ($p.ExitCode -eq 0) "wrapper exit code 0"
    Assert (Test-Path $marker) "stub wrote the registry (marker present)"
    Assert (-not (Test-Path $key)) "registry key removed after exit"
    $text = Get-Content $log -Raw
    Assert ($text -match "registry-restore\] restored") "log shows snapshot restore"

    "== run 2: clean start, EULA written and deleted again =="
    Remove-Item $marker -Force -ErrorAction SilentlyContinue
    $env:AUTORUNS_STUB_AUTO = "1"
    $env:AUTORUNS_STUB_MARKER = $marker
    try {
        $p = Start-Process -FilePath $exe -PassThru -Wait
    }
    finally {
        Remove-Item Env:\AUTORUNS_STUB_AUTO -ErrorAction SilentlyContinue
        Remove-Item Env:\AUTORUNS_STUB_MARKER -ErrorAction SilentlyContinue
    }
    Assert (Test-Path $marker) "stub wrote the registry again"
    Assert (-not (Test-Path $key)) "registry key removed after the second exit"

    "== result: PASS =="
}
finally {
    Remove-Item Env:\AUTORUNS_STUB_AUTO -ErrorAction SilentlyContinue
    Remove-Item $marker, $log -Force -ErrorAction SilentlyContinue
    if ($hadKey) {
        Remove-Item $key -Recurse -Force -ErrorAction SilentlyContinue
        & reg.exe import "$backup" | Out-Null
        Remove-Item $backup -Force -ErrorAction SilentlyContinue
    }
}