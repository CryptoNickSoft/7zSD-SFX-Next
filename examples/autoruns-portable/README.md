# Autoruns Portable — пример портативной обёртки на 7zSD-SFX-Mod 1.9.0.4100

Учебный, полностью рабочий пример: Autoruns.exe запускается из SFX-пакета,
принимает лицензию и пишет своё решение в реестр, а обёртка удаляет этот след,
как только программа закрывается.

---

## 1. Задача

Autoruns (Microsoft Sysinternals) при первом запуске показывает лицензию и
после согласия запоминает это в реестре, поэтому второй раз не спрашивает.
Обычному пользователю это удобно, но на чужой машине остаётся «след»: ключ
реджестра с фактом согласия и настройками программы.

Нужно: найти, куда Autoruns пишет, завернуть программу в SFX и удалять запись
при выходе. В результате после закрытия программы на компьютере не остаётся
ни файлов, ни ключей реестра.

---

## 2. Куда пишет Autoruns

Согласие с лицензией Sysinternals хранится в профиле пользователя:

```
HKCU\Software\Sysinternals\Autoruns
    EulaAccepted   REG_DWORD   1
```

В этом же ключе Autoruns держит собственные настройки (фильтры, параметры
показа, последний профиль и т.п.). Официальной документации на раскладку нет;
путь подтверждается открытыми описаниями Sysinternals-инструментов и легко
проверяется скриптом `trace.ps1` (раздел 6).

Других постоянных следов Autoruns не оставляет: это один exe без установщика,
службы и драйвера он не ставит.

---

## 3. Как устроена обёртка

```
autoruns-portable.exe  =  модуль 7zsd_LZMA.sfx  +  autoruns.ini  +  payload.7z
payload.7z             =  Autoruns.exe
```

Конфиг (`autoruns.ini`):

```ini
Title="Autoruns Portable"
GUIMode="2"

InstallPath="%TEMP%\\AutorunsPortable"
Delete="%TEMP%\\AutorunsPortable"

DataDir="Data"
LogFile="AutorunsPortable.log"

; параметры реестра записываются до запуска программы
Registry="HKCU\\Software\\Sysinternals\\Autoruns,EulaAccepted,REG_DWORD,1"

RegistryRestore="HKCU\\Software\\Sysinternals\\Autoruns"
RegistryRestorePersist="1"

RunProgram="Autoruns.exe"
```

Что происходит по шагам:

1. Права администратора не нужны: Autoruns объявлен в манифесте как `asInvoker`,
   пакет работает от обычного пользователя.
2. Архив распаковывается в `%TEMP%\AutorunsPortable`.
3. **До запуска** снимается снимок `HKCU\Software\Sysinternals\Autoruns`:
   сохраняются все ключи и значения, которые там были. Если ключа не было,
   снимок пустой.
4. **До запуска** в реестр пишутся параметры из `Registry=`: `EulaAccepted=1`.
   Autoruns видит согласие и не показывает окно лицензии.
5. Запускается `Autoruns.exe`. Модуль ждёт завершения процесса: без префикса
   `nowait` ожидание включено по умолчанию.
6. Программа закрывается. Модуль возвращает ключ к состоянию из снимка:
   - ключа не было — он **удаляется целиком** (это и есть «удалять при выходе»);
   - ключ был — восстанавливаются прежние значения, чужие не затираются.
7. Временная папка удаляется (`Delete=`).

`RegistryRestorePersist="1"` страхует от падения: снимок лежит в
`Data\settings\restore.reg` и применяется при следующем запуске, даже если
предыдущий сеанс оборвался.

---

## 4. Состав примера

```
examples\autoruns-portable\
  autoruns.ini          рабочий конфиг (без поднятия прав, реальный Autoruns.exe)
  autoruns-stub.ini     конфиг для теста (без поднятия прав, тот же реестр)
  build.ps1             сборка пакета
  test.ps1              сквозной тест на заглушке
  trace.ps1             чем искать, куда пишет программа
  stub\
    autoruns_stub.c     заглушка: лицензия, запись в тот же ключ, ожидание
  payload\
    README.txt          откуда взять Autoruns.exe
    Autoruns.exe        сюда кладёт пользователь (в git не попадает)
  Data\                 состояние рядом с exe (снимок реестра при падении)
  remove-autoruns-key.reg   удалить ключ целиком (reg import)
  remove-eula-value.reg     удалить только значение EulaAccepted
  .gitignore
  README.md
```

---

## 5. Сборка и запуск

### 5.1. Настоящий Autoruns

1. Скачайте Autoruns с сайта Microsoft:
   <https://learn.microsoft.com/en-us/sysinternals/downloads/autoruns>.
2. Распакуйте архив и положите `Autoruns.exe` в `payload\`.
3. Соберите пакет:

```powershell
cd examples\autoruns-portable
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

Короче: `.\build.ps1 -Download` — скрипт сам скачает официальный архив
Microsoft Sysinternals и положит `Autoruns.exe` в `payload\`.

4. Положите `autoruns-portable.exe` рядом с папкой `Data` (папка входит в
   пакет) и запустите. Примите лицензию, закройте Autoruns — ключ исчезнет.

Другой модуль:

```powershell
.\build.ps1 -Module "..\..\output\7zsd_All_x64.sfx"
```

### 5.2. Тест на заглушке (без Autoruns)

```powershell
powershell -ExecutionPolicy Bypass -File .\test.ps1 `
  -VcVars "C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
```

Тест собирает `autoruns-portable-TEST-STUB.exe` из `stub\autoruns_stub.c`,
запускает его дважды и проверяет:

Это **не Autoruns**: пакет с суффиксом `TEST-STUB` показывает собственную
заглушку лицензии и Autoruns.exe не запускает. Он нужен только для
автоматической проверки обёртки. Рабочий пакет — `autoruns-portable.exe`
(собирается без `-Stub`).

- заглушка записала ключ (маркер в `%TEMP%`);
- после выхода ключ отсутствует;
- в логе есть `[registry-restore] restored`;
- повторный запуск снова видит чистый реестр.

Ожидаемый вывод:

```
== run 1: EULA accepted, registry written ==
  PASS: wrapper exit code 0
  PASS: stub wrote the registry (marker present)
  PASS: registry key removed after exit
  PASS: log shows snapshot restore
== run 2: clean start, EULA written and deleted again ==
  PASS: stub wrote the registry again
  PASS: registry key removed after the second exit
== result: PASS ==
```

Заглушка повторяет поведение Autoruns в главном: показывает лицензию, пишет
`EulaAccepted=1` в тот же ключ, при повторном запуске не спрашивает. Текст
лицензии в заглушке — собственный, это не копия лицензии Sysinternals.

Для теста нужен MSVC (x86). `-VcVars` можно не указывать, если
`C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat` существует.

---

## 6. Как самостоятельно проверить, куда пишет программа

```powershell
powershell -ExecutionPolicy Bypass -File .\trace.ps1
```

Скрипт снимает `HKCU\Software\Sysinternals` до запуска, ждёт 10 минут, затем
снимает после и печатает добавленные и удалённые строки. Запустите Autoruns
в это время и закройте его.

То же вручную:

```powershell
reg export HKCU\Software\Sysinternals before.reg
# ... запустить Autoruns, принять лицензию, закрыть ...
reg export HKCU\Software\Sysinternals after.reg
fc before.reg after.reg
```

Альтернатива — Process Monitor: фильтр `Operation is RegSetValue` и
`Path contains Sysinternals`.

---

## 7. Проверка результата

После выхода из программы:

```powershell
Test-Path HKCU:\Software\Sysinternals\Autoruns      # False
Test-Path "$env:TEMP\AutorunsPortable"              # False — папка удалена
Get-Content ".\AutorunsPortable.log" -Tail 20
```

В логе одного удачного запуска:

```
[extract] OK
[registry-restore] captured 0 keys
[run] executing batch
[data] saved back
[registry-restore] restored
[done] OK
```

Проверено на настоящем Autoruns 14.3: `EulaAccepted=1` записывается до
запуска (в логе `[registry] ok` идёт перед `[run]`), Autoruns стартует сразу
без окна лицензии; после закрытия ключ удаляется, временная папка исчезает,
обёртка завершается.

Если ключ уже был до запуска (вы принимали лицензию раньше), после выхода он
останется с прежними значениями — обёртка не ломает существующее состояние.
Чтобы гарантировать «чисто», запускайте на машине, где согласие ещё не
принималось, либо предварительно удалите ключ.

---

### 7.1. Ручное удаление записи

Если нужно убрать след без запуска пакета, в папке примера лежат два reg-файла:

```powershell
reg import remove-autoruns-key.reg     # удалить ключ целиком
reg import remove-eula-value.reg       # удалить только значение EulaAccepted
```

Первый повторяет то, что делает обёртка при выходе (ключ отсутствовал до
запуска). Второй оставляет остальные настройки Autoruns в ключе.

## 8. Ограничения и предостережения

- **Autoruns не распространяется вместе с примером.** Sysinternals разрешает
  свободное использование, но не переупаковку в сторонний продукт. Скачивайте
  официальный файл с сайта Microsoft.
- Права администратора не нужны: Autoruns объявлен в манифесте как `asInvoker`,
  пакет запускается от обычного пользователя.
  Для теста на заглушке поднятие прав отключено (`autoruns-stub.ini`).
- Модуль ждёт процесс Autoruns. Если Autoruns запустит дочерний процесс и
  закроется раньше него, обёртка снимет снимок реестра до завершения дочернего
  процесса. Для Autoruns это не характерно.
- `RegistryRestore` восстанавливает только указанный ключ. Если программа
  пишет ещё куда-то, добавьте вторую строку `RegistryRestore=` или
  `RegistryCleanup=` для этого места.
- При аварийном завершении снимок остаётся в `Data\settings\restore.reg` и
  применяется при следующем запуске.
- Не запускайте тест на рабочей машине, если в `HKCU\Software\Sysinternals\Autoruns`
  лежит нужное вам состояние: `test.ps1` делает резервную копию и возвращает её,
  но лучше проверить на чистом профиле.

---

## 9. Частые проблемы

| Симптом | Причина | Решение |
|---|---|---|
| «7-Zip: Метод не поддерживается» | LZMA2-архив в LZMA-модуле | архив собран с `-m0=lzma`; либо взять `7zsd_All*.sfx` |
| Autoruns не стартует, ошибка доступа | антивирус или папка с ограниченными правами | проверьте антивирус, запускайте пакет из пользовательской папки |
| Окно лицензии не появляется | так и задумано: `Registry=` пишет `EulaAccepted=1` до запуска | ничего делать не нужно |
| Пакет отработал за секунду, окно Autoruns не появилось | уже запущен другой Autoruns или его заблокировал антивирус | закройте работающий Autoruns, проверьте `AutorunsPortable.log` рядом с exe, добавьте исключение в антивирусе |
| Ключ остался после выхода | `RegistryRestore` не указан или указывает не тот ключ | сверить путь, посмотреть лог `[registry-restore]` |
| `[run] ... Отказано в доступе` при префиксе `waitall:` | в этой сборке префикс ломает запуск | не использовать `waitall:`: модуль и так ждёт процесс |
| Пустой лог | относительный путь не разрешился или нет прав на папку | лог пишется рядом с exe; проверьте `LogFile="AutorunsPortable.log"` и права на папку |
| Заглушка не пишет маркер | `AUTORUNS_STUB_MARKER` не дошёл до процесса | тест задаёт переменную сам |

---

## 10. Соответствие версии

- Модуль: 7zSD-SFX-Mod `1.9.0.4100`.
- Проверено на заглушке: ожидание процесса, снимок и откат
  `HKCU\Software\Sysinternals\Autoruns`, удаление ключа при отсутствии в снимке,
  удаление временной папки, журнал, два последовательных запуска.
- Проверено на настоящем Autoruns 14.3 (32-битный Autoruns.exe из официального
  архива Microsoft): запуск из временной папки, предварительная запись
  `EulaAccepted=1` до запуска (окно лицензии не появляется), удаление ключа и
  временной папки после закрытия программы.
