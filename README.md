# 7zSD-SFX-Next

Модифицированный SFX-модуль 7-Zip (**7zSfxMod**) на базе 7-Zip 26.07.
Версия **1.9.0.4120**, дата 30.12.2026.

Репозиторий содержит исходники модуля, SDK 7-Zip, справку, тесты и пример
портативного пакета. Готовые модули и справка — в разделе **Releases**.

## Возможности

### Портативный профиль (1.9)

- `Portable="1"` — только временная папка, ожидание приложения, очистка реестра
  и удаление временной папки; файл SFX остаётся на диске (удаляется только при
  `SelfDelete="1"`). Без `DataDir` папка `Data` рядом с пакетом не создаётся.
- `PortableApp="Vendor\App"` — портативный профиль одной строкой: папка `Data`
  рядом с пакетом и ключ `HKCU\Software\Vendor\App` (сохранение и откат);
  exe лаунчера не удаляется.
- `DataDir="Data"` — папка переносимых настроек: накат перед запуском и
  сохранение изменений обратно после выхода.
- `DataDir` недоступна (файл вместо папки, нет прав) — диалога нет, пишется
  строка в журнал; `PortableFallback="local|temp|none"` выбирает обходной путь.
- `PortableProfile="1"` — подмена `APPDATA` и `LOCALAPPDATA` на
  `Data\Profile\AppData` на время работы приложения.
- `PortableExclude="cache;*.log"` — маски того, что не возвращается в `Data`.
- `LiveMode="1"` — работать с `DataDir` через локальную копию в
  `%LOCALAPPDATA%\7zSFX\Live\<имя>_<pid>\Data` и синхронизировать изменения
  обратно после выхода; если носитель только для чтения, используется
  `%LOCALAPPDATA%\SfxPortable\<имя>\Data`. Требует заданного `DataDir`.
- `RegistryRestorePersist="1"` — снимок реестра переживает падение приложения
  (`Data\settings\restore.reg` применяется при следующем запуске).
- `-PortableReset` — сброс к заводским настройкам: `portable.reg`,
  `restore.reg` и ветка реестра.

### Реестр без `cmd` и `regedit`

`Registry="ключ,имя,тип,данные[,флаги]"` — `REG_SZ`, `REG_EXPAND_SZ`,
`REG_DWORD`, `REG_QWORD`, `REG_MULTI_SZ`, `REG_BINARY`; флаги `32`, `64`,
`delete`, `deletekey`, `create`.
`RegistryCleanup` — удаление после выхода, `RegistryRestore` — снимок и откат
(суффикс `.=discard`), `RegistrySave` — хранение в `Data\settings\portable.reg`.

### Файловые операции и процессы

- `Move="источник,назначение[,флаги]"` и `Copy=...` — без вызова `cmd`;
  флаги `overwrite`, `failifexists`, `allowcopy`, `recursive`, `createpath`.
- `KillProcess="маска[,force][,failifmissing]"` — закрытие процессов до распаковки.

### Wizard-стиль интерфейса

- `UIStyle="Wizard"` — мастер установки Wizard: одно окно с шапкой-
  заголовком, рабочей областью, нижней панелью с кнопками и ссылкой HomePage;
  страницы перерисовываются внутри этого окна без пересоздания и без смены
  его положения. Фиксированный размер 503×393, кнопки «Далее >» / «< Назад» /
  «Принимаю» / «Готово», поддерживаются тёмная и светлая темы системы.
  Окно ошибки в Wizard-стиле имеет тот же размер, что и окно мастера.
- Страницы мастера: выбор языка (`ShowLanguage`, `LanguageList`,
  `LanguageTitle`, `LanguageText`), стартовая (BeginPrompt), лицензия, пароль
  (если архив зашифрован), компоненты на базе `ExtractMask` (`ShowComponents`,
  `Component1..N="Название|маски;через;точку_с_запятой|1|0"`,
  `ComponentsTitle`, `ComponentsText`), состав архива, каталог установки,
  папка в меню «Пуск» (`ShowStartMenu`, `StartMenuFolder`,
  `StartMenuTitle`, `StartMenuText`; подстановка `%StartMenuFolder%` в
  `Shortcut`; флажок «Создать папку в меню «Пуск»» с параметрами
  `StartMenuFolderChecked`/`StartMenuFolderCheckText` - пока снят, поле
  названия заблокировано и ярлыки в меню «Пуск» не создаются), ярлык на
  рабочем столе (`DesktopShortcut` в том же формате,
  что и `Shortcut`, плюс флажок `DesktopShortcutText`/
  `DesktopShortcutChecked` на странице меню «Пуск»), прогресс распаковки и
  финал с флажками `RunOnFinish` (`RunOnFinishChecked` - отмечен по
  умолчанию), `ReadMe` (`ReadMeText`, `ReadMeChecked`), `Reboot`
  (`RebootText`, с подтверждением) и «Посетить сайт автора»
  (`VisitSiteChecked` - отмечен по умолчанию, `VisitSiteRequired` - запрет
  снять, `VisitSiteText`; открывает `HomePageUrl`);
  кнопка «Назад» возвращает на предыдущую настроенную страницу.
- `Uninstall="1"` в Wizard-сборке тоже работает: модуль кладёт `uninst.exe` и
  `uninstall.ini` (с именем программы и папкой ярлыков). Деинсталлятор
  показывает подтверждение, окно прогресса удаления, удаляет папку установки,
  данные, папку в меню «Пуск» и ярлык с рабочего стола (если он создавался);
  поддерживает `/silent` и `/keepdata`.
- Программа с `Uninstall="1"` регистрируется в «Панели управления →
  Удаление программ»: `HKLM` для установки с правами администратора, `HKCU`
  иначе; `DisplayName`, `DisplayVersion`, `Publisher`, `DisplayIcon`,
  `InstallLocation`, `UninstallString`, `QuietUninstallString` (`/silent`),
  `EstimatedSize`, `InstallDate`. Параметры `UninstallDisplayName`,
  `UninstallVersion`, `UninstallPublisher`, `UninstallIcon`, `UninstallKey`,
  отключение — `UninstallControlPanel="0"`. Ключ удаляется деинсталлятором.
- Новые модули `7zsd_Wizard.sfx` и `7zsd_Wizard_x64.sfx` собраны на базе `All`
  (все методы сжатия) и используют Wizard-стиль по умолчанию; остальные
  модули и их прежний вид не меняются.
- `UIStyle="Classic"` в Wizard-модуле возвращает классические диалоги.
  Параметр `UIStyle` действует только в Wizard-сборках: диалоговые модули
  (`7zsd_LZMA_Dialogs*`) всегда показывают классические диалоги и значение
  `UIStyle="Wizard"` игнорируют.

### Область установки и страница «Папка установки» (4114)

- `InstallScope="user|machine|all"` — область установки: `user` (по умолчанию) —
  только текущий пользователь, `machine` или `all` — для всех пользователей.
  Для `machine`/`all` модуль заранее запрашивает повышение прав (UAC) и
  перезапускается с `-InstallScope=machine -InstallPath="..."`. Ключ
  командной строки `-InstallScope=machine` поддерживается.
- `ShowInstallScope="1"` — показывает на странице «Папка установки»
  радиокнопки «Только для меня (имя пользователя)» и «Для всех пользователей
  (требуются права администратора)». При выборе «Для всех» путь меняется на
  `%ProgramFiles%\<Title>`, на кнопке «Далее» появляется щит UAC; при отмене
  UAC мастер показывает предупреждение и возвращается на страницу. Для
  текущего пользователя путь по умолчанию — `%LOCALAPPDATA%\Programs\<Title>`.
  Ярлыки, ярлык удаления и запись в «Панель управления» учитывают выбранную
  область.
- `InstallScopeTitle`, `InstallScopeText` — заголовок и поясняющий текст
  области установки (принимаются конфигурацией; на странице мастера
  используются встроенные строки языка).
- Страница «Папка установки» показывает рамку с заголовком, текущее имя
  пользователя, требуемое и доступное место на диске; обзор открывается с
  папки, указанной в поле пути.
- В диалоге пароля добавлена кнопка-«глаз» для показа и скрытия ввода; радиокнопки области установки сглажены, полосы прокрутки в окнах
  лицензии и просмотра конфигурации оформляются по системной теме.
- Примеры: `wizard-demo`, `wizard-overflow`, `wizard-big-text`,
  `rich-text-wizard`; `aurora-notes` использует `ShowInstallScope="1"`.

### Исправления 4120

- Обычный SFX со встроенным архивом больше не забирает перетащенный/переданный `.7z` как внешний payload:
  аргумент остаётся в командной строке и передаётся в `RunProgram` (как и остальные аргументы).
- Режим загрузчика (внешний архив) срабатывает только в лоадере (нет встроенного архива) или при явном
  `Archive=` в конфиге: первый позиционный архивный аргумент становится payload и изымается из командной
  строки, остальные аргументы передаются в `RunProgram`.
- Проверка имени архива в командной строке использует расширение базового имени (`.7z`) или 7z-сигнатуру;
  токены после `-!` не изымаются.
- Пересобраны все 14 модулей x86/x64 с версией `1.9.0.4120`; исправлена кириллица в строках версии RU.

### Исправления 4115–4119

- RTF в окнах Wizard и классических диалогах всех модулей; RTF для `PasswordText` и `PasswordWrongText`, корректная раскладка окон пароля.
- Аргументы командной строки (включая путь к файлу, перетащенному на SFX) передаются только реально запускаемой команде `RunProgram`; пропущенная строка x86/x64 больше не сбрасывает командную строку для следующей.
- Относительные `RunProgram`/`AutoInstall` с аргументами (например, `install.bat 2`) снова ищутся в папке распаковки; путь к исполняемому файлу разрешается отдельно от аргументов.
- Пересобраны все 14 модулей x86/x64 с версией `1.9.0.4119`.

### Просмотр конфигурации, тесты и условия компонентов (4112)

- `-sfxconfig` без пути открывает окно просмотра полной конфигурации: текст
  только для чтения, окно растягивается, полоса прокрутки оформляется по теме
  системы. С путём файл сохраняется целиком, включая языковые секции, без UTF-8 BOM.
- `Component1..Component10="Подпись|маски|состояние|условия"` — четвёртое поле
  задаёт условия доступности через `;`: `admin`, `online`, `dotnet`, `java`,
  `os:X.Y`, `comp:N` или `comp:Подпись`; отрицание — `!`. Недоступный
  компонент блокируется и снимается, при выполнении условий отметка
  восстанавливается; состояние пересчитывается при переключении флажков.
- `-sfxtest:D:...a...q` — визуальный тест всех окон, которые проект реально
  показывает по своей конфигурации (`a`), с авто-закрытием окон (`q`, 700 мс).
  `-sfxtestreport:файл` сохраняет JSON-отчёт (окна, проверки, код возврата;
  `-` или пустое значение — в stdout).
- При запуске конфигурация проверяется; предупреждения (неизвестные параметры,
  неверные `GUIMode`/`UIStyle`/`OverwriteMode`, конфликты `GUIMode="2"` с
  диалогами, `ExtractOnly="1"` с `RunProgram`/`AutoInstall`/`ExecuteFile`/
  `RunAfter`, `ShowComponents` и `ComponentN`) пишутся в `LogFile`.

### Остальное

- `LogFile` — журнал шагов, `RetryAttempts` — повторы распаковки,
  `Language`, `PayloadCRC`, `PayloadSHA256`, переопределение параметров
  из командной строки.
- `ExtractOnly` / `ExtractOnlyList` — режим извлечения без установки.
- `SingleInstance` — защита от второго запуска при фиксированном `InstallPath`.
- `Password="..."` — пароль архива из конфига, без диалога.
- Новые параметры страниц: `ShowLanguage`/`LanguageList`/`LanguageTitle`/
  `LanguageText`, `ShowComponents`/`ComponentsTitle`/`ComponentsText`/
  `ComponentN`, `ShowStartMenu`/`StartMenuFolder`/`StartMenuTitle`/
  `StartMenuText`, `DesktopShortcut`/`DesktopShortcutText`/
  `DesktopShortcutChecked`, `ReadMe`/`ReadMeText`, `Reboot`/`RebootText`.
- Уникальная временная папка распаковки, защита от удаления занятых файлов,
  запасная папка `%LOCALAPPDATA%\7zSFX_Temp`.
- В скрытом режиме (`GUIMode="2"`) ошибка пишется в журнал и не блокирует
  процесс невидимым модальным окном.

## Структура

```
7zSfxMod/        исходники модуля, makefile, конфиги, changelog
7-Zip/           SDK 7-Zip 26.07 (зависимость сборки)
help/            исходники справки RU/EN и скрипты сборки CHM/TXT
test/            тесты (PowerShell)
examples/        пример портативного пакета
tools/           sfx-common.ps1, find-msvc.cmd
shim/            заглушка afxres.h для Build Tools
build.cmd        сборка модуля
LICENSE.md       лицензия
```

## Сборка

Нужен Visual Studio 2022 Build Tools с компонентом C++ (или MSVC нужной
разрядности) и `nmake`.

```cmd
build.cmd x86 LZMA
build.cmd x64 All
build.cmd x86 Dialogs
build.cmd x86 Wizard
build.cmd x64 Wizard
```

Доступные цели: `LZMA`, `LZMA2`, `Deflate`, `PPMd`, `All`, `Dialogs`, `Wizard`
Результат: `output\7zsd*.sfx`. Модули собраны со статическим CRT и не требуют
Visual C++ Redistributable.

Все исходники лежат в одной папке `7zSfxMod/sources`. Цели `Dialogs` и `Wizard`
собираются из одного и того же кода: классический Dialog-модуль получает
`_SFX_CLASSIC` (как и `_SFXTOOLS`), Wizard-сборка — `SFX_WIZARD`; Wizard-страницы
мастера, панель управления и прочие Wizard-доработки в классическую сборку не
попадают.

Сборка всех 14 модулей — вызовом `build.cmd` для каждой пары архитектура/метод.

## Тесты

Тесты ожидают собранные модули в `output\`.

```powershell
powershell -ExecutionPolicy Bypass -File test\test_all.ps1
powershell -ExecutionPolicy Bypass -File test\test_registry19.ps1
powershell -ExecutionPolicy Bypass -File test\test_masks.ps1
powershell -ExecutionPolicy Bypass -File test\test-extractonly.ps1 -Module output\7zsd_LZMA.sfx
```

`test-all` требует 7-Zip (`7z.exe`) в PATH или в стандартных каталогах.

## Справка

Исходники: `help/chm_new` (RU), `help/chm_en_src` (EN), скрипты
`help/build_chm2.ps1` и `help/build_chm_en.ps1`. Собранные CHM и TXT входят
в релизы.

## Пример

`examples/portable-demo` — минимальный портативный пакет с `Data`, реестром
и журналом. Сборка:

```powershell
powershell -ExecutionPolicy Bypass -File examples\portable-demo\build.ps1
```

## Лицензия

См. `LICENSE.md`.
