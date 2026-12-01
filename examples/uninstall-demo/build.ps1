param(
    [switch]$x64
)

$ErrorActionPreference = 'Stop'

$here = $PSScriptRoot
$examples = Split-Path $here -Parent
$proj = Split-Path $examples -Parent

$suffix = if ($x64) { '_x64' } else { '' }
$module = Join-Path $proj ("port_2606\output\7zsd_LZMA_Dialogs" + $suffix + ".sfx")
if (-not (Test-Path $module)) {
    throw "Не найден модуль: $module`nСоберите его: build_port.cmd x86 Dialogs (или x64 Dialogs)."
}

$seven = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
if (-not (Test-Path $seven)) {
    $seven = Join-Path ${env:ProgramFiles(x86)} '7-Zip\7z.exe'
}
if (-not (Test-Path $seven)) { throw 'Не найден 7-Zip (7z.exe).' }

$payload = Join-Path $here 'payload'
$archive = Join-Path $here 'payload.7z'
$config = Join-Path $here 'demo.ini'
$exe = Join-Path $here 'demo.exe'

if (-not (Test-Path $payload)) { throw "Нет папки payload: $payload" }

Remove-Item $archive -Force -ErrorAction SilentlyContinue
Push-Location $payload
try {
    & $seven a -t7z -m0=lzma -md=12 -mx=5 -y $archive '*' | Out-Null
}
finally {
    Pop-Location
}
if (-not (Test-Path $archive)) { throw 'Не удалось упаковать payload.' }

cmd /c "copy /b `"$module`" + `"$config`" + `"$archive`" `"$exe`"" | Out-Null
if (-not (Test-Path $exe)) { throw 'Не удалось собрать demo.exe.' }

"Готово: $exe"
"  модуль : $module"
"  размер : $([math]::Round((Get-Item $exe).Length / 1kb, 1)) KB"
"Запустите demo.exe - появятся диалоги установки."
