# Build the Autoruns portable package.
#   autoruns-portable.exe          = module + autoruns.ini + payload.7z
#   autoruns-portable-stub.exe     = module + autoruns-stub.ini + stub payload.7z
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1                  # real Autoruns
#   powershell -ExecutionPolicy Bypass -File .\build.ps1 -Stub            # stub for tests
#   powershell -ExecutionPolicy Bypass -File .\build.ps1 -Module "C:\x\7zsd_All_x64.sfx"
#
# The real build needs payload\Autoruns.exe (downloaded from Microsoft).
# The stub build compiles stub\autoruns_stub.c with MSVC instead.

param(
    [switch]$Stub,
    [switch]$Download,
    [string]$Module = "",
    [string]$SevenZip = "",
    [string]$VcVars = ""
)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot

if (-not $Module) {
    foreach ($candidate in @(
        (Join-Path $here "..\..\output\7zsd_LZMA.sfx"),
        (Join-Path $here "..\..\port_2606\output\7zsd_LZMA.sfx")
    )) {
        if (Test-Path $candidate) { $Module = $candidate; break }
    }
}
if (-not $Module) { throw "Module not found, pass -Module <path to 7zsd_LZMA.sfx>" }
if (-not (Test-Path $Module)) { throw "Module not found: $Module" }

if (-not $SevenZip) {
    foreach ($candidate in @(
        "C:\Program Files\7-Zip\7z.exe",
        (Join-Path $here "..\..\tools\7z.exe")
    )) {
        if (Test-Path $candidate) { $SevenZip = $candidate; break }
    }
}
if (-not $SevenZip) { throw "7z.exe not found, pass -SevenZip <path>" }

$configFile = Join-Path $here "autoruns.ini"
$exeName    = "autoruns-portable.exe"

# ---- stage the payload -------------------------------------------------
$stage = Join-Path $env:TEMP "autoruns-portable-build"
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage -Force | Out-Null

if ($Stub) {
    $configFile = Join-Path $here "autoruns-stub.ini"
    $exeName    = "autoruns-portable-TEST-STUB.exe"

    Write-Host ""
    Write-Host "ВНИМАНИЕ: собирается ТЕСТОВАЯ ЗАГЛУШКА, а не Autoruns." -ForegroundColor Yellow
    Write-Host "Она показывает своё окно лицензии и не запускает Autoruns.exe." -ForegroundColor Yellow
    Write-Host "Боевой пакет: .\build.ps1 при наличии payload\Autoruns.exe." -ForegroundColor Yellow
    Write-Host ""

    $src = Join-Path $here "stub\autoruns_stub.c"
    $obj = Join-Path $stage "autoruns_stub.obj"
    $out = Join-Path $stage "Autoruns.exe"

    if (-not $VcVars) {
        foreach ($candidate in @(
            "C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat",
            "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvarsall.bat",
            "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
        )) {
            if (Test-Path $candidate) { $VcVars = $candidate; break }
        }
    }
    if (-not (Test-Path $VcVars)) { throw "MSVC not found, pass -VcVars <vcvarsall.bat>" }

    $quoted = "`"$VcVars`""
    & cmd /c "call $quoted x86 >nul 2>&1 && cl /nologo /utf-8 /O1 /MT /W3 `"$src`" /Fe:`"$out`" /Fo:`"$obj`" /link user32.lib advapi32.lib /SUBSYSTEM:WINDOWS" | Out-Null
    if (-not (Test-Path $out)) { throw "stub build failed (check MSVC toolchain)" }

    Write-Host "  stub    : $out"
}
else {
    $realExe = Join-Path $here "payload\Autoruns.exe"
    if (-not (Test-Path $realExe) -and $Download) {
        Write-Host "Downloading Autoruns from Microsoft Sysinternals..."
        $url = "https://download.sysinternals.com/files/Autoruns.zip"
        $zip = Join-Path $env:TEMP "Autoruns.zip"
        $unzip = Join-Path $env:TEMP "Autoruns-unpack"
        Remove-Item $zip, $unzip -Recurse -Force -ErrorAction SilentlyContinue
        Invoke-WebRequest -Uri $url -OutFile $zip -UseBasicParsing
        Expand-Archive -Path $zip -DestinationPath $unzip -Force
        $found = Get-ChildItem $unzip -Filter "Autoruns.exe" -Recurse | Select-Object -First 1
        if (-not $found) { throw "Autoruns.exe not found in the downloaded archive" }
        Copy-Item $found.FullName $realExe -Force
    }
    if (-not (Test-Path $realExe)) {
        throw "payload\Autoruns.exe is missing. Run .\build.ps1 -Download or download Autoruns from Microsoft Sysinternals and place Autoruns.exe in payload\."
    }
    Copy-Item $realExe $stage -Force
}

# payload\*.txt etc. also -stage: copy any non-exe extras
Get-ChildItem (Join-Path $here "payload") -File -ErrorAction SilentlyContinue |
  Where-Object { $_.Name -ne "Autoruns.exe" -and $_.Name -ne ".gitignore" -and $_.Name -ne "README.txt" } |
  ForEach-Object { Copy-Item $_.FullName $stage -Force }

# ---- build archive + sfx ----------------------------------------------
$archive = Join-Path $here "payload.7z"
$exe     = Join-Path $here $exeName

Remove-Item $archive -Force -ErrorAction SilentlyContinue
Push-Location $stage
try {
    & $SevenZip a -t7z -m0=lzma -md=12 -mx=5 -y $archive "*" | Out-Null
}
finally { Pop-Location }
if (-not (Test-Path $archive)) { throw "archive build failed" }

Remove-Item $exe -Force -ErrorAction SilentlyContinue
cmd /c "copy /b `"$Module`" + `"$configFile`" + `"$archive`" `"$exe`"" | Out-Null
if (-not (Test-Path $exe)) { throw "$exeName build failed" }

if (-not (Test-Path (Join-Path $here "Data"))) {
    throw "Data folder is missing: it must stay next to the exe"
}

"OK"
"  module : $Module"
"  config : $configFile"
"  archive: $archive ($((Get-Item $archive).Length) bytes)"
"  exe    : $exe ($((Get-Item $exe).Length) bytes, version $((Get-Item $exe).VersionInfo.FileVersion))"