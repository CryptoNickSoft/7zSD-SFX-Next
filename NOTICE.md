# Сторонние компоненты и лицензии

## 7-Zip SDK

Каталог `7-Zip/` — исходники 7-Zip, © 1999–2026 Igor Pavlov.

Лицензии по файлам:

- GNU LGPL 2.1+ — основная часть;
- BSD 3-clause — `CPP/7zip/Compress/LzfseDecoder.cpp`, `C/ZstdDec.c`;
- BSD 2-clause — `C/Xxh64.c`;
- GNU LGPL с ограничением unRAR — `CPP/7zip/Compress/Rar*`;
- отдельные файлы — public domain, если это указано в самом файле.

Полные тексты: `7-Zip/DOC/License.txt`, `7-Zip/DOC/copying.txt`,
`7-Zip/DOC/unRarLicense.txt`.

## Модуль 7zSfxMod

Исходники в `7zSfxMod/sources/` — модифицированная версия модуля 7zSFX
(© Oleg N. Scherbakov). Распространяются на условиях GNU LGPL, как и ядро
7-Zip, если в конкретном файле не указано иное. См. `LICENSE.md`.

## Инструменты сборки и тестов (в репозиторий не входят)

- Visual Studio Build Tools (MSVC, `nmake`) — компиляция модулей;
- 7-Zip (`7z.exe`) — упаковка архивов и часть тестов;
- HTML Help Workshop (`hhc.exe`) — сборка CHM.
