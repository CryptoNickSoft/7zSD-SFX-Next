param(
    [Parameter(Mandatory = $true)][string]$Module,
    [Parameter(Mandatory = $true)][string]$Label,
    [bool]$ExpectBanner = $true,
    [string[]]$Cases = @('begin_yes', 'begin_no', 'begin_path', 'extract_path', 'progress', 'finish', 'help')
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\sfx-gui-lib.ps1"

$sevenZip = 'C:\Program Files\7-Zip\7z.exe'
$json = [IO.File]::ReadAllText("$PSScriptRoot\dlg-text.json", [Text.Encoding]::UTF8) | ConvertFrom-Json
$enc = New-Object System.Text.UTF8Encoding($false)
$work = Join-Path $env:TEMP 'sfxdlg'
$shots = Join-Path $PSScriptRoot 'shots'
New-Item -ItemType Directory $work -Force | Out-Null
New-Item -ItemType Directory $shots -Force | Out-Null

# ---------- payload / archives ----------
$src = Join-Path $work 'payload'
if (-not (Test-Path "$src\hello.txt")) {
    New-Item -ItemType Directory $src -Force | Out-Null
    Set-Content "$src\hello.txt" -Value 'Hello from 7zSFX dialogs build' -Encoding ASCII
    $bytes = New-Object byte[] (4MB)
    (New-Object Random 42).NextBytes($bytes)
    [IO.File]::WriteAllBytes("$src\data.bin", $bytes)
    Push-Location $src
    & $sevenZip a "$work\p.7z" hello.txt data.bin -m0=lzma -mx=1 | Out-Null
    Pop-Location
}
$big = Join-Path $work 'bigsrc'
if (-not (Test-Path "$work\p_big.7z")) {
    New-Item -ItemType Directory $big -Force | Out-Null
    Set-Content "$big\hello.txt" -Value 'Hello from 7zSFX dialogs build' -Encoding ASCII
    $bytes = New-Object byte[] (48MB)
    (New-Object Random 7).NextBytes($bytes)
    [IO.File]::WriteAllBytes("$big\data.bin", $bytes)
    Push-Location $big
    & $sevenZip a "$work\p_big.7z" hello.txt data.bin -m0=lzma -mx=1 | Out-Null
    Pop-Location
}

function Esc([string]$p) { return $p.Replace('\', '\\') }

function New-Sfx {
    param([string]$ConfigText, [string]$Archive, [string]$ExePath)
    $cfgPath = [IO.Path]::ChangeExtension($ExePath, '.txt')
    [IO.File]::WriteAllText($cfgPath, $ConfigText, $enc)
    cmd /c "copy /b `"$Module`" + `"$cfgPath`" + `"$Archive`" `"$ExePath`" >nul"
}

function Make-Config {
    param([string]$Title, [string[]]$Lines)
    return ";!@Install@!UTF-8!`r`nTitle=`"$Title`"`r`nGUIMode=`"0`"`r`nGUIFlags=`"0`"`r`n" + ($Lines -join "`r`n") + "`r`n;!@InstallEnd@!`r`n"
}

function Run-Case {
    param([string]$Name, [string]$Title, [string[]]$Lines, [string]$Archive, [string]$Dest,
          [int]$ClickId, [string]$SetEditTo, [string]$ExpectText, [bool]$ExpectFiles, [bool]$WaitSelf,
          [string]$ArgList = '')

    $r = [ordered]@{
        Case = $Name; Dialog = $false; Caption = ''; Text = ''; Banner = 'n/a'; Placeholders = 'n/a'
        Controls = 0; Clicked = $ClickId; Exit = $null; FilesOK = $false; Shot = ''; Note = ''
    }

    if (Test-Path $Dest) { Remove-Item $Dest -Recurse -Force }
    $exe = Join-Path $work ("$Label-$Name.exe")
    New-Sfx -ConfigText (Make-Config $Title $Lines) -Archive $Archive -ExePath $exe

    if ($ArgList) { $p = Start-Process -FilePath $exe -ArgumentList $ArgList -PassThru }
    else { $p = Start-Process -FilePath $exe -PassThru }
    if ($ExpectText) { $h = Wait-SfxDialogText -ProcessId $p.Id -Expect $ExpectText -TimeoutMs 30000 }
    else { $h = Wait-SfxDialog -ProcessId $p.Id -TimeoutMs 25000 }
    if ($h -eq [IntPtr]::Zero) {
        $r.Note = 'no dialog'
        if ($p.WaitForExit(20000)) { $r.Exit = $p.ExitCode } else { $p.Kill() }
        $r.FilesOK = (Test-Path "$Dest\hello.txt")
        return [pscustomobject]$r
    }

    Start-Sleep -Milliseconds 400
    $rep = Get-DialogReport -Hwnd $h
    $ban = Test-SfxBanner -Hwnd $h
    $r.Dialog = $true
    $r.Caption = $rep.Caption
    $r.Controls = $rep.Kids.Count
    $t = $rep.Kids | Where-Object { $_.Id -eq 1202 } | Select-Object -First 1
    if ($t) { $r.Text = $t.Text }
    $r.Banner = "$($ban.Present)/$($ban.Image)"
    $ph = @($rep.Kids | Where-Object { $_.Text -like '*%SfxString*' -or $_.Text -like '*%sfx_*' })
    $r.Placeholders = if ($ph.Count -eq 0) { 'none' } else { ($ph | ForEach-Object { $_.Text }) -join '|' }

    $shot = Join-Path $shots ("$Label-$Name.png")
    if ([SfxWin]::Shot($h, $shot)) { $r.Shot = $shot }

    if ($SetEditTo) {
        $edit = [SfxWin]::ById($h, 1206)
        if ($edit -ne [IntPtr]::Zero) { [SfxWin]::SetText($edit, $SetEditTo) } else { $r.Note += 'no edit;' }
    }
    if ($ClickId -gt 0) {
        $btn = [SfxWin]::ById($h, $ClickId)
        if ($btn -ne [IntPtr]::Zero) { [SfxWin]::Click($btn) } else { $r.Note += 'no button;' }
    }

    if ($p.WaitForExit(90000)) { $r.Exit = $p.ExitCode } else { $p.Kill(); $r.Note += 'timeout;' }
    Start-Sleep -Milliseconds 200
    $r.FilesOK = (Test-Path "$Dest\hello.txt") -and (Test-Path "$Dest\data.bin")

    if ($ExpectText) {
        if ($r.Text -notlike "*$ExpectText*") { $r.Note += 'text mismatch;' }
    }
    return [pscustomobject]$r
}

$results = @()
$base = Join-Path $work "out_$Label"

foreach ($c in $Cases) {
    switch ($c) {
        'begin_yes' {
            $d = "$base\begin_yes"
            $lines = @("BeginPrompt=`"$($json.begin)`"", "InstallPath=`"$(Esc $d)`"", 'RunProgram="cmd.exe /c copy /y hello.txt copied.txt"')
            $results += Run-Case 'begin_yes' "DLG begin_yes" $lines "$work\p.7z" $d -ClickId 1203 -ExpectText $json.begin -ExpectFiles $true
        }
        'begin_no' {
            $d = "$base\begin_no"
            $lines = @("BeginPrompt=`"$($json.begin)`"", "InstallPath=`"$(Esc $d)`"")
            $results += Run-Case 'begin_no' "DLG begin_no" $lines "$work\p.7z" $d -ClickId 1204 -ExpectText $json.begin -ExpectFiles $false
        }
        'begin_path' {
            $d = "$base\begin_path"
            $lines = @("BeginPrompt=`"$($json.beginPath)`"", "ExtractPathText=`"$($json.pathText)`"", 'GUIFlags="64"')
            $results += Run-Case 'begin_path' "DLG begin_path" $lines "$work\p.7z" $d -ClickId 1203 -SetEditTo $d -ExpectText $json.beginPath -ExpectFiles $true
        }
        'extract_path' {
            $d = "$base\extract_path"
            $lines = @("ExtractPathText=`"$($json.pathText)`"", "ExtractPathTitle=`"$($json.pathTitle)`"", 'GUIFlags="128"')
            $results += Run-Case 'extract_path' "DLG extract_path" $lines "$work\p.7z" $d -ClickId 1203 -SetEditTo $d -ExpectText $json.pathText -ExpectFiles $true
        }
        'progress' {
            $d = "$base\progress"
            $lines = @("ExtractDialogText=`"$($json.progressText)`"", "InstallPath=`"$(Esc $d)`"")
            $results += Run-Case 'progress' "DLG progress" $lines "$work\p_big.7z" $d -ClickId 0 -WaitSelf $true -ExpectText $json.progressText -ExpectFiles $true
        }
        'finish' {
            $d = "$base\finish"
            $lines = @("InstallPath=`"$(Esc $d)`"", "FinishMessage=`"$($json.finish)`"")
            $results += Run-Case 'finish' "DLG finish" $lines "$work\p.7z" $d -ClickId 1203 -ExpectText $json.finish -ExpectFiles $true
        }
        'help' {
            $d = "$base\help"
            $lines = @("HelpText=`"$($json.help)`"", "InstallPath=`"$(Esc $d)`"")
            $results += Run-Case 'help' "DLG help" $lines "$work\p.7z" $d -ClickId 1204 -ArgList '-h' -ExpectFiles $false
        }
        default { Write-Warning "unknown case $c" }
    }
}

$outJson = Join-Path $PSScriptRoot ("results-$Label.json")
$results | ConvertTo-Json -Depth 4 | Set-Content $outJson -Encoding UTF8

$results | Select-Object Case, Dialog, Caption, Banner, Placeholders, Clicked, Exit, FilesOK, Note |
    Format-Table -AutoSize | Out-String -Width 220
