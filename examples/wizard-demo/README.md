# Wizard UI Demo

Пример установщика, показывающего все окна Wizard-мастера модулей
`7zsd_Wizard.sfx` (x86) и `7zsd_Wizard_x64.sfx` (x64):

1. Выбор языка (`ShowLanguage`, `LanguageList` — английский/русский;
   язык переключает встроенные строки модуля и языковую секцию конфигурации
   `;!@Install@!UTF-8:Language:1049!`).
2. Стартовая страница (`BeginPrompt`, с обратным отсчётом `BeginPromptTimeout`).
3. Лицензионное соглашение (`LicenseText`, флажок принятия).
4. Пароль (`PasswordTitle`/`PasswordText`) — для зашифрованного архива.
5. Компоненты (`ShowComponents`, `Component1`, `Component2` — маски
   `ExtractMask`; снятый компонент не попадает в список состава и не
   распаковывается, состояние сохраняется при возврате «Назад»).
6. Состав архива (`ShowContents`, показывает файлы с учётом компонентов).
7. Каталог установки (`GUIFlags="128"`, `ExtractPathText`).
8. Папка в меню «Пуск» (`ShowStartMenu`, `StartMenuFolder`; подставляется
   в `Shortcut` через `%StartMenuFolder%` или в пустую папку ярлыка типа `P`/`Pu`);
   здесь же флажок «ярлык на рабочем столе» (`DesktopShortcut`,
   `DesktopShortcutText`/`DesktopShortcutChecked`), который по умолчанию включён.
9. Прогресс распаковки (`ExtractTitle`, `ExtractDialogText`).
10. Финал (`FinishMessage`) с тремя необязательными флажками:
    `RunOnFinish`/`RunOnFinishText`, `ReadMe`/`ReadMeText`,
    `Reboot`/`RebootText` (перезагрузка запрашивает подтверждение).
11. `Uninstall="1"` кладёт `uninst.exe` и `uninstall.ini`; деинсталлятор
    спрашивает подтверждение, показывает окно прогресса удаления, удаляет
    папку установки, папку ярлыков из меню «Пуск» и ярлык с рабочего стола.

На всех страницах: ссылка в футере (`HomePageText`/`HomePageUrl`), кнопка
«< Назад» (если есть предыдущая страница), подтверждение отмены
(`CancelPrompt`, включено `GUIFlags="384"` = 128 + 256), справка (`HelpText`).
`GUIMode="0"` — стандартный режим: на странице распаковки доступна кнопка
«Отмена» (с вопросом подтверждения).

Тексты обычные (без RTF).

## Сборка

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Out demo.exe
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Module ..\..\output\7zsd_Wizard_x64.sfx -Out demo-x64.exe
```

`demo.exe = [модуль .sfx] + wizard.ini + payload.7z` — готовые `demo-x86.exe`,
`demo-x64.exe` и их большие варианты лежат рядом.

Для просмотра прогресса распаковки (обычный пример распаковывается мгновенно):
`build.ps1 -Big` генерирует ~2000 файлов в `payload-big.7z` и собирает
`demo-big.exe` — распаковка занимает несколько секунд, ползунок и проценты
в заголовке движутся.

Зашифрованный архив (шифрование заголовков `-mhe=on`, пароль в конфиге не указан,
поэтому модуль спрашивает его страницей мастера):

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Big -Password demo123
```

Результат — `demo-big-password.exe` и `demo-big-password-x64.exe` (в этом примере
пароль `demo123`). Последовательность страниц мастера: язык → старт → лицензия →
пароль → компоненты → состав архива → каталог → папка «Пуск» → прогресс → финал.
