$ErrorActionPreference = "Stop"

. (Join-Path $PSScriptRoot "..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$root = New-SfxWorkDir "loader_args"
$seven = Get-Sfx7zPath
$mod = Join-Path $projRoot "output\7zsd_LZMA.sfx"
if (-not (Test-Path $mod)) { throw "module not found: $mod" }

function New-Archive([string]$srcDir, [string]$archive)
{
    if (Test-Path $archive) { Remove-Item $archive -Force }
    Push-Location $srcDir
    try { & $seven a -t7z -m0=lzma $archive *.* | Out-Null } finally { Pop-Location }
    if (-not (Test-Path $archive)) { throw "archive failed: $archive" }
}

function New-Config([string]$path, [string]$installDir, [string]$run, [string]$log, [string[]]$extra)
{
    $escDir = $installDir.Replace("\", "\\")
    $escLog = $log.Replace("\", "\\")
    $lines = @(
        ";!@Install@!UTF-8!",
        'Title="Loader args test"',
        'GUIMode="2"',
        ('InstallPath="' + $escDir + '"'),
        ('RunProgram="' + $run + '"'),
        ('LogFile="' + $escLog + '"')
    )
    if ($extra) { $lines += $extra }
    $lines += ";!@InstallEnd@!"
    [IO.File]::WriteAllText($path, ($lines -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)
}

function Build-Exe([string]$out, [string]$cfg, [string]$archive)
{
    $cmd = "copy /b `"$mod`" + `"$cfg`""
    if ($archive) { $cmd += " + `"$archive`"" }
    $cmd += " `"$out`""
    cmd /c $cmd | Out-Null
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $out)) { throw "build failed: $out" }
}

function Invoke-Exe([string]$exe, [string]$argsLine, [int]$timeoutSec = 20)
{
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $exe
    $psi.Arguments = $argsLine
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($psi)
    if (-not $p.WaitForExit($timeoutSec * 1000))
    {
        try { $p.Kill() } catch {}
        throw "timeout: $exe"
    }
    return $p.ExitCode
}

function Reset-Dir([string]$dir)
{
    if (Test-Path $dir) { Remove-Item $dir -Recurse -Force }
    New-Item -ItemType Directory $dir -Force | Out-Null
}

function Assert-Arg([string]$installDir, [string]$name, [string]$expected)
{
    $file = Join-Path $installDir "args.txt"
    if (-not (Test-Path $file)) { throw "no args.txt in $installDir" }
    $text = [IO.File]::ReadAllText($file)
    $needle = $name + "=" + $expected
    if ($text.IndexOf($needle, [StringComparison]::Ordinal) -lt 0)
    {
        throw "expected '" + $needle + "' in: " + $text.Replace("`r`n", " | ")
    }
}

$results = New-Object System.Collections.Generic.List[string]
function Report([string]$name, [scriptblock]$body)
{
    try
    {
        & $body
        $results.Add("PASS  " + $name)
    }
    catch
    {
        $results.Add("FAIL  " + $name + " :: " + $_.Exception.Message)
    }
}

# Payload app: writes its command-line arguments to args.txt next to itself.
$payloadSrc = Join-Path $root "payloadsrc"
New-Item -ItemType Directory $payloadSrc -Force | Out-Null
$runCmd = "@echo off`r`nset `"OUT=%~dp0args.txt`"`r`n> `"%OUT%`" echo arg1=%~1`r`n>>`"%OUT%`" echo arg2=%~2`r`n>>`"%OUT%`" echo all=%*`r`n"
[IO.File]::WriteAllText((Join-Path $payloadSrc "run.cmd"), $runCmd, [Text.Encoding]::ASCII)
$payloadMain = Join-Path $root "payload_main.7z"
$payloadLoader = Join-Path $root "payload_loader.7z"
$payloadFixed = Join-Path $root "payload_fixed.7z"
$payloadOther = Join-Path $root "payload_other.7z"
New-Archive $payloadSrc $payloadMain
Copy-Item $payloadMain $payloadLoader -Force
Copy-Item $payloadMain $payloadFixed -Force
Copy-Item $payloadMain $payloadOther -Force

# Argument files (valid 7z, names with spaces and .7z extension).
$dummySrc = Join-Path $root "dummysrc"
New-Item -ItemType Directory $dummySrc -Force | Out-Null
Set-Content (Join-Path $dummySrc "dummy.txt") "dummy" -Encoding ASCII
$dataFile = Join-Path $root "data file.7z"
New-Archive $dummySrc $dataFile
$plainArg = "plain arg.txt"
$argLine1 = '"' + $dataFile + '"'
$argLine2 = '"' + $dataFile + '" "' + $plainArg + '"'
$argLineLoader = '"' + $payloadLoader + '" "' + $dataFile + '"'
$argLineFixedArg = '"' + $plainArg + '"'
$argLineFixedOverride = '"' + $payloadOther + '" "' + $plainArg + '"'

# 1. Embedded SFX + dropped .7z: payload stays embedded, .7z goes to RunProgram.
$installEmbedded = Join-Path $root "install_embedded"
$cfgEmbedded = Join-Path $root "cfg_embedded.txt"
$logEmbedded = Join-Path $root "embedded.log"
New-Config $cfgEmbedded $installEmbedded "run.cmd" $logEmbedded @()
$exeEmbedded = Join-Path $root "embedded.exe"
Build-Exe $exeEmbedded $cfgEmbedded $payloadMain

Report "embedded sfx passes dropped .7z to RunProgram" {
    Reset-Dir $installEmbedded
    if (Test-Path $logEmbedded) { Remove-Item $logEmbedded -Force }
    $code = Invoke-Exe $exeEmbedded $argLine1
    if ($code -ne 0) { throw "exit=" + $code }
    Assert-Arg $installEmbedded "arg1" $dataFile
    if ((Test-Path $logEmbedded) -and ((Get-Content -Raw $logEmbedded) -match '\[loader\] archive from command line'))
    {
        throw "loaded external archive in embedded sfx"
    }
}

Report "embedded sfx passes .7z plus second argument" {
    Reset-Dir $installEmbedded
    $code = Invoke-Exe $exeEmbedded $argLine2
    if ($code -ne 0) { throw "exit=" + $code }
    Assert-Arg $installEmbedded "arg1" $dataFile
    Assert-Arg $installEmbedded "arg2" $plainArg
}

# 2. Loader without Archive=: first archive argument is payload, rest goes to RunProgram.
$installLoader = Join-Path $root "install_loader"
$cfgLoader = Join-Path $root "cfg_loader.txt"
$logLoader = Join-Path $root "loader.log"
New-Config $cfgLoader $installLoader "run.cmd" $logLoader @()
$exeLoader = Join-Path $root "loader.exe"
Build-Exe $exeLoader $cfgLoader $null

Report "loader takes first .7z and passes remaining args" {
    Reset-Dir $installLoader
    if (Test-Path $logLoader) { Remove-Item $logLoader -Force }
    $code = Invoke-Exe $exeLoader $argLineLoader
    if ($code -ne 0) { throw "exit=" + $code }
    Assert-Arg $installLoader "arg1" $dataFile
    if (-not (Test-Path $logLoader)) { throw "no loader log" }
    $log = Get-Content -Raw $logLoader
    if ($log -notmatch '\[loader\] archive from command line') { throw "loader log has no archive line" }
}

# 3. Loader with Archive= fixed payload: no archive argument -> fixed payload + args pass.
$fixedDir = Join-Path $root "fixed"
New-Item -ItemType Directory $fixedDir -Force | Out-Null
Copy-Item $payloadFixed (Join-Path $fixedDir "fixed.7z") -Force
$installFixed = Join-Path $root "install_fixed"
$cfgFixed = Join-Path $fixedDir "cfg_fixed.txt"
$logFixed = Join-Path $fixedDir "fixed.log"
New-Config $cfgFixed $installFixed "run.cmd" $logFixed @('Archive="fixed.7z"')
$exeFixed = Join-Path $fixedDir "fixed_loader.exe"
Build-Exe $exeFixed $cfgFixed $null

Report "loader Archive= fixed payload passes ordinary argument" {
    Reset-Dir $installFixed
    $code = Invoke-Exe $exeFixed $argLineFixedArg
    if ($code -ne 0) { throw "exit=" + $code }
    Assert-Arg $installFixed "arg1" $plainArg
}

Report "loader Archive= is overridden by first .7z argument" {
    Reset-Dir $installFixed
    $code = Invoke-Exe $exeFixed $argLineFixedOverride
    if ($code -ne 0) { throw "exit=" + $code }
    Assert-Arg $installFixed "arg1" $plainArg
    $log = if (Test-Path $logFixed) { Get-Content -Raw $logFixed } else { "" }
    if ($log -notmatch '\[loader\] archive from command line') { throw "override not logged" }
}

$results | ForEach-Object { $_ }
"---"
"failed: " + @($results | Where-Object { $_ -like 'FAIL*' }).Count
if (@($results | Where-Object { $_ -like 'FAIL*' }).Count -ne 0) { exit 1 }
