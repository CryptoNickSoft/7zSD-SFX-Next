param(
    [Parameter(Mandatory = $true)][string]$Module,
    [Parameter(Mandatory = $true)][string]$Label
)

$ErrorActionPreference = 'Stop'
$sevenZip = 'C:\Program Files\7-Zip\7z.exe'
$work = Join-Path $env:TEMP 'sfxdlg'
$enc = New-Object System.Text.UTF8Encoding($false)

if (-not (Test-Path "$work\p.7z")) { throw 'payload missing' }
if (-not (Test-Path "$work\p_enc.7z")) {
    Push-Location "$work\payload"
    & $sevenZip a "$work\p_enc.7z" hello.txt data.bin -m0=lzma -mx=1 -pSecret123 | Out-Null
    Pop-Location
}

function Esc([string]$p) { return $p.Replace('\', '\\') }

function Invoke-Silent {
    param([string]$Name, [string]$Archive, [string[]]$Switches, [bool]$ExpectFiles)

    $dest = "$work\silent\$Label-$Name"
    if (Test-Path $dest) { Remove-Item $dest -Recurse -Force }
    $cfg = ";!@Install@!UTF-8!`r`nTitle=`"silent $Name`"`r`nGUIMode=`"0`"`r`nInstallPath=`"$(Esc $dest)`"`r`nRunProgram=`"cmd.exe /c copy /y hello.txt copied.txt`"`r`n;!@InstallEnd@!`r`n"
    $cfgPath = "$work\silent-$Label-$Name.txt"
    [IO.File]::WriteAllText($cfgPath, $cfg, $enc)
    $exe = "$work\silent-$Label-$Name.exe"
    cmd /c "copy /b `"$Module`" + `"$cfgPath`" + `"$Archive`" `"$exe`" >nul"

    $p = Start-Process -FilePath $exe -ArgumentList $Switches -PassThru
    if (-not $p.WaitForExit(120000)) { $p.Kill(); return [pscustomobject]@{ Case = $Name; Exit = 'TIMEOUT'; Files = $false } }
    $ok = (Test-Path "$dest\hello.txt") -and (Test-Path "$dest\data.bin")
    if ($ExpectFiles) { $ok = $ok -and (Test-Path "$dest\copied.txt") }
    return [pscustomobject]@{ Case = $Name; Exit = $p.ExitCode; Files = $ok }
}

$rows = @()
$rows += Invoke-Silent 'plain' "$work\p.7z" @('-y') $true
$rows += Invoke-Silent 'crypt' "$work\p_enc.7z" @('-y', '-pSecret123') $true
$rows | Format-Table -AutoSize | Out-String -Width 120
