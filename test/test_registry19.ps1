$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot "..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$root = Join-Path $env:TEMP 'gigatool\regress19'
Remove-Item $root -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$root\payload" -Force | Out-Null
Set-Content "$root\payload\hello.txt" 'hello' -Encoding ASCII
$seven = Get-Sfx7zPath
$mods  = Join-Path $projRoot 'output'
Push-Location "$root\payload"; & $seven a -t7z -m0=lzma -md=12 -mx=1 -y "$root\p.7z" 'hello.txt' | Out-Null; Pop-Location

function Build($module, $cfgPath, $outName) {
    $exe = Join-Path $root $outName
    Remove-Item $exe -Force -ErrorAction SilentlyContinue
    cmd /c "copy /b `"$module`" + `"$cfgPath`" + `"$root\p.7z`" `"$exe`" >nul"
    return $exe
}
function Cfg($name, $lines) {
    $p = Join-Path $root $name
    $all = @(';!@Install@!UTF-8!','GUIMode="2"','Title="t"') + $lines + @(';!@InstallEnd@!')
    [IO.File]::WriteAllText($p, (($all -join "`r`n") + "`r`n"), (New-Object Text.UTF8Encoding($false)))
    return $p
}
function RunExe($exe, [string[]]$extra) {
    if ($extra) { $p = Start-Process $exe -ArgumentList $extra -PassThru -WindowStyle Hidden }
    else { $p = Start-Process $exe -PassThru -WindowStyle Hidden }
    if (-not $p.WaitForExit(60000)) { Stop-Process -Id $p.Id -Force; return 'TIMEOUT' }
    return $p.ExitCode
}
function RegGet($path, $name) { try { (Get-ItemProperty $path -Name $name -ErrorAction Stop).$name } catch { $null } }
function CleanReg { foreach ($k in @('HKCU:\Software\SfxT9','HKCU:\Software\SfxT9rm','HKCU:\Software\SfxP9')) { Remove-Item $k -Recurse -Force -ErrorAction SilentlyContinue } }

$results = @()
foreach ($m in @('7zsd_LZMA.sfx','7zsd_LZMA_x64.sfx','7zsd_All.sfx','7zsd_All_x64.sfx')) {
    $mod = Join-Path $mods $m
    $row = [ordered]@{ Module = $m }

    # --- A: write all types, delete missing, deletekey, create
    CleanReg
    $cfg = Cfg 'cfgA.txt' @(
        'Registry="HKCU\\Software\\SfxT9,Sz,REG_SZ,hello"',
        'Registry="HKCU\\Software\\SfxT9,Exp,REG_EXPAND_SZ,%TEMP%"',
        'Registry="HKCU\\Software\\SfxT9,Dw,REG_DWORD,4100"',
        'Registry="HKCU\\Software\\SfxT9,Qw,REG_QWORD,1099511627776"',
        'Registry="HKCU\\Software\\SfxT9,Msz,REG_MULTI_SZ,a|b|c"',
        'Registry="HKCU\\Software\\SfxT9,Bin,REG_BINARY,DE AD BE EF"',
        'Registry="HKCU\\Software\\SfxT9,Missing,,,delete"',
        'Registry="HKCU\\Software\\SfxT9\\Sub,,,create"',
        'Registry="HKCU\\Software\\SfxT9\\Dead,,,deletekey"',
        'RunProgram="hidcon:waitall:cmd /c exit"'
    )
    $exe = Build $mod $cfg 'a.exe'
    $rc = RunExe $exe $null
    $okA = ((RegGet 'HKCU:\Software\SfxT9' 'Sz') -eq 'hello') -and
           ((RegGet 'HKCU:\Software\SfxT9' 'Dw') -eq 4100) -and
           ((RegGet 'HKCU:\Software\SfxT9' 'Qw') -eq 1099511627776) -and
           ((RegGet 'HKCU:\Software\SfxT9' 'Msz').Count -eq 3) -and
           (Test-Path 'HKCU:\Software\SfxT9\Sub') -and
           ($rc -eq 0)
    $row['A_registry'] = if ($okA) { 'PASS' } else { "FAIL rc=$rc" }

    # --- B: cleanup removes the key after exit
    CleanReg
    $cfg = Cfg 'cfgB.txt' @(
        'Registry="HKCU\\Software\\SfxT9\\Cache,Injected,REG_SZ,1"',
        'RegistryCleanup="HKCU\\Software\\SfxT9\\Cache"',
        'RunProgram="hidcon:waitall:cmd /c exit"'
    )
    $exe = Build $mod $cfg 'b.exe'
    $rc = RunExe $exe $null
    $row['B_cleanup'] = if ((-not (Test-Path 'HKCU:\Software\SfxT9\Cache')) -and $rc -eq 0) { 'PASS' } else { "FAIL rc=$rc" }

    # --- C: restore rolls the key back
    CleanReg
    New-Item 'HKCU:\Software\SfxT9\Restore' -Force | Out-Null
    Set-ItemProperty 'HKCU:\Software\SfxT9\Restore' -Name Keep -Value 'before'
    $cfg = Cfg 'cfgC.txt' @(
        'RegistryRestore="HKCU\\Software\\SfxT9\\Restore"',
        'Registry="HKCU\\Software\\SfxT9\\Restore,Keep,REG_SZ,during"',
        'Registry="HKCU\\Software\\SfxT9\\Restore,Extra,REG_SZ,1"',
        'RunProgram="hidcon:waitall:cmd /c exit"'
    )
    $exe = Build $mod $cfg 'c.exe'
    $rc = RunExe $exe $null
    $keep = RegGet 'HKCU:\Software\SfxT9\Restore' 'Keep'
    $extra = RegGet 'HKCU:\Software\SfxT9\Restore' 'Extra'
    $row['C_restore'] = if ($keep -eq 'before' -and $null -eq $extra -and $rc -eq 0) { 'PASS' } else { "FAIL keep=$keep extra=$extra rc=$rc" }

    # --- D: -RegistryRemove deletes the key, keeps the neighbour
    CleanReg
    New-Item 'HKCU:\Software\SfxT9rm' -Force | Out-Null
    New-Item 'HKCU:\Software\SfxT9\KeepMe' -Force | Out-Null
    $cfg = Cfg 'cfgD.txt' @('RegistryCleanup="HKCU\\Software\\SfxT9rm"')
    $exe = Build $mod $cfg 'd.exe'
    $rc = RunExe $exe @('-RegistryRemove','-y')
    $row['D_remove'] = if ((-not (Test-Path 'HKCU:\Software\SfxT9rm')) -and (Test-Path 'HKCU:\Software\SfxT9\KeepMe') -and $rc -eq 0) { 'PASS' } else { "FAIL rc=$rc" }

    # --- E: portable waits, drops temp and registry, keeps the SFX on disk
    CleanReg
    $cfg = Cfg 'cfgE.txt' @(
        'Portable="1"',
        'Registry="HKCU\\Software\\SfxP9,Seen,REG_SZ,yes"',
        'RegistryCleanup="HKCU\\Software\\SfxP9"',
        'RunProgram="hidcon:waitall:cmd /c exit"'
    )
    $exe = Build $mod $cfg 'e.exe'
    $before = @(Get-ChildItem $env:TEMP -Directory | ForEach-Object Name)
    $rc = RunExe $exe $null
    $after = @(Get-ChildItem $env:TEMP -Directory | ForEach-Object Name)
    $leaked = @($after | Where-Object { $before -notcontains $_ })
    Start-Sleep -Seconds 2
    $row['E_portable'] = if ((Test-Path $exe) -and ($leaked.Count -eq 0) -and (-not (Test-Path 'HKCU:\Software\SfxP9')) -and $rc -eq 0) { 'PASS' }
                        else { "FAIL rc=$rc exists=$(Test-Path $exe) leaked=$($leaked -join ',')" }

    # --- F: portable with explicit SelfDelete=1 deletes the SFX
    CleanReg
    $cfg = Cfg 'cfgF.txt' @(
        'Portable="1"',
        'SelfDelete="1"',
        'Registry="HKCU\\Software\\SfxP9,Seen,REG_SZ,yes"',
        'RegistryCleanup="HKCU\\Software\\SfxP9"',
        'RunProgram="hidcon:waitall:cmd /c exit"'
    )
    $exe = Build $mod $cfg 'f.exe'
    $before = @(Get-ChildItem $env:TEMP -Directory | ForEach-Object Name)
    $rc = RunExe $exe $null
    $gone = $false
    for ($k = 0; $k -lt 24; $k++) {
        if (-not (Test-Path $exe)) { $gone = $true; break }
        Start-Sleep -Milliseconds 250
    }
    $after = @(Get-ChildItem $env:TEMP -Directory | ForEach-Object Name)
    $leaked = @($after | Where-Object { $before -notcontains $_ })
    $row['F_portable_selfdelete'] = if ($gone -and ($leaked.Count -eq 0) -and (-not (Test-Path 'HKCU:\Software\SfxP9')) -and $rc -eq 0) { 'PASS' }
                                   else { "FAIL rc=$rc exists=$(Test-Path $exe) leaked=$($leaked -join ',')" }

    $results += [pscustomobject]$row
    CleanReg
}
$results | Format-Table -AutoSize
$fail = ($results | ForEach-Object { $_.PSObject.Properties | Where-Object { $_.Name -ne 'Module' -and $_.Value -ne 'PASS' } } | Measure-Object).Count
"modules: $($results.Count), failed checks: $fail"
