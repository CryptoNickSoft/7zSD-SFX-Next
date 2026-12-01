param(
    [string]$Password = 'demo12345',
    [switch]$x64
)

$ErrorActionPreference = 'Stop'

$here = $PSScriptRoot
$examples = Split-Path $here -Parent
$proj = Split-Path $examples -Parent

$suffix = if ($x64) { '_x64' } else { '' }
$module = Join-Path $proj ("port_2606\output\7zsd_LZMA_Dialogs" + $suffix + ".sfx")
if (-not (Test-Path $module)) { throw "Не найден модуль: $module" }

$seven = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
if (-not (Test-Path $seven)) { $seven = Join-Path ${env:ProgramFiles(x86)} '7-Zip\7z.exe' }
if (-not (Test-Path $seven)) { throw 'Не найден 7-Zip (7z.exe).' }

$payload = Join-Path $here 'payload'
$work = Join-Path $env:TEMP 'password-demo-test'
Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $work -Force | Out-Null

$archive = Join-Path $work 'payload.7z'
Push-Location $payload
try { & $seven a -t7z -m0=lzma -md=12 -mx=5 -mhe=on -p"$Password" -y $archive '*' | Out-Null }
finally { Pop-Location }

$fail = 0
function Check([string]$name, [bool]$ok) {
    if ($ok) { "  OK   $name" }
    else { "  FAIL $name"; $script:fail++ }
}

function Build-Package([string]$iniPath, [string]$exePath, [string]$installDir, [string]$pwd) {
    $log = Join-Path $work ("log-" + [IO.Path]::GetFileNameWithoutExtension($exePath) + ".txt")
    $ini = @(
        ';!@Install@!UTF-8!'
        'Title="Password demo test"'
        'GUIMode="2"'
        ('InstallPath="' + $installDir.Replace('\', '\\') + '"')
        ('LogFile="' + $log.Replace('\', '\\') + '"')
        ('Password="' + $pwd + '"')
        'RunProgram="app.cmd"'
        ';!@InstallEnd@!'
        ''
    ) -join "`r`n"
    [IO.File]::WriteAllText($iniPath, $ini, (New-Object Text.UTF8Encoding($true)))
    cmd /c "copy /b `"$module`" + `"$iniPath`" + `"$archive`" `"$exePath`"" | Out-Null
    return $log
}

"1. Верный пароль в Password= (тихий режим)"
$instOk = Join-Path $work 'ok'
$exeOk = Join-Path $work 'ok.exe'
$logOk = Build-Package (Join-Path $work 'ok.ini') $exeOk $instOk $Password
$p1 = Start-Process $exeOk -PassThru -WindowStyle Hidden
$null = $p1.WaitForExit(120000)
Start-Sleep -Seconds 2
Check 'secret.txt распакован' (Test-Path (Join-Path $instOk 'secret.txt'))
Check 'app.cmd распакован'    (Test-Path (Join-Path $instOk 'app.cmd'))
Check 'программа запускалась' (Test-Path (Join-Path $instOk 'last-run.txt'))

"2. Неверный пароль в Password= (должно не распаковаться)"
$instBad = Join-Path $work 'bad'
$exeBad = Join-Path $work 'bad.exe'
$null = Build-Package (Join-Path $work 'bad.ini') $exeBad $instBad 'wrong-password'
$p2 = Start-Process $exeBad -PassThru -WindowStyle Hidden
$done = $p2.WaitForExit(20000)
if (-not $done) { $p2 | Stop-Process -Force }
Start-Sleep -Seconds 2
Check 'секрет не распакован' (-not (Test-Path (Join-Path $instBad 'secret.txt')))

if ($fail -eq 0) { "`nИТОГ: PASS"; exit 0 }
"`nИТОГ: FAIL ($fail)"; exit 1