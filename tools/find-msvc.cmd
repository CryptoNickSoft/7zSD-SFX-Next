@echo off
rem ============================================================================
rem  Locate vcvarsall.bat and return its full path in the VCVARS variable.
rem
rem  Called as:   call "%~dp0find-msvc.cmd"
rem  Exit code:   0 = found, 1 = not found
rem
rem  Deliberately no setlocal: the caller must see VCVARS afterwards.
rem  Lookup order:
rem    1. VCVARSALL environment variable (explicit override)
rem    2. VSINSTALLDIR environment variable (set inside a developer prompt)
rem    3. vswhere.exe from the Visual Studio Installer (any edition, any version)
rem    4. standard Visual Studio 2022 folders
rem    5. C:\BuildTools (compact Build Tools layout)
rem ============================================================================

set "VCVARS="

if defined VCVARSALL if exist "%VCVARSALL%" set "VCVARS=%VCVARSALL%"
if defined VCVARS goto :found

if defined VSINSTALLDIR if exist "%VSINSTALLDIR%\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=%VSINSTALLDIR%\VC\Auxiliary\Build\vcvarsall.bat"
if defined VCVARS goto :found

rem %ProgramFiles(x86)% contains parentheses, so it is captured on its own line
rem and never used inside a parenthesized block.
set "PF86=%ProgramFiles(x86)%"
if not defined PF86 set "PF86=%ProgramFiles%"

if exist "%PF86%\Microsoft Visual Studio\Installer\vswhere.exe" for /f "usebackq delims=" %%i in (`"%PF86%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do if exist "%%i\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=%%i\VC\Auxiliary\Build\vcvarsall.bat"
if defined VCVARS goto :found

for %%e in (BuildTools Community Professional Enterprise) do if not defined VCVARS if exist "%PF86%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=%PF86%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvarsall.bat"
for %%e in (BuildTools Community Professional Enterprise) do if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvarsall.bat"
if not defined VCVARS if exist "C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"

if defined VCVARS goto :found
exit /b 1

:found
exit /b 0
