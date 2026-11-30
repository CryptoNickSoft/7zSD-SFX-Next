hhc.exe — компилятор справки Microsoft HTML Help Workshop
========================================================

Зачем эта папка
  Скрипты help\build_chm2.ps1, help\build_chm2_cont.ps1 и help\build_chm_en.ps1
  собирают CHM через hhc.exe. По умолчанию используется установленный HTML Help
  Workshop; копия в этой папке не обязательна и сейчас отсутствует.

Если Workshop не установлен
  Положите hhc.exe сюда (help\tools\hhc.exe): копия в проекте имеет приоритет,
  и сборка справки перестанет зависеть от системы — вместе с папкой проекта
  переносится и компилятор. Файл 32-битный (HTML Help 4.74.8702), ему нужна
  hha.dll из Windows (C:\Windows\SysWOW64\hha.dll).

Порядок поиска (tools\sfx-common.ps1, функция Get-SfxHhcPath)
  1. переменная окружения HHC — полный путь к hhc.exe
  2. hhc.exe в PATH
  3. help\tools\hhc.exe — необязательная локальная копия
  4. %ProgramFiles%\HTML Help Workshop\hhc.exe
     и %ProgramFiles(x86)%\HTML Help Workshop\hhc.exe
     (второй путь находится и через %SystemDrive%, если переменная
      ProgramFiles(x86) не определена)
  5. %TEMP%\gigatool\htmlhelp_extract\hhc.exe — прежний путь автора

Лицензия
  hhc.exe — компонент Microsoft HTML Help Workshop. В его EULA как
  Redistributable Code обозначен только hhupd.exe, поэтому в поставки
  (dist_loader_en\, dist_loader_ru\ и их архивы) утилита не включается.
