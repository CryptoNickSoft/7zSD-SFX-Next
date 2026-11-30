$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "..\..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$seven  = Get-Sfx7zPath
$modDir = Join-Path $projRoot "output"
$root = New-SfxWorkDir "test_volumes"
if (Test-Path $root) { Remove-Item $root -Recurse -Force -ErrorAction SilentlyContinue }
New-Item -ItemType Directory $root -Force | Out-Null
$req = Get-Command $seven -ErrorAction SilentlyContinue
$std = @("7zsd.sfx","7zsd_x64.sfx","7zsd_LZMA.sfx","7zsd_LZMA_x64.sfx","7zsd_LZMA2.sfx","7zsd_LZMA2_x64.sfx","7zsd_Deflate.sfx","7zsd_Deflate_x64.sfx","7zsd_PPMd.sfx","7zsd_PPMd_x64.sfx","7zsd_All.sfx","7zsd_All_x64.sfx")
$mods = @(Get-ChildItem $modDir -Filter "*.sfx" | Where-Object { $std -contains $_.Name } | Sort-Object Name)
if ($mods.Count -ne 12) { throw "ожидалось 12 модулей, нашёл $($mods.Count)" }

# --- 1. несжимаемый payload -> многотомный архив (том 32KB) ----------------
$payload = Join-Path $root "payload"
New-Item -ItemType Directory $payload -Force | Out-Null
$bytes = New-Object byte[] (400KB); (New-Object System.Random 2026).NextBytes($bytes)
[IO.File]::WriteAllBytes((Join-Path $payload "data.bin"), $bytes)
Set-Content (Join-Path $payload "hello.txt") "vol" -Encoding ASCII
function Build-Vols([string]$codec) {
    $base = Join-Path $root ("split_" + $codec + ".7z")
    Get-ChildItem ($base + ".*") -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
    if (Test-Path $base) { Remove-Item $base -Force }
    Push-Location $payload
    try {
        switch ($codec) {
            "lzma"    { & $seven a -t7z -m0=lzma -mx=1 "-v32k" -y $base "*" | Out-Null }
            "lzma2"   { & $seven a -t7z -m0=lzma2 -mx=1 "-v32k" -y $base "*" | Out-Null }
            "deflate" { & $seven a -t7z -m0=deflate -mhc=off -mx=1 "-v32k" -y $base "*" | Out-Null }
            "ppmd"    { & $seven a -t7z -m0=ppmd -mhc=off -mx=1 "-v32k" -y $base "*" | Out-Null }
        }
        if ($LASTEXITCODE -ne 0) { throw ("7z a failed for " + $codec + ": " + $LASTEXITCODE) }
    } finally { Pop-Location }
    $v = @(Get-ChildItem ($base + ".*") | Sort-Object Name)
    if ($v.Count -lt 2) { throw ("too few volumes for " + $codec + ": " + $v.Count) }
    Write-Host ("volumes " + $codec + ": " + $v.Count)
    return , $v
}

function Codec-For([string]$moduleName) {
    if ($moduleName -like "*Deflate*") { return "deflate" }
    if ($moduleName -like "*PPMd*")    { return "ppmd" }
    if ($moduleName -like "*LZMA2*")   { return "lzma2" }
    return "lzma"
}

# --- 2. построение кейса -----------------------------------------------
function Build-Case($modPath, $vols, $baseName, $style) {
    $d = Join-Path $root ("c_" + [IO.Path]::GetFileNameWithoutExtension($baseName) + "_s" + $style)
    New-Item -ItemType Directory $d -Force | Out-Null
    $cfg = Join-Path $d "cfg.txt"
    $lines = @(';!@Install@!UTF-8!', ("Title=`"{0}`"" -f $baseName), 'GUIMode="2"',
        ("InstallPath=`"{0}\`extract`"" -f $d.Replace("\","\\")), 'RunProgram="cmd.exe /c exit"')
    if ($style -eq 1) { $lines += 'VolumeNameStyle="1"' }
    $lines += ';!@InstallEnd@!'
    [IO.File]::WriteAllText($cfg, ($lines -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)

    $exeName = if ($style -eq 0) { "$baseName.001.exe" } else { "$baseName.exe" }
    $exe = Join-Path $d $exeName
    $fs = [IO.File]::Create($exe)
    foreach ($p in @($modPath, $cfg)) { $i = [IO.File]::OpenRead($p); try { $i.CopyTo($fs) } finally { $i.Dispose() } }
    if ($style -eq 0) {
        $i = [IO.File]::OpenRead($vols[0].FullName); try { $i.CopyTo($fs) } finally { $i.Dispose() }
        $fs.Dispose()
        for ($i = 1; $i -lt $vols.Count; $i++) { Copy-Item $vols[$i].FullName ("{0}\{1}.{2:D3}" -f $d, $baseName, ($i + 1)) }
    } else {
        $fs.Dispose()
        for ($i = 0; $i -lt $vols.Count; $i++) { Copy-Item $vols[$i].FullName ("{0}\{1}.{2:D3}" -f $d, $baseName, ($i + 1)) }
    }
    return @( $d, $exe )
}

# --- 3. прогон ---------------------------------------------------------
function Run-Exe($exePath) {
    $exeDir = Split-Path -Parent $exePath
    $p = Start-Process -FilePath $exePath -PassThru
    $fired = 0
    # 13 volumes and a 400 KB payload take about 8 s on a warm machine, so the
    # wait window is 30 s (100 x 300 ms) instead of the old 12 x 400 ms = 4.8 s,
    # which killed slow but perfectly healthy runs and reported TIMEOUT.
    for ($i = 0; $i -lt 100; $i++) { Start-Sleep -Milliseconds 300; if ($p.HasExited) { $fired = 1; break } }
    if ($p.HasExited) { $rc = "$($p.ExitCode)" } else { [void]$p.Kill(); $rc = "TIMEOUT" }
    $hello = Test-Path (Join-Path $exeDir "extract\hello.txt")
    $data  = Test-Path (Join-Path $exeDir "extract\data.bin")
    return @( $rc, $hello, $data )
}

$volCache = @{}
$results = New-Object System.Collections.Generic.List[string]
$fails = 0
foreach ($mod in $mods) {
    $base = [IO.Path]::GetFileNameWithoutExtension($mod.Name)
    $codec = Codec-For $mod.Name
    if (-not $volCache.ContainsKey($codec)) { $volCache[$codec] = Build-Vols $codec }
    $vols = $volCache[$codec]
    foreach ($style in 0, 1) {
        $built = Build-Case $mod.FullName $vols $base $style
        $r = Run-Exe $built[1]
        $ok = ($r[0] -eq "0" -and $r[1] -eq $true -and $r[2] -eq $true)
        if (-not $ok) { $fails++ }
        $results.Add(("{0,-22} style{1}: rc={2,-3} hello={3,-5} data={4} => {5}" -f `
            $mod.Name, $style, $r[0], $r[1], $r[2], $(if($ok){"OK"}else{"FAIL"})))
    }
}
$results | ForEach-Object { $_ }
"---"
"fail: " + $fails + " / " + ($mods.Count * 2)