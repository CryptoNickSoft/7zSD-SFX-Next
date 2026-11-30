# Shared helpers for the 7zSFX build and test scripts.
#
# Nothing here depends on where the project lives: the root is discovered by
# walking up from the calling script, and the external tools are taken from the
# machine (PATH, Program Files, environment overrides). Moving or renaming the
# project folder therefore needs no edits.
#
# Note: ProgramFiles(x86) does not exist in every environment (and a missing
# variable must not break Join-Path), so every candidate list is built with
# explicit null checks.

function Get-SfxProjectRoot
{
    param( [string]$StartPath )

    if( [string]::IsNullOrEmpty( $StartPath ) )
    {
        $StartPath = $PSScriptRoot
    }

    $probe = $StartPath
    while( $probe )
    {
        if( Test-Path (Join-Path $probe '7zSfxMod\makefile') )
        {
            return $probe
        }

        $parent = Split-Path -Parent $probe
        if( [string]::IsNullOrEmpty( $parent ) -or $parent -eq $probe )
        {
            break
        }
        $probe = $parent
    }

    throw "7zSFX project root not found: no 7zSfxMod\makefile in '$StartPath' or any parent folder."
}

function Get-SfxProgramDirs
{
    $dirs = @()
    foreach( $dir in @($env:ProgramFiles, ${env:ProgramFiles(x86)}, $env:ProgramW6432) )
    {
        if( -not [string]::IsNullOrEmpty( $dir ) -and $dirs -notcontains $dir )
        {
            $dirs += $dir
        }
    }

    # ProgramFiles(x86) is not defined everywhere (32-bit hosts, stripped
    # environments), but the folder itself is normally there.
    if( $env:SystemDrive )
    {
        $pf86 = Join-Path $env:SystemDrive 'Program Files (x86)'
        if( (Test-Path $pf86) -and ($dirs -notcontains $pf86) )
        {
            $dirs += $pf86
        }
    }

    return $dirs
}

function Get-Sfx7zPath
{
    # Explicit override wins: SFX_7ZIP=C:\portable\7z.exe
    if( $env:SFX_7ZIP -and (Test-Path $env:SFX_7ZIP) )
    {
        return $env:SFX_7ZIP
    }

    $cmd = Get-Command '7z.exe' -ErrorAction SilentlyContinue
    if( $cmd )
    {
        return $cmd.Source
    }

    $bases = @(Get-SfxProgramDirs)
    if( $env:LOCALAPPDATA ) { $bases += $env:LOCALAPPDATA }
    foreach( $base in $bases )
    {
        foreach( $rel in @('7-Zip\7z.exe', 'Programs\7-Zip\7z.exe') )
        {
            $probe = Join-Path $base $rel
            if( Test-Path $probe )
            {
                return $probe
            }
        }
    }

    throw "7z.exe not found. Install 7-Zip, add it to PATH, or set SFX_7ZIP to its full path."
}

function Get-SfxHhcPath
{
    param( [string]$ProjectRoot )

    # Explicit override wins: HHC=C:\HTML Help Workshop\hhc.exe
    if( $env:HHC -and (Test-Path $env:HHC) )
    {
        return $env:HHC
    }

    $cmd = Get-Command 'hhc.exe' -ErrorAction SilentlyContinue
    if( $cmd )
    {
        return $cmd.Source
    }

    $candidates = @()
    if( $ProjectRoot )
    {
        $candidates += (Join-Path $ProjectRoot 'help\tools\hhc.exe')
    }
    foreach( $base in @(Get-SfxProgramDirs) )
    {
        $candidates += (Join-Path $base 'HTML Help Workshop\hhc.exe')
    }
    if( $env:TEMP )
    {
        $candidates += (Join-Path $env:TEMP 'gigatool\htmlhelp_extract\hhc.exe')
    }

    foreach( $candidate in $candidates )
    {
        if( Test-Path $candidate )
        {
            return $candidate
        }
    }

    throw "hhc.exe (HTML Help Workshop) not found. Install it, put it on PATH, copy it to help\tools\, or set HHC to its full path."
}

function New-SfxWorkDir
{
    param( [string]$Name )

    $dir = Join-Path $env:TEMP (Join-Path '7zsfx' $Name)
    Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory $dir -Force | Out-Null
    return $dir
}

function Get-SfxModuleArch
{
    param( [string]$Path )

    $bytes = [IO.File]::ReadAllBytes($Path)
    $peOff = [BitConverter]::ToInt32($bytes, 0x3C)
    $machine = [BitConverter]::ToUInt16($bytes, $peOff + 4)

    if( $machine -eq 0x14c ) { return 'x86' }
    if( $machine -eq 0x8664 ) { return 'x64' }
    return ('0x{0:X}' -f $machine)
}
