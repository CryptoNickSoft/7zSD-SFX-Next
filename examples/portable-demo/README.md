# SfxPortableDemo — портативный пакет на 7zSD-SFX-Mod 1.9.0.4100

Учебный пример для ручных тестов нового функционала: портативный профиль,
работа с реестром без `cmd`/`regedit`, снимок и откат, сохранение настроек
рядом с пакетом. Пакет собран на модуле **1.9.0.4100**.

---

## 1. Что внутри

```
examples\portable-demo\
  demo.ini                 конфиг SFX (вшивается в exe)
  payload\                 полезная нагрузка: то, что распаковывается во временную папку
    run.cmd                «приложение»: пишет в реестр и в settings.ini, ждёт Enter
    extra\notes.txt        просто файл, чтобы видеть содержимое temp
  Data\                    портативные настройки рядом с exe (DataDir="Data")
    settings.ini           настройки, которые приложение дописывает
  build.ps1                сборка demo.exe: модуль + demo.ini + payload.7z
  demo.exe                 результат сборки (создаётся build.ps1)
  payload.7z               архив нагрузки (создаётся build.ps1)
  README.md                этот документ
```

Важно: папка `Data` должна лежать **рядом с demo.exe**. Она — часть пакета,
а не архива.

---

## 2. Сборка

```powershell
cd 7zsfx\examples\portable-demo
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

Скрипт берёт модуль `..\..\port_2606\output\7zsd_LZMA.sfx` и `7z.exe`
(из `C:\Program Files\7-Zip` или из `SFXPress\build\Bin`).

Другой модуль:

```powershell
.\build.ps1 -Module "..\..\port_2606\output\7zsd_All_x64.sfx"
```

**Почему архив собирается с `-m0=lzma`:** LZMA-модуль не умеет LZMA2-архивы.
Архив с LZMA читают все модули (LZMA, LZMA2, All, Dialogs). Если взять
LZMA2-архив и LZMA-модуль, при запуске будет «7-Zip: Метод не поддерживается».

---

## 3. Запуск

```powershell
.\demo.exe
```

Профиль `Portable="1"` означает:

- архив распаковывается **только** во временную папку (`InstallPath` игнорируется);
- модуль **ждёт** закрытия окна `run.cmd`;
- после закрытия: сохранение `Data`, запись `portable.reg`, удаление ключей,
  откат снимка, удаление временной папки и **самого demo.exe**.

Поэтому для повторных запусков держите копию: `copy demo.exe demo-test.exe`
и запускайте копию.

Пока окно открыто, посмотрите путь в первой строке — это и есть временная
папка распаковки. После закрытия окна её уже не будет.

---

## 4. Разбор конфига `demo.ini`

| Строка | Что делает |
|---|---|
| `GUIMode="2"` | тихий режим, без диалогов |
| `Portable="1"` | портативный профиль целиком (см. выше) |
| `KeepOnError="1"` | при ошибке реестра/файлов/запуска временная папка не удаляется |
| `LogFile="%TEMP%\SfxPortableDemo.log"` | журнал; переменные раскрываются |
| `DataDir="Data"` | папка настроек рядом с exe: копируется в рабочую папку до запуска, изменения возвращаются после |
| `Registry=...Version,REG_SZ` | строка |
| `Registry=...Installed,REG_DWORD` | 32-битное число |
| `Registry=...Big,REG_QWORD` | 64-битное число |
| `Registry=...Paths,REG_MULTI_SZ` | список через `\|` |
| `Registry=...Blob,REG_BINARY` | байты в hex |
| `Registry=...OldValue,,,delete` | удалить значение (отсутствие — не ошибка) |
| `Registry=...\Legacy,,,deletekey` | удалить ключ с подключами |
| `Registry=...\Created,,,create` | создать пустой ключ |
| `RegistryRestore=...\User` | снимок ключа до запуска, откат после |
| `RegistryCleanup=...\Cache` | удалить ключ после выхода |
| `RegistrySave=...\Settings` | сохранить в `Data\settings\portable.reg`, применить при следующем запуске |
| `RunProgram="run.cmd"` | запуск нагрузки; `waitall` добавляется автоматически из-за `Portable=1` |

Полная справка по параметрам — страница «Портативный профиль и работа с реестром»
в CHM (`help\ru\7zSD_RU_plus.chm`, раздел «Новые функции»).

---

## 4.2. Новые возможности портативного профиля

| Параметр | Что делает |
|---|---|
| `PortableApp="Vendor\App"` | одна строка вместо `Portable`, `DataDir`, `RegistrySave`, `RegistryRestore`: папка `Data` рядом с exe и ключ `HKCU\Software\Vendor\App` |
| `PortableProfile="1"` | подменяет `APPDATA`/`LOCALAPPDATA` на `Data\Profile\AppData\...` (включается автоматически при `PortableApp`) |
| `PortableExclude="cache;*.log"` | кэши и журналы не возвращаются в `Data` после выхода |
| `RegistryRestorePersist="1"` | снимок реестра переживает падение: `Data\settings\restore.reg` применяется при следующем запуске |
| `-PortableReset` | удаляет `portable.reg`, `restore.reg` и ветку реестра — сброс к заводским настройкам |

Минимальный `demo.ini` для такого режима:

```ini
PortableApp="MyVendor\MyApp"
PortableProfile="1"
PortableExclude="cache;*.log"
RegistryRestorePersist="1"
RunProgram="app.exe"
```

Сброс настроек вручную:

```powershell
.\demo.exe -PortableReset
```
## 5. Что делает `run.cmd`

1. Печатает путь временной папки и список распакованных файлов.
2. Показывает `settings.ini`, накатанный из `Data`.
3. Создаёт `HKCU\Software\SfxPortableDemo\Cache` — его удалит `RegistryCleanup`.
4. Пишет `...\User\LastRun` — его откатит `RegistryRestore`.
5. Пишет `...\Settings\LastRun` — его сохранит `RegistrySave`.
6. Дописывает строку `LastRun=...` в `settings.ini` — файл вернётся в `Data`.
7. Ждёт Enter.

---

## 6. Сценарии ручной проверки

Перед первым запуском при желании подготовьте «грязное» состояние:

```powershell
Remove-Item HKCU:\Software\SfxPortableDemo -Recurse -Force -ErrorAction SilentlyContinue
New-Item HKCU:\Software\SfxPortableDemo -Force | Out-Null
New-ItemProperty HKCU:\Software\SfxPortableDemo -Name OldValue -Value "to-delete"
New-Item HKCU:\Software\SfxPortableDemo\Legacy\Sub -Force | Out-Null
New-Item HKCU:\Software\SfxPortableDemo\User -Force | Out-Null
New-ItemProperty HKCU:\Software\SfxPortableDemo\User -Name Marker -Value "keep-me"
```

| № | Действие | Ожидание |
|---|---|---|
| 1 | Запустить `demo.exe` | окно показывает временную папку, файлы `run.cmd`, `extra\notes.txt`, `settings.ini` |
| 2 | Закрыть окно (Enter) | окно исчезает, `demo.exe` удаляется, временная папка удаляется |
| 3 | `Get-ItemProperty HKCU:\Software\SfxPortableDemo` | `Version=1.9.0.4100`, `Installed=4100`, `Big=1099511627776` |
| 4 | `(Get-ItemProperty HKCU:\Software\SfxPortableDemo -Name Paths).Paths` | два элемента: `%TEMP%` и профиль пользователя |
| 5 | `(Get-ItemProperty ... -Name Blob).Blob` | `222,173,190,239` (DE AD BE EF) |
| 6 | `OldValue` | отсутствует |
| 7 | `HKCU:\Software\SfxPortableDemo\Legacy` | отсутствует |
| 8 | `HKCU:\Software\SfxPortableDemo\Created` | существует, пустой |
| 9 | `HKCU:\Software\SfxPortableDemo\Cache` | отсутствует (удалён `RegistryCleanup`) |
| 10 | `HKCU:\...\User\LastRun` | отсутствует (откат снимка) |
| 11 | `HKCU:\...\User\Marker` | `keep-me` (снимок вернул исходное значение) |
| 12 | `HKCU:\...\Settings\LastRun` | содержит дату/время последнего запуска |
| 13 | `Data\settings.ini` | появилась строка `LastRun=...` |
| 14 | `Data\settings\portable.reg` | существует, внутри строки `K|...` и `V|LastRun|...` |
| 15 | Запустить копию второй раз | в окне `settings.ini` уже с прошлым `LastRun` (данные вернулись) |

Проверка реестра одной командой:

```powershell
Get-ChildItem HKCU:\Software\SfxPortableDemo -Recurse |
  ForEach-Object { $_.Name; (Get-Item $_.PSPath).Property | ForEach-Object { "  $_ = " + (Get-ItemProperty $_.PSPath -Name $_ -ErrorAction SilentlyContinue).$_ } }
```

### 6.1. Удаление записей вручную

```powershell
copy demo.exe demo-rm.exe
.\demo-rm.exe -RegistryRemove -y
```

Ожидание: `HKCU\Software\SfxPortableDemo\Cache` удаляется по списку
`RegistryCleanup`, архив не распаковывается, `demo-rm.exe` остаётся на месте
(режим ручного удаления не портативный).

### 6.2. Ошибка и `KeepOnError`

1. Испортите архив: откройте `payload.7z` в hex-редакторе и измените байт
   в середине данных, либо соберите пакет с заведомо битым архивом.
2. Запустите — модуль покажет ошибку извлечения.
3. С `KeepOnError="1"` временная папка останется для разбора. Уберите параметр
   и повторите — папка будет удалена.

Примечание: ошибка **извлечения** не покрывается `KeepOnError` — движок удаляет
папку сам. Параметр работает для ошибок реестра, файловых операций и запуска.

### 6.3. Проверка лога

```powershell
Get-Content "$env:TEMP\SfxPortableDemo.log" -Tail 30
```

Ожидаемые строки одного запуска:

```
=== 2026-11-30 18:30:13 pid=16568 ===
[crc] cfg PayloadCRC absent -> disabled
[extract] OK
[registry-restore] captured 0 keys
[registry] ok            (по одной на каждую строку Registry)
[data] overlaid
[run] executing batch
[data] saved back
[registry-save] saved
[registry-cleanup] done
[registry-restore] restored
[done] OK
```

| Строка | Значение |
|---|---|
| `[registry] ok` | строка `Registry` применена |
| `[registry] FAILED: ...` | ошибка Win32, код возврата 13 |
| `[registry] INVALID: ...` | ошибка разбора строки |
| `[registry-restore] captured N keys` | сколько ключей попало в снимок |
| `[registry-restore] restored` | снимок восстановлен |
| `[registry-cleanup] done` | удаление выполнено |
| `[registry-save] saved` | файл `portable.reg` записан |
| `[data] overlaid` / `[data] saved back` | накат и возврат `Data` |
| `[registry-remove] deleted=N` | итог ручного удаления |

---

## 7. Очистка после тестов

```powershell
Remove-Item HKCU:\Software\SfxPortableDemo -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item "$env:TEMP\SfxPortableDemo.log" -Force -ErrorAction SilentlyContinue
Remove-Item .\demo.exe, .\demo-rm.exe, .\payload.7z -Force -ErrorAction SilentlyContinue
# вернуть settings.ini к исходному виду
git checkout -- Data\settings.ini   # если проект в git, иначе отредактируйте вручную
Remove-Item .\Data\settings\portable.reg -Recurse -Force -ErrorAction SilentlyContinue
```

---

## 8. Частые проблемы

| Симптом | Причина | Решение |
|---|---|---|
| «7-Zip: Метод не поддерживается» | LZMA2-архив в LZMA-модуле | собрать архив с `-m0=lzma` или взять `7zsd_All*.sfx` |
| Окно закрылось мгновенно, ничего не видно | нет `pause` в `run.cmd` | оставьте `pause >nul` |
| `demo.exe` не удалился | запуск не с фиксированного диска или файл занят | проверять на локальном диске, закрыть окно |
| Лог пустой | путь без переменных и относительный | используйте `%TEMP%\...` или абсолютный путь |
| Реестр не изменился | нет прав на `HKLM` | демо пишет в `HKCU`; для `HKLM` нужен `MiscFlags=4` |
| «Синтаксическая ошибка в имени файла» | в `InstallPath` попал `\t` (табуляция) | экранируйте: `\\test\\p1` |
| Антивирус блокирует запуск | эвристика на SFX | добавьте папку в исключения на время тестов |

---

## 9. Соответствие версии

- Модуль: `1.9.0.4100`, ветка `develop`.
- Проверено: реестр всех шести типов, `delete`/`deletekey`/`create`,
  `RegistryCleanup`, `RegistryRestore` (снимок и откат), `RegistrySave`,
  `DataDir` (накат и возврат), `Portable` (ожидание, очистка, самоудаление),
  `-RegistryRemove`, `KeepOnError`.
- Архив собран с `-m0=lzma`, чтобы читался любым модулем.
