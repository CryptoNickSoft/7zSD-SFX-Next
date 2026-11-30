# 7zSD-SFX-Next

Модифицированный SFX-модуль 7-Zip (**7zSfxMod**) на базе 7-Zip 26.06.
Версия **1.9.0.4100**, дата 30.11.2026.

Репозиторий содержит исходники модуля, SDK 7-Zip, справку, тесты и пример
портативного пакета. Готовые модули и справка — в разделе **Releases**.

## Возможности

### Портативный профиль (1.9)

- `Portable="1"` — только временная папка, ожидание приложения, очистка реестра,
  удаление временной папки и самого exe.
- `PortableApp="Vendor\App"` — портативный профиль одной строкой: папка `Data`
  рядом с пакетом и ключ `HKCU\Software\Vendor\App` (сохранение и откат).
- `DataDir="Data"` — папка переносимых настроек: накат перед запуском и
  сохранение изменений обратно после выхода.
- `DataDir` недоступна (файл вместо папки, нет прав) — диалога нет, пишется
  строка в журнал; `PortableFallback="local|temp|none"` выбирает обходной путь.
- `PortableProfile="1"` — подмена `APPDATA` и `LOCALAPPDATA` на
  `Data\Profile\AppData` на время работы приложения.
- `PortableExclude="cache;*.log"` — маски того, что не возвращается в `Data`.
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

### Остальное

- `LogFile` — журнал шагов, `RetryAttempts` — повторы распаковки,
  `Language`, `PayloadCRC`, `PayloadSHA256`, переопределение параметров
  из командной строки.
- `ExtractOnly` / `ExtractOnlyList` — режим извлечения без установки.
- `SingleInstance` — защита от второго запуска при фиксированном `InstallPath`.
- `Password="..."` — пароль архива из конфига, без диалога.
- Уникальная временная папка распаковки, защита от удаления занятых файлов,
  запасная папка `%LOCALAPPDATA%\7zSFX_Temp`.
- В скрытом режиме (`GUIMode="2"`) ошибка пишется в журнал и не блокирует
  процесс невидимым модальным окном.

## Структура

```
7zSfxMod/        исходники модуля, makefile, конфиги, changelog
7-Zip/           SDK 7-Zip 26.06 (зависимость сборки)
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
```

Доступные цели: `Base`, `LZMA`, `LZMA2`, `Deflate`, `PPMd`, `All`, `Dialogs`.
Результат: `output\7zsd*.sfx`. Модули собраны со статическим CRT и не требуют
Visual C++ Redistributable.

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
