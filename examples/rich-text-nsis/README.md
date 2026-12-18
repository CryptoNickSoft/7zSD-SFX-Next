# RTF в NSIS-модуле

Пример для `7zsd_NSIS.sfx` / `7zsd_NSIS_x64.sfx` с разметкой RTF в
`BeginPrompt`, `LicenseText`, `ContentsText`, `ExtractPathText` и
`FinishMessage`. Используется `UIStyle="NSIS"` и `GUIMode="0"`.

## Состав

| Файл | Назначение |
|---|---|
| `nsis.ini` | конфигурация с RTF-текстами |
| `payload\readme.txt` | демонстрационный файл внутри архива |
| `build.ps1` | собирает `demo.exe` (x86) и `demo-x64.exe` (x64) |
| `README.md` | этот файл |

## Сборка

Сначала должны быть собраны NSIS-модули в `output\`, затем:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

## Что смотреть

При запуске `demo.exe` или `demo-x64.exe`:

1. стартовая страница — RTF-заголовок и цветной/полужирный/курсивный текст;
2. страница лицензии — RTF-разметка лицензии и работа флажка принятия;
3. страница состава архива — RTF-заголовок;
4. выбор папки — RTF-подпись;
5. финальная страница — выравнивание, цвета и начертания RTF-текста.

В `InstallPath` указан `%LOCALAPPDATA%\RtfNsisDemo`, права администратора не
нужны.
