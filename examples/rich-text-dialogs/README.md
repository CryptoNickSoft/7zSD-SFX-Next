# RTF в диалоговом модуле

Пример для `7zsd_LZMA_Dialogs.sfx` / `7zsd_LZMA_Dialogs_x64.sfx`: одна и та же
разметка RTF в `BeginPrompt`, `LicenseText`, `ContentsText`, `ExtractPathText`
и `FinishMessage`.

## Состав

| Файл | Назначение |
|---|---|
| `demo.ini` | конфигурация с RTF-текстами |
| `payload\readme.txt` | демонстрационный файл внутри архива |
| `build.ps1` | собирает `demo.exe` (x86) и `demo-x64.exe` (x64) |
| `README.md` | этот файл |

## Сборка

Сначала должны быть собраны Dialogs-модули в `output\`, затем:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

## Что смотреть

При запуске `demo.exe` или `demo-x64.exe`:

1. окно `BeginPrompt` — заголовок и цветной/полужирный/курсивный RTF-текст;
2. окно лицензии — RTF-разметка и читаемость текста;
3. окно состава архива — RTF-заголовок;
4. выбор папки — RTF-подпись;
5. финальное окно — выравнивание, цвета и начертания RTF-текста.

В `InstallPath` указан `%LOCALAPPDATA%\RtfDialogsDemo`, права администратора не
нужны.
