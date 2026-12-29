# RTF в Wizard-модуле

Пример для `7zsd_Wizard.sfx` / `7zsd_Wizard_x64.sfx` с разметкой RTF в
`BeginPrompt`, `LicenseText`, `ContentsText`, `ExtractPathText` и
`FinishMessage`. Используется `UIStyle="Wizard"` и `GUIMode="0"`.

## Состав

| Файл | Назначение |
|---|---|
| `wizard.ini` | конфигурация с RTF-текстами |
| `payload\readme.txt` | демонстрационный файл внутри архива |
| `build.ps1` | собирает `demo.exe` (x86) и `demo-x64.exe` (x64) |
| `README.md` | этот файл |

## Сборка

Сначала должны быть собраны Wizard-модули в `output\`, затем:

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

В `InstallPath` указан `%LOCALAPPDATA%\RtfWizardDemo`, права администратора не
нужны.
