$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\sfx-gui-lib.ps1"

. (Join-Path $PSScriptRoot "..\..\tools\sfx-common.ps1")
if (-not $Module) { $Module = Join-Path (Get-SfxProjectRoot -StartPath $PSScriptRoot) 'output\7zsd_LZMA_Dialogs.sfx' }
$sevenZip = Get-Sfx7zPath
$json = [IO.File]::ReadAllText("$PSScriptRoot\dlg-text.json", [Text.Encoding]::UTF8) | ConvertFrom-Json
$enc = New-Object System.Text.UTF8Encoding($false)
$work = Join-Path $env:TEMP 'sfxdlg'
$shots = Join-Path $PSScriptRoot 'shots'
New-Item -ItemType Directory $shots -Force | Out-Null

function Esc([string]$p) { return $p.Replace('\', '\\') }

function Make-Sfx {
    param([string]$Title, [string[]]$Lines, [string]$Archive, [string]$ExePath, [string]$ArgList = '')
    $cfg = ";!@Install@!UTF-8!`r`nTitle=`"$Title`"`r`nGUIMode=`"0`"`r`nGUIFlags=`"0`"`r`n" + ($Lines -join "`r`n") + "`r`n;!@InstallEnd@!`r`n"
    $cfgPath = [IO.Path]::ChangeExtension($ExePath, '.txt')
    [IO.File]::WriteAllText($cfgPath, $cfg, $enc)
    cmd /c "copy /b `"$Module`" + `"$cfgPath`" + `"$Archive`" `"$ExePath`" >nul"
    if ($ArgList) { return Start-Process -FilePath $ExePath -ArgumentList $ArgList -PassThru }
    return Start-Process -FilePath $ExePath -PassThru
}

# ---------- A: English UI + English banner ----------
$d = "$work\extra\en"
$lines = @("BeginPrompt=`"$($json.begin)`"", "InstallPath=`"$(Esc $d)`"")
$exe = "$work\extra-en.exe"
$p = Make-Sfx 'DLG en' $lines "$work\p.7z" $exe '-sfxlang:1033'
$h = Wait-SfxDialog -ProcessId $p.Id -TimeoutMs 20000
Start-Sleep -Milliseconds 400
$rep = Get-DialogReport -Hwnd $h
$btn1 = ($rep.Kids | Where-Object { $_.Id -eq 1203 }).Text
$btn2 = ($rep.Kids | Where-Object { $_.Id -eq 1204 }).Text
$btn0 = ($rep.Kids | Where-Object { $_.Id -eq 1209 }).Text
[SfxWin]::Shot($h, "$shots\extra-en.png") | Out-Null
Write-Output ("EN: caption='{0}' buttons='{1}/{2}/{3}' banner={4}" -f $rep.Caption, $btn0, $btn1, $btn2, (Test-SfxBanner -Hwnd $h).Image)
[SfxWin]::Click([SfxWin]::ById($h, 1204))
$p.WaitForExit(30000) | Out-Null

# ---------- B: RTF text in BeginPrompt ----------
$rtf = '{\rtf1\ansi\deff0{\fonttbl{\f0 Tahoma;}}\f0\fs20\b Bold RTF line\b0  and plain text\par Second RTF line}'
$rtfEscaped = Esc $rtf
$d = "$work\extra\rtf"
$lines = @("BeginPrompt=`"$rtfEscaped`"", "InstallPath=`"$(Esc $d)`"")
$exe = "$work\extra-rtf.exe"
$p = Make-Sfx 'DLG rtf' $lines "$work\p.7z" $exe
$h = Wait-SfxDialog -ProcessId $p.Id -TimeoutMs 20000
Start-Sleep -Milliseconds 500
$rep = Get-DialogReport -Hwnd $h
$textCtrl = [SfxWin]::ById($h, 1202)
$cls = [SfxWin]::Cls($textCtrl)
[SfxWin]::Shot($h, "$shots\extra-rtf.png") | Out-Null
Write-Output ("RTF: control class='{0}' caption='{1}'" -f $cls, $rep.Caption)
[SfxWin]::Click([SfxWin]::ById($h, 1204))
$p.WaitForExit(30000) | Out-Null

# ---------- C: -sfxversion ----------
$d = "$work\extra\ver"
$lines = @("InstallPath=`"$(Esc $d)`"")
$exe = "$work\extra-ver.exe"
$p = Make-Sfx 'DLG ver' $lines "$work\p.7z" $exe '-sfxversion'
$h = Wait-SfxDialog -ProcessId $p.Id -TimeoutMs 20000
Start-Sleep -Milliseconds 400
$rep = Get-DialogReport -Hwnd $h
$txt = ($rep.Kids | Where-Object { $_.Text -match '1\.9\.0' } | Select-Object -First 1).Text
[SfxWin]::Shot($h, "$shots\extra-version.png") | Out-Null
Write-Output ("VER: caption='{0}' versionLine='{1}'" -f $rep.Caption, $txt)
[SfxWin]::Click([SfxWin]::ById($h, 1203))
if (-not $p.WaitForExit(15000)) { $p.Kill() }

# ---------- D: sfx_homepage via SetEnvironment ----------
$d = "$work\extra\home"
$lines = @(
    'SetEnvironment="sfx_homepage=http://7zsfx.info"',
    "BeginPrompt=`"$($json.begin)`"",
    "InstallPath=`"$(Esc $d)`""
)
$exe = "$work\extra-home.exe"
$p = Make-Sfx 'DLG home' $lines "$work\p.7z" $exe
$h = Wait-SfxDialog -ProcessId $p.Id -TimeoutMs 20000
Start-Sleep -Milliseconds 400
$rep = Get-DialogReport -Hwnd $h
$lbl = ($rep.Kids | Where-Object { $_.Id -eq -1 -and $_.Text -like '*7zsfx*' } | Select-Object -First 1).Text
$still = @($rep.Kids | Where-Object { $_.Text -like '*%sfx_homepage%*' }).Count
[SfxWin]::Shot($h, "$shots\extra-home.png") | Out-Null
Write-Output ("HOME: label='{0}' literalPlaceholderCount={1}" -f $lbl, $still)
[SfxWin]::Click([SfxWin]::ById($h, 1204))
$p.WaitForExit(30000) | Out-Null
