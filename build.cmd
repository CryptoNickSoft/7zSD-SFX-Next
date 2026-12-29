@echo off
setlocal EnableExtensions
rem ============================================================================
rem  SFX module 7zSD-SFX-Next build.
rem
rem  Usage: build.cmd [x86|x64] [LZMA|LZMA2|Deflate|PPMd|All|Dialogs|Wizard]
rem  Default: x86 LZMA
rem
rem  Output: output\7zsd*.sfx
rem ============================================================================

set "ROOT=%~dp0"
set "CPU=%~1"
if "%CPU%"=="" set "CPU=x86"
set "SUB=%~2"
if "%SUB%"=="" set "SUB=LZMA"

set "ARCH="
if /I "%CPU%"=="x86"   set "ARCH=x86"
if /I "%CPU%"=="x64"   set "ARCH=x64"
if /I "%CPU%"=="amd64" set "ARCH=x64"
if not defined ARCH (
    echo [build] unknown architecture "%CPU%": use x86 or x64
    exit /b 2
)

set "SUBSET="
set "TOOLS="
set "WIZARDUI="
set "METHODS="
rem Only known targets are accepted: the old "Base" target produced a byte-identical
rem copy of the LZMA module and has been removed.
if /I "%SUB%"=="LZMA"    (set "SUBSET=MODULE_SUBNAME=LZMA"    & set "METHODS=COMPRESS_COPY=1 COMPRESS_BCJ=1 COMPRESS_BCJ2=1 COMPRESS_DELTA=1 COMPRESS_LZMA=1")
if /I "%SUB%"=="LZMA2"   (set "SUBSET=MODULE_SUBNAME=LZMA2"   & set "METHODS=COMPRESS_COPY=1 COMPRESS_BCJ=1 COMPRESS_BCJ2=1 COMPRESS_DELTA=1 COMPRESS_LZMA=1 COMPRESS_LZMA2=1")
if /I "%SUB%"=="Deflate" (set "SUBSET=MODULE_SUBNAME=Deflate" & set "METHODS=COMPRESS_COPY=1 COMPRESS_DEFLATE=1")
if /I "%SUB%"=="PPMd"    (set "SUBSET=MODULE_SUBNAME=PPMd"    & set "METHODS=COMPRESS_COPY=1 COMPRESS_PPMD=1")
if /I "%SUB%"=="All"     (set "SUBSET=MODULE_SUBNAME=All"     & set "METHODS=COMPRESS_COPY=1 COMPRESS_BCJ=1 COMPRESS_BCJ2=1 COMPRESS_DELTA=1 COMPRESS_LZMA=1 COMPRESS_LZMA2=1 COMPRESS_DEFLATE=1 COMPRESS_PPMD=1")
if /I "%SUB%"=="Dialogs" (
    set "SUBSET=MODULE_SUBNAME=LZMA_Dialogs"
    set "METHODS=COMPRESS_COPY=1 COMPRESS_BCJ=1 COMPRESS_BCJ2=1 COMPRESS_DELTA=1 COMPRESS_LZMA=1"
    set "TOOLS=_SFXTOOLS=1"
)
if /I "%SUB%"=="Wizard" (
    set "SUBSET=MODULE_SUBNAME=Wizard"
    set "METHODS=COMPRESS_COPY=1 COMPRESS_BCJ=1 COMPRESS_BCJ2=1 COMPRESS_DELTA=1 COMPRESS_LZMA=1 COMPRESS_LZMA2=1 COMPRESS_DEFLATE=1 COMPRESS_PPMD=1"
    set "WIZARDUI=SFX_WIZARD=1"
)
if not defined METHODS (
    echo [build] unknown target "%SUB%": use LZMA, LZMA2, Deflate, PPMd, All, Dialogs or Wizard
    exit /b 2
)

rem vcvarsall: locate via tools\find-msvc.cmd
set "VCVARS="
if exist "%ROOT%tools\find-msvc.cmd" call "%ROOT%tools\find-msvc.cmd"
if not defined VCVARS (
    if exist "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
)
if not defined VCVARS (
    if exist "C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
)
if not defined VCVARS (
    echo [build] vcvarsall.bat not found. Install Visual Studio Build Tools with C++.
    exit /b 1
)

if not exist "%ROOT%7zSfxMod\makefile" (
    echo [build] source folder not found: %ROOT%7zSfxMod
    exit /b 1
)

echo [build] root   : %ROOT%
echo [build] config : %ARCH% / %SUB%
echo [build] vcvars : %VCVARS%

call "%VCVARS%" %ARCH% >nul
if errorlevel 1 (
    echo [build] vcvarsall.bat failed for %ARCH%
    exit /b 1
)

rem afxres.h shim for Build Tools without MFC
if exist "%ROOT%shim\afxres.h" set "INCLUDE=%ROOT%shim;%INCLUDE%"

rem 7zSfxMod.rc2 embeds res\uninst32.exe and res\uninst64.exe:
rem build them first, each in its own process so vcvars of this shell stays intact
if /I "%SUB%"=="Dialogs" call :build_uninst
if /I "%SUB%"=="Wizard" call :build_uninst
cd /d "%ROOT%7zSfxMod" || (
    echo [build] cannot change directory to "%ROOT%7zSfxMod"
    exit /b 1
)

nmake -nologo SFX_CRYPTO=1 SFX_VOLUMES=1 _SFX_MAINTAINER=1 CPU=%CPU% %SUBSET% %METHODS% %TOOLS% %WIZARDUI% build
exit /b %ERRORLEVEL%


goto :eof

:build_uninst
cmd /c call "%ROOT%7zSfxMod\sources\build_uninst.cmd" x86
if errorlevel 1 (echo [build] uninst x86 failed & exit /b 1)
cmd /c call "%ROOT%7zSfxMod\sources\build_uninst.cmd" x64
if errorlevel 1 (echo [build] uninst x64 failed & exit /b 1)
goto :eof
