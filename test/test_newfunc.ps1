$ErrorActionPreference = "Stop"

. (Join-Path $PSScriptRoot "..\..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$seven = Get-Sfx7zPath
$modDir = Join-Path $projRoot "output"
$work = New-SfxWorkDir "newfunc"

$mod = Join-Path $modDir "7zsd_LZMA.sfx"
if (-not (Test-Path $mod)) { throw "module not found: $mod" }

$src = Join-Path $work "src"
New-Item -ItemType Directory $src -Force | Out-Null
Set-Content (Join-Path $src "a.txt") "payload" -Encoding ASCII
Push-Location $src
& $seven a -t7z -m0=lzma (Join-Path $work "p.7z") "a.txt" | Out-Null
Pop-Location
$sha = (Get-FileHash (Join-Path $work "p.7z") -Algorithm SHA256).Hash

function New-Case([string]$tag, [string[]]$lines)
{
    $cfg = Join-Path $work ("c_" + $tag + ".txt")
    $text = ";!@Install@!UTF-8!`r`nTitle=`"T`"`r`nGUIMode=`"2`"`r`n" + ($lines -join "`r`n") + "`r`n;!@InstallEnd@!`r`n"
    [IO.File]::WriteAllText($cfg, $text, [Text.Encoding]::ASCII)
    $exe = Join-Path $work ($tag + ".exe")
    cmd /c ('copy /b "' + $mod + '" + "' + $cfg + '" + "' + (Join-Path $work "p.7z") + '" "' + $exe + '" >nul') | Out-Null
    return $exe
}

function Invoke-Sfx([string]$exe, [int]$waitMs = 20000)
{
    $p = Start-Process -FilePath $exe -PassThru
    if (-not $p.WaitForExit($waitMs)) { $p.Kill(); return "TIMEOUT" }
    return $p.ExitCode
}

$rows = New-Object System.Collections.Generic.List[object]
function Add-Result([string]$name, $actual, $expected)
{
    $ok = ($actual -eq $expected)
    $rows.Add([pscustomobject]@{ Check = $name; Expected = $expected; Actual = $actual; OK = $ok })
}

$out = Join-Path $work "out"

# 1. TempPrefix: the extract folder name must start with the prefix
$cwdFile = Join-Path $work "cwd.txt"
Remove-Item $cwdFile -Force -ErrorAction SilentlyContinue
$exe = New-Case "prefix" @('TempPrefix="MyApp_"', ('RunProgram="cmd.exe /c cd>' + $cwdFile.Replace('\','\\') + '"'))
$code = Invoke-Sfx $exe
$cwd = if (Test-Path $cwdFile) { (Get-Content $cwdFile -Raw).Trim() } else { "" }
$name = if ($cwd) { Split-Path $cwd -Leaf } else { "" }
Add-Result "TempPrefix name" ($code -eq 0 -and $name -like "MyApp_*") $true

# 2. CheckExitCode: off keeps 0, on returns 9 without a dialog
$exe = New-Case "exit_off" @(('InstallPath="' + $out.Replace('\','\\') + '_1"'), 'RunProgram="cmd.exe /c exit 7"')
Add-Result "CheckExitCode off" (Invoke-Sfx $exe) 0
$exe = New-Case "exit_on" @(('InstallPath="' + $out.Replace('\','\\') + '_2"'), 'CheckExitCode="1"', 'MiscFlags="256"', 'RunProgram="cmd.exe /c exit 7"')
Add-Result "CheckExitCode on" (Invoke-Sfx $exe) 9

# 3. RunAfter runs after RunProgram
$seq = Join-Path $work "seq.txt"
Remove-Item $seq -Force -ErrorAction SilentlyContinue
$exe = New-Case "after" @(('InstallPath="' + $out.Replace('\','\\') + '_3"'),
    ('RunProgram="cmd.exe /c echo first>' + $seq.Replace('\','\\') + '"'), ('RunAfter="cmd.exe /c echo second>>' + $seq.Replace('\','\\') + '"'))
$code = Invoke-Sfx $exe
$order = if (Test-Path $seq) { ((Get-Content $seq) -join ",") } else { "" }
Add-Result "RunAfter order" ($code -eq 0 -and $order -eq "first,second") $true

# 4. PayloadSHA256: correct digest passes, wrong one aborts with 8
$exe = New-Case "sha_ok" @(('InstallPath="' + $out.Replace('\','\\') + '_4"'), ('PayloadSHA256="' + $sha + '"'), 'RunProgram="cmd.exe /c exit 0"')
Add-Result "PayloadSHA256 ok" (Invoke-Sfx $exe) 0
$exe = New-Case "sha_bad" @(('InstallPath="' + $out.Replace('\','\\') + '_5"'), ('PayloadSHA256="' + ('0' * 64) + '"'), 'RunProgram="cmd.exe /c exit 0"')
Add-Result "PayloadSHA256 bad" (Invoke-Sfx $exe) 8

# 5. Directory="" must not hang and must not corrupt the run prefix
$exe = New-Case "dir_empty" @(('InstallPath="' + $out.Replace('\','\\') + '_6"'), 'Directory=""', 'RunProgram="cmd.exe /c exit 0"')
$code = Invoke-Sfx $exe
Add-Result "Directory empty" ($code -eq 0 -and (Test-Path (Join-Path ($out + '_6') "a.txt"))) $true

# 6. WaitWindow is visible while the program runs
$exe = New-Case "wait" @(('InstallPath="' + $out.Replace('\','\\') + '_7"'), 'WaitWindow="Installing, please wait"', 'RunProgram="cmd.exe /c ping -n 6 127.0.0.1"')
$p = Start-Process -FilePath $exe -PassThru
Start-Sleep -Seconds 3
$visible = (-not $p.HasExited) -and ($p.MainWindowTitle -ne "")
Add-Result "WaitWindow visible" $visible $true
if (-not $p.HasExited) { $p.WaitForExit(30000) | Out-Null }
if (-not $p.HasExited) { $p.Kill() }

$rows | Format-Table -AutoSize
if ($rows | Where-Object { $_.OK -ne $true }) { "NEW FUNCTIONS: FAILURES PRESENT" } else { "NEW FUNCTIONS: ALL PASSED" }
