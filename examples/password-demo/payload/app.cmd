@echo off
setlocal
set "APPDIR=%~dp0"
if "%APPDIR:~-1%"=="\" set "APPDIR=%APPDIR:~0,-1%"
> "%APPDIR%\last-run.txt" echo Архив распакован: %DATE% %TIME%
>> "%APPDIR%\last-run.txt" echo Папка: %APPDIR%
endlocal
