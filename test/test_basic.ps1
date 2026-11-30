$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "..\..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$seven = Get-Sfx7zPath
$modDir = Join-Path $projRoot "output"
$outRoot = New-SfxWorkDir "port_basic"
if (Test-Path $outRoot) { Remove-Item $outRoot -Recurse -Force }
New-Item -ItemType Directory $outRoot -Force | Out-Null

function MakeArchive($method, $path) {
    $src = Join-Path $outRoot ("src_" + $method)
    New-Item -ItemType Directory $src -Force | Out-Null
    Set-Content (Join-Path $src "hello.txt") ("hello " + $method) -Encoding ASCII
    if (Test-Path $path) { Remove-Item $path -Force }
    Push-Location $src
    try {
        switch ($method) {
            "LZMA2"   { & $seven a -t7z -m0=lzma2 $path "hello.txt" | Out-Null }
            "LZMA"    { & $seven a -t7z -m0=lzma $path "hello.txt" | Out-Null }
            "Deflate" { & $seven a -t7z -m0=deflate $path "hello.txt" | Out-Null }
            "PPMd"    { & $seven a -t7z -m0=ppmd $path "hello.txt" | Out-Null }
        }
    } finally { Pop-Location }
    if (-not (Test-Path $path)) { throw "archive failed: $method" }
}

function Write-Config($path, $dir) {
    $dirEsc = $dir.Replace("\", "\\")
    $cfg = @(";!@Install@!UTF-8!", 'Title="Port test"', ('InstallPath="' + $dirEsc + '"'), 'RunProgram="cmd.exe /c exit"', ";!@InstallEnd@!")
    [IO.File]::WriteAllText($path, ($cfg -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)
}

function Run-Test($exe, $arguments, $dir, $expect, $content) {
    Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory $dir -Force | Out-Null
    if ($arguments) { $p = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru }
    else { $p = Start-Process -FilePath $exe -PassThru }
    for ($i = 0; $i -lt 40; $i++) { Start-Sleep -Milliseconds 300; if ($p.HasExited) { break } }
    if (-not $p.HasExited) { [void]$p.CloseMainWindow(); Start-Sleep -Milliseconds 500; if (-not $p.HasExited) { $p.Kill(); return "TIMEOUT" } }
    $file = Join-Path $dir $expect
    if (-not (Test-Path $file)) { return ("FAIL exit=" + $p.ExitCode + " no file") }
    $text = (Get-Content $file -Raw).Trim()
    if ($content -and $text -ne $content) { return ("FAIL content='" + $text + "'") }
    if ($p.ExitCode -ne 0) { return ("FAIL exit=" + $p.ExitCode) }
    return "PASS"
}

$mods = @(
    @{ name = "7zsd.sfx";            method = "LZMA" }, @{ name = "7zsd_x64.sfx";        method = "LZMA" },
    @{ name = "7zsd_LZMA.sfx";       method = "LZMA" }, @{ name = "7zsd_LZMA_x64.sfx";   method = "LZMA" },
    @{ name = "7zsd_LZMA2.sfx";      method = "LZMA2" }, @{ name = "7zsd_LZMA2_x64.sfx"; method = "LZMA2" },
    @{ name = "7zsd_Deflate.sfx";    method = "Deflate" }, @{ name = "7zsd_Deflate_x64.sfx"; method = "Deflate" },
    @{ name = "7zsd_PPMd.sfx";       method = "PPMd" }, @{ name = "7zsd_PPMd_x64.sfx";   method = "PPMd" },
    @{ name = "7zsd_All.sfx";        method = "LZMA2" }, @{ name = "7zsd_All_x64.sfx";   method = "LZMA2" }
)

$archives = @{}
foreach ($m in @("LZMA", "LZMA2", "Deflate", "PPMd")) { $archives[$m] = Join-Path $outRoot ("payload_" + $m + ".7z"); MakeArchive $m $archives[$m] }

$results = New-Object System.Collections.Generic.List[string]
foreach ($mod in $mods) {
    $exePath = Join-Path $modDir $mod.name
    $method = $mod.method
    $arch = $archives[$method]
    $base = [IO.Path]::GetFileNameWithoutExtension($mod.name)

    $dirClassic = Join-Path $outRoot ("out_" + $base + "_classic")
    $cfg = Join-Path $outRoot ("cfg_" + $base + ".txt")
    Write-Config $cfg $dirClassic
    $exeCopy = Join-Path $outRoot ($base + "_classic.exe")
    cmd /c ("copy /b `"{0}`" + `"{1}`" + `"{2}`" `"{3}`"" -f $exePath, $cfg, $arch, $exeCopy) | Out-Null
    $r1 = Run-Test $exeCopy "" $dirClassic "hello.txt" ("hello " + $method)

    $results.Add(("{0,-22} classic={1}" -f $mod.name, $r1))
}

$results | ForEach-Object { $_ }
"---"
"total: " + $results.Count
$bad = @($results | Where-Object { $_ -match "FAIL|TIMEOUT" }).Count
"failed: " + $bad