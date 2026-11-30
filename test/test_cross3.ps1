$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "..\..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$seven  = Get-Sfx7zPath
$modDir = Join-Path $projRoot "output"
$outRoot = New-SfxWorkDir "port_cross3"
if (Test-Path $outRoot) { Remove-Item $outRoot -Recurse -Force -ErrorAction SilentlyContinue }
New-Item -ItemType Directory $outRoot -Force | Out-Null

function Stitch([string[]]$parts, [string]$dst) {
    $fs = [IO.File]::Create($dst)
    try { foreach ($p in $parts) { $in = [IO.File]::OpenRead($p); try { $in.CopyTo($fs) } finally { $in.Dispose() } } }
    finally { $fs.Dispose() }
}

# payload must be incompressible, otherwise 7-Zip stores a tiny file with Copy
# and any module extracts it regardless of its codec set
function MakeArchive([string]$method, [string]$path) {
    $src = Join-Path $outRoot ("xsrc_" + $method)
    New-Item -ItemType Directory $src -Force | Out-Null
    $blob = Join-Path $src "blob.bin"
    if (-not (Test-Path $blob)) {
        $bytes = New-Object byte[] (128KB)
        (New-Object System.Random 20261125).NextBytes($bytes)
        [IO.File]::WriteAllBytes($blob, $bytes)
    }
    Set-Content (Join-Path $src "hello.txt") ("hello-" + $method) -Encoding ASCII
    if (Test-Path $path) { Remove-Item $path -Force }
    Push-Location $src
    try {
        # -mhc=off keeps the 7z header uncompressed: the probe must test the
        # data codec only, not the module's ability to decode an LZMA header
        & $seven a -t7z ("-m0=" + $method) -mhc=off -mx=1 -y $path "hello.txt" "blob.bin" | Out-Null
        if ($LASTEXITCODE -ne 0) { throw ("7z a failed: " + $method) }
    } finally { Pop-Location }
}

function Write-Config($path, $dir) {
    $dirEsc = $dir.Replace("\", "\\")
    $cfg = @(";!@Install@!UTF-8!", ('InstallPath="' + $dirEsc + '"'), 'GUIMode="2"',
        'RunProgram="cmd.exe /c exit"', ";!@InstallEnd@!")
    [IO.File]::WriteAllText($path, ($cfg -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)
}

# codec sets follow build_port.cmd: Base/LZMA = LZMA family without LZMA2,
# LZMA2 = LZMA + LZMA2, Deflate = deflate only, PPMd = ppmd only, All = everything
$mods = @(
    @{ name="7zsd.sfx";          ok=@("lzma") },
    @{ name="7zsd_x64.sfx";      ok=@("lzma") },
    @{ name="7zsd_LZMA.sfx";     ok=@("lzma") },
    @{ name="7zsd_LZMA_x64.sfx"; ok=@("lzma") },
    @{ name="7zsd_LZMA2.sfx";    ok=@("lzma","lzma2") },
    @{ name="7zsd_LZMA2_x64.sfx";ok=@("lzma","lzma2") },
    @{ name="7zsd_Deflate.sfx";  ok=@("deflate") },
    @{ name="7zsd_Deflate_x64.sfx"; ok=@("deflate") },
    @{ name="7zsd_PPMd.sfx";     ok=@("ppmd") },
    @{ name="7zsd_PPMd_x64.sfx"; ok=@("ppmd") },
    @{ name="7zsd_All.sfx";      ok=@("lzma","lzma2","deflate","ppmd") },
    @{ name="7zsd_All_x64.sfx";  ok=@("lzma","lzma2","deflate","ppmd") }
)

$archives = @{}
foreach ($m in @("lzma","lzma2","deflate","ppmd")) { $archives[$m] = Join-Path $outRoot ("a_" + $m + ".7z"); MakeArchive $m $archives[$m] }

function Run-Probe($exe, $dir) {
    Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory $dir -Force | Out-Null
    $p = Start-Process -FilePath $exe -PassThru
    for ($i = 0; $i -lt 20; $i++) { Start-Sleep -Milliseconds 300; if ($p.HasExited) { break } }
    # an unsupported codec makes the module show a modal error dialog even in
    # GUIMode=2 (SfxErrorDialog at main.cpp:1065), so close it and judge by files
    if (-not $p.HasExited) {
        [void]$p.CloseMainWindow()
        for ($i = 0; $i -lt 10; $i++) { Start-Sleep -Milliseconds 300; if ($p.HasExited) { break } }
    }
    if (-not $p.HasExited) { [void]$p.Kill(); return "TIMEOUT" }
    if (Test-Path (Join-Path $dir "hello.txt")) { return "EXTRACTED" }
    return "REJECTED"
}

$results = New-Object System.Collections.Generic.List[string]
$errCount = 0
foreach ($mod in $mods) {
    $exePath = Join-Path $modDir $mod.name
    $base = [IO.Path]::GetFileNameWithoutExtension($mod.name)
    $lineParts = @(("{0,-22}" -f $mod.name))
    foreach ($codec in @("lzma","lzma2","deflate","ppmd")) {
        $dir = Join-Path $outRoot ("xout_" + $base + "_" + $codec)
        $cfg = Join-Path $outRoot ("xcfg_" + $base + "_" + $codec + ".txt")
        Write-Config $cfg $dir
        $exeCopy = Join-Path $outRoot ($base + "_" + $codec + ".exe")
        Stitch @($exePath, $cfg, $archives[$codec]) $exeCopy
        $res = Run-Probe $exeCopy $dir
        $expected = if ($mod.ok -contains $codec) { "EXTRACTED" } else { "REJECTED" }
        $judge = if ($res -eq $expected) { "OK" } else { "ERR($res)" }
        if ($judge -ne "OK") { $errCount++ }
        $lineParts += ("{0}={1}" -f $codec, $judge)
    }
    $results.Add(($lineParts -join "  "))
}
$results | ForEach-Object { $_ }
"---"
"mismatch/timeout: " + $errCount
