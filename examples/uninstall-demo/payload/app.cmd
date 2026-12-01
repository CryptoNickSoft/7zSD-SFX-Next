@echo off
rem Демонстрационная "программа". Пишет настройки в профиль, как обычное
rem приложение, чтобы было видно, что удаление убирает и следы программы.
setlocal
set "APPDIR=%~dp0"
if "%APPDIR:~-1%"=="\" set "APPDIR=%APPDIR:~0,-1%"

if not exist "%APPDATA%\UninstallDemo" mkdir "%APPDATA%\UninstallDemo"
> "%APPDATA%\UninstallDemo\settings.ini" echo [demo]
>> "%APPDATA%\UninstallDemo\settings.ini" echo installed=%DATE% %TIME%
>> "%APPDATA%\UninstallDemo\settings.ini" echo folder=%APPDIR%

> "%APPDIR%\last-run.txt" echo Запуск: %DATE% %TIME%
>> "%APPDIR%\last-run.txt" echo Папка: %APPDIR%

echo.
echo  Демонстрационная программа запущена.
echo  Настройки: %APPDATA%\UninstallDemo\settings.ini
echo  Папка:     %APPDIR%
echo.
endlocal
