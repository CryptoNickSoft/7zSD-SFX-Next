@echo off
setlocal
title SfxPortableDemo payload
echo.
echo === SfxPortableDemo payload ===
echo Working folder: %~dp0
echo.
echo [1] Files in the extracted payload:
dir /b "%~dp0"
echo.
echo [2] Settings overlaid from DataDir:
if exist "%~dp0settings.ini" (type "%~dp0settings.ini") else (echo     settings.ini not found)
echo.
echo [3] Registry: creating a cache key that RegistryCleanup deletes after exit...
reg add "HKCU\Software\SfxPortableDemo\Cache" /f >nul 2>&1
reg add "HKCU\Software\SfxPortableDemo\Cache" /v Stamp /t REG_SZ /d "%DATE% %TIME%" /f >nul 2>&1
echo     HKCU\Software\SfxPortableDemo\Cache created
echo.
echo [4] Registry: writing a per-run value that RegistryRestore rolls back...
reg add "HKCU\Software\SfxPortableDemo\User" /v LastRun /t REG_SZ /d "%DATE% %TIME%" /f >nul 2>&1
echo     HKCU\Software\SfxPortableDemo\User\LastRun written
echo.
echo [5] Registry: writing a value that RegistrySave keeps between runs...
reg add "HKCU\Software\SfxPortableDemo\Settings" /v LastRun /t REG_SZ /d "%DATE% %TIME%" /f >nul 2>&1
echo     HKCU\Software\SfxPortableDemo\Settings\LastRun written
echo.
echo [6] File: appending a line to settings.ini (DataDir saves it back)...
>>"%~dp0settings.ini" echo LastRun=%DATE% %TIME%
echo     done
echo.
echo The temporary folder is alive while this window is open.
echo Look at the folder printed above, then return here.
echo.
echo Press any key to exit the demo...
pause >nul
echo Bye.
