$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "..\..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$seven  = Get-Sfx7zPath
$modDir = Join-Path $projRoot "output"
$root = New-SfxWorkDir "test_big2"
if (Test-Path $root) { Remove-Item $root -Recurse -Force -ErrorAction SilentlyContinue }
New-Item -ItemType Directory $root -Force | Out-Null
$mods = @(Get-ChildItem $modDir -Filter "*.sfx" | Sort-Object Name)

$payload = Join-Path $root "payload"
New-Item -ItemType Directory $payload -Force | Out-Null
$bytes = New-Object byte[] (80MB); (New-Object System.Random 2026).NextBytes($bytes)
[IO.File]::WriteAllBytes((Join-Path $payload "data.bin"), $bytes)
Set-Content (Join-Path $payload "hello.txt") "big" -Encoding ASCII

function BuildArch($codec) {
    $arc = Join-Path $root ("big_" + $codec + ".7z")
    Push-Location $payload
    & $seven a -t7z ("-m0=" + $codec) "-md=32m" -mx=9 -y $arc "*" | Out-Null
    $rc = $LASTEXITCODE
    Pop-Location
    if ($rc -ne 0) { throw "7z a $codec failed: $rc" }
    $m = (& $seven l -slt $arc 2>&1 | Select-String '^Method =' | Select-Object -First 1).Line.Trim()
    Write-Host ("  архив {0}: {1}" -f ([IO.Path]::GetFileName($arc)), $m)
    return ,$arc
}

function RunSfx($modPath, $arc) {
    $mn = [IO.Path]::GetFileNameWithoutExtension($modPath)
    $an = [IO.Path]::GetFileNameWithoutExtension($arc)
    $d = Join-Path $root ("x_" + $mn + "_" + $an)
    New-Item -ItemType Directory $d -Force | Out-Null
    $dst = Join-Path $d "extract"
    $cfg = Join-Path $d "cfg.txt"
    $lines = @(';!@Install@!UTF-8!', 'Title="big"', 'GUIMode="2"',
        ('InstallPath="{0}"' -f ($dst.Replace("\","\\"))), 'RunProgram="cmd.exe /c exit"', ';!@InstallEnd@!')
    [IO.File]::WriteAllText($cfg, (($lines -join "`r`n") + "`r`n"), [Text.Encoding]::ASCII)
    $exe = Join-Path $d ("s.exe")
    $fs = [IO.File]::Create($exe)
    foreach ($p in @($modPath, $cfg, $arc)) { $i = [IO.File]::OpenRead($p); try { $i.CopyTo($fs) } finally { $i.Dispose() } }
    $fs.Dispose()
    $p = Start-Process -FilePath $exe -PassThru
    $fired = 0
    for ($i = 0; $i -lt 40; $i++) { Start-Sleep -Milliseconds 500; if ($p.HasExited) { $fired = 1; break } }
    $rc = if ($p.HasExited) { "$($p.ExitCode)" } else { [void]$p.Kill(); "TIMEOUT" }
    $hello = Test-Path (Join-Path $dst "hello.txt")
    $data  = Test-Path (Join-Path $dst "data.bin")
    return @($mn, $rc, $hello, $data)
}

# LZMA -md=32m доступен всем модулям (все извлекли lzma в кросстесте)
# LZMA2 -md=32m — только LZMA2/All (узкие остальные LZMA не заданы под lzma2)
# LZMA-capable modules only: Base/LZMA/LZMA2/All (+ dialogs variant if built).
# Deflate and PPMd have no LZMA decoder by design (see test_cross3 expectations).
$lzmaMods = @("7zsd.sfx","7zsd_x64.sfx","7zsd_LZMA.sfx","7zsd_LZMA_x64.sfx","7zsd_LZMA2.sfx","7zsd_LZMA2_x64.sfx","7zsd_All.sfx","7zsd_All_x64.sfx")
foreach ($d in @("7zsd_LZMA_Dialogs.sfx","7zsd_LZMA_Dialogs_x64.sfx")) {
    if (Test-Path (Join-Path $modDir $d)) { $lzmaMods += $d }
}
$lzma2Mods = @("7zsd_LZMA2.sfx","7zsd_LZMA2_x64.sfx","7zsd_All.sfx","7zsd_All_x64.sfx")

foreach ($t in @(
    @{ codec="lzma";  mods=$lzmaMods },
    @{ codec="lzma2"; mods=$lzma2Mods }
)) {
    $arc = BuildArch $t.codec
    Write-Output ("== {0} -md=32m на модулях: {1}" -f $t.codec, ($t.mods -join ", "))
    foreach ($mn in $t.mods) {
        $r = RunSfx (Join-Path $modDir $mn) $arc
        $ok = ($r[1] -eq "0" -and $r[2] -eq $true -and $r[3] -eq $true)
        Write-Output ("  {0,-22} {1}: rc={2,-3} hello={3,-5} data={4} => {5}" -f `
            $r[0], $t.codec, $r[1], $r[2], $r[3], $(if($ok){"OK"}else{"FAIL"}))
    }
}
"--- done ---"