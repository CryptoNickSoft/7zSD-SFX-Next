@echo off
rem build_uninst.cmd [x86|x64]
rem Builds res\uninst32.exe (default) or res\uninst64.exe:
rem no CRT, no STL, Windows subsystem - a few kilobytes.
setlocal
set "SRC=%~dp0"
if /i "%~1"=="x64" (
    set "ARCH=x64"
    set "OUT=uninst64.exe"
) else (
    set "ARCH=x86"
    set "OUT=uninst32.exe"
)

rem vcvarsall is located by tools\find-msvc.cmd - the same lookup build.cmd uses
set "FIND=%~dp0..\..\tools\find-msvc.cmd"
if exist "%FIND%" call "%FIND%"
if not defined VCVARS if exist "C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
if not defined VCVARS (
    echo [uninst] vcvarsall.bat not found
    exit /b 1
)
call "%VCVARS%" %ARCH% >nul
if errorlevel 1 exit /b 1
if errorlevel 1 exit /b 1

pushd "%SRC%"
cl /nologo /c /utf-8 /O1 /Oi /GS- /GR- /EHsc- /Gy /Gw /Zl /DUNICODE /D_UNICODE uninst.cpp
if errorlevel 1 goto :fail

rc /nologo /I "." /fo "uninst.res" uninst.rc
if errorlevel 1 goto :fail

link /nologo /SUBSYSTEM:WINDOWS /ENTRY:WinMainCRTStartup /NODEFAULTLIB ^
    /OPT:REF /OPT:ICF /INCREMENTAL:NO /OUT:"res\%OUT%" ^
    uninst.obj uninst.res kernel32.lib user32.lib advapi32.lib gdi32.lib shell32.lib
if errorlevel 1 goto :fail

del uninst.obj uninst.res >nul 2>&1
popd
echo Built res\%OUT%
exit /b 0

:fail
del uninst.obj uninst.res >nul 2>&1
popd
echo Build failed
exit /b 1
