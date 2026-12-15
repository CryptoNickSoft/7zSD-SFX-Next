Place Autoruns.exe here.

Autoruns is a Microsoft Sysinternals tool and is NOT redistributed with this
example. Download the official zip from Microsoft:

  https://learn.microsoft.com/en-us/sysinternals/downloads/autoruns

Unpack it and copy Autoruns.exe into this folder. Autoruns64.exe is not used:
the package is built for the 32-bit Autoruns.exe so one file runs on both
x86 and x64 Windows.

Then build the package:

  powershell -ExecutionPolicy Bypass -File ..\build.ps1
