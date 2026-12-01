aram(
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
if (-not (Test-Path $seven)) {
    $seven = Join-Path ${env:ProgramFiles(x86)} '7-Zip\7z.exe'
}
if (-not (Test-Path $seven)) { throw 'Не найден 7-Zip (7z.exe).' }

$payload = Join-Path $here 'payload'
$work = Join-Path $env:TEMP 'uninstall-demo-test'
$inst = Join-Path $work 'inst'
$log = Join-Path $work 'install.log'

Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $work -Force | Out-Null

$archive = Join-Path $work 'payload.7z'
Push-Location $payload
try { & $seven a -t7z -m0=lzma -md=12 -mx=5 -y $archive '*' | Out-Null }
finally { Pop-Location }

$logEsc = $log.Replace('\', '\\')
$instEsc = $inst.Replace('\', '\\')
$ini = @(
    ';!@Install@!UTF-8!',
    'Title="Uninstall Demo (test)"',
    'GUIMode="2"',
    "LogFile=`"$logEsc`"",
    "InstallPath=`"$instEsc`"",
    'Uninstall="1"',
    'UninstallKeepData="0"',
    'Registry="HKCU\Software\UninstallDemoTest,Installed,REG_SZ,1,create"',
    'RunProgram="app.cmd"',
    ';!@InstallEnd@!',
    ''
) -join "`r`n"

$iniPath = Join-Path $work 'test.ini'
[IO.File]::WriteAllText($iniPath, $ini, (New-Object Text.UTF8Encoding($true)))

$exe = Join-Path $work 'demo-test.exe'
cmd /c "copy /b `"$module`" + `"$iniPath`" + `"$archive`" `"$exe`"" | Out-Null

Remove-Item 'HKCU:\Software\UninstallDemoTest' -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item 'HKCU:\Software\UninstallDemo' -Recurse -Force -ErrorAction SilentlyContinue

$fail = 0
function Check([string]$name, [bool]$ok) {
    if ($ok) { "  OK   $name" }
    else { "  FAIL $name"; $script:fail++ }
}

"Установка..."
$p = Start-Process $exe -WorkingDirectory $work -PassThru -WindowStyle Hidden
$null = $p.WaitForExit(120000)

Check 'каталог установки создан' (Test-Path $inst)
Check 'uninst.exe извлечён' (Test-Path (Join-Path $inst 'uninst.exe'))
Check 'uninstall.ini записан' (Test-Path (Join-Path $inst 'uninstall.ini'))
Check 'ключ реестра создан' (Test-Path 'HKCU:\Software\UninstallDemoTest')
Check 'программа запускалась' (Test-Path (Join-Path $inst 'last-run.txt'))

$manifest = Join-Path $inst 'uninstall.ini'
if (Test-Path $manifest) {
    $text = Get-Content $manifest -Raw
    Check 'манифест содержит Registry1' ($text -match 'Registry1=HKCU\\Software\\UninstallDemoTest')
    Check 'манифест содержит InstallDir' ($text -match 'InstallDir=')
    "--- uninstall.ini ---"
    Get-Content $manifest | ForEach-Object { "  $_" }
}

"Удаление..."
$uninst = Join-Path $inst 'uninst.exe'
if (Test-Path $uninst) {
    $u = Start-Process $uninst -ArgumentList '/silent' -WorkingDirectory $inst -PassThru -WindowStyle Hidden
    $null = $u.WaitForExit(60000)
    Start-Sleep -Seconds 3
}

Check 'каталог установки удалён' (-not (Test-Path $inst))
Check 'ключ реестра удалён' (-not (Test-Path 'HKCU:\Software\UninstallDemoTest'))
Check 'следы программы в профиле не тронуты' (Test-Path "$env:APPDATA\UninstallDemo\settings.ini")

if ($fail -eq 0) { "`nИТОГ: PASS"; exit 0 }
"`nИТОГ: FAIL ($fail)"; exit 1
