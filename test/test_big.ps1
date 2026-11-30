$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "..\..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$seven  = Get-Sfx7zPath
$modDir = Join-Path $projRoot "output"
$root = New-SfxWorkDir "test_big"
if (Test-Path $root) { Remove-Item $root -Recurse -Force -ErrorAction SilentlyContinue }
New-Item -ItemType Directory $root -Force | Out-Null
$std = @("7zsd.sfx","7zsd_x64.sfx","7zsd_LZMA.sfx","7zsd_LZMA_x64.sfx","7zsd_LZMA2.sfx","7zsd_LZMA2_x64.sfx","7zsd_Deflate.sfx","7zsd_Deflate_x64.sfx","7zsd_PPMd.sfx","7zsd_PPMd_x64.sfx","7zsd_All.sfx","7zsd_All_x64.sfx")
$mods = @(Get-ChildItem $modDir -Filter "*.sfx" | Where-Object { $std -contains $_.Name } | Sort-Object Name)
if ($mods.Count -ne 12) { throw "ожидалось 12 модулей, нашёл $($mods.Count)" }

# --- 1. большой несжимаемый payload (80MB) ---
$payload = Join-Path $root "payload"
New-Item -ItemType Directory $payload -Force | Out-Null
$bytes = New-Object byte[] (80MB); (New-Object System.Random 2026).NextBytes($bytes)
[IO.File]::WriteAllBytes((Join-Path $payload "data.bin"), $bytes)
Set-Content (Join-Path $payload "hello.txt") "big" -Encoding ASCII

function BuildArch($method, $dict) {
    $arc = Join-Path $root ("big_" + $method + ".7z")
    Push-Location $payload
    if ($dict) { & $seven a -t7z ("-m0=" + $method) ("-md=" + $dict) -mx=9 -y $arc "*" | Out-Null }
    else       { & $seven a -t7z ("-m0=" + $method) -mx=9 -y $arc "*" | Out-Null }
    $rc = $LASTEXITCODE
    Pop-Location
    if ($rc -ne 0) { throw "7z a $method failed: $rc" }
    # показать выбранный словарь
    $prop = & $seven l -slt $arc 2>&1 | Select-String '^Method =' | Select-Object -First 1
    Write-Host ("  big_{0}.7z: {1}" -f $method, $prop.Line.Trim())
    return $arc
}

function RunSfx($modPath, $arc) {
    $name = [IO.Path]::GetFileNameWithoutExtension((Split-Path $modPath -Leaf))
    $d = Join-Path $root ("x_" + $name + "_" + [IO.Path]::GetFileNameWithoutExtension((Split-Path $arc -Leaf)))
    New-Item -ItemType Directory $d -Force | Out-Null
    $cfg = Join-Path $d "cfg.txt"
    $lines = @(';!@Install@!UTF-8!', ("Title=`"big`""), 'GUIMode="2"',
        ("InstallPath=`"{0}\`extract`"" -f $d.Replace("\","\\")), 'RunProgram="cmd.exe /c exit"', ';!@InstallEnd@!')
    [IO.File]::WriteAllText($cfg, ($lines -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)
    $exe = Join-Path $d ("s_" + $name + ".exe")
    $fs = [IO.File]::Create($exe)
    foreach ($p in @($modPath, $cfg, $arc)) { $i = [IO.File]::OpenRead($p); try { $i.CopyTo($fs) } finally { $i.Dispose() } }
    $fs.Dispose()
    $p = Start-Process -FilePath $exe -PassThru
    $fired = 0
    for ($i = 0; $i -lt 30; $i++) { Start-Sleep -Milliseconds 500; if ($p.HasExited) { $fired = 1; break } }
    if ($p.HasExited) { $rc = "$($p.ExitCode)" } else { [void]$p.Kill(); $rc = "TIMEOUT" }
    $hello = Test-Path (Join-Path $d "extract\hello.txt")
    $data  = Test-Path (Join-Path $d "extract\data.bin")
    return @( $name, $rc, $hello, $data )
}

# --- 2. тесты: LZMA(-md=32m) и LZMA2(-md=32m) на всех модулях ---
foreach ($m in @(
    @{ codec="lzma";  dict="32m";  mods=@("7zsd.sfx","7zsd_x64.sfx","7zsd_LZMA.sfx","7zsd_LZMA_x64.sfx","7zsd_LZMA2.sfx","7zsd_LZMA2_x64.sfx","7zsd_All.sfx","7zsd_All_x64.sfx") },
    @{ codec="lzma2"; dict="32m";  mods=@("7zsd_LZMA2.sfx","7zsd_LZMA2_x64.sfx","7zsd_All.sfx","7zsd_All_x64.sfx") }
)) {
    $arc = BuildArch $m.codec $m.dict
    Write-Output ("== {0} (-md={1}) на модулях: {2}" -f $m.codec, $m.dict, ($m.mods -join ", "))
    foreach ($mn in $m.mods) {
        $mp = Join-Path $modDir $mn
        $r = RunSfx $mp $arc
        $ok = ($r[1] -eq "0" -and $r[2] -eq $true -and $r[3] -eq $true)
        Write-Output ("  {0,-22} {1} <- {2}: rc={3,-3} hello={4,-5} data={5} => {6}" -f `
            $mn, $r[1], $m.codec, $r[1], $r[2], $r[3], $(if($ok){"OK"}else{"FAIL"}))
    }
}
"--- done ---"