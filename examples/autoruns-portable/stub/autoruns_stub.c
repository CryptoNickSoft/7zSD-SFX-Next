/*
 * Autoruns stub for the portable-wrapper example.
 *
 * Emulates the behaviour we care about in Autoruns:
 *   - on the first run it shows a licence prompt;
 *   - accepting the prompt writes EulaAccepted=1 under
 *     HKCU\Software\Sysinternals\Autoruns;
 *   - later runs do not ask again;
 *   - the tool keeps its own settings in the same key.
 *
 * Build (x86, no CRT dependency issues): cl /MT autoruns_stub.c
 *
 * Environment:
 *   AUTORUNS_STUB_AUTO=1 - accept the licence without a dialog and exit
 *                          after a short pause (used by test.ps1).
 */

#include <windows.h>

static const WCHAR kKey[] = L"Software\\Sysinternals\\Autoruns";
static const WCHAR kMarker[] = L"autoruns-stub-wrote.txt";

static void WriteMarker(void)
{
    WCHAR path[MAX_PATH];
    DWORD n;

    /* The SFX engine redirects TEMP to the extraction folder, so the test
       passes an absolute marker path instead. */
    n = GetEnvironmentVariableW(L"AUTORUNS_STUB_MARKER", path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
    {
        n = GetEnvironmentVariableW(L"TEMP", path, MAX_PATH);
        if (n == 0 || n >= MAX_PATH)
            return;
        if (path[n - 1] != L'\\')
            wcscat_s(path, MAX_PATH, L"\\");
        wcscat_s(path, MAX_PATH, kMarker);
    }

    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        WriteFile(h, "1", 1, &written, NULL);
        CloseHandle(h);
    }
}

static BOOL IsAccepted(void)
{
    HKEY key = NULL;
    DWORD value = 0, size = sizeof(value), type = 0;
    BOOL accepted = FALSE;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, kKey, 0, KEY_READ, &key) == ERROR_SUCCESS)
    {
        if (RegQueryValueExW(key, L"EulaAccepted", NULL, &type,
                             (BYTE *)&value, &size) == ERROR_SUCCESS &&
            type == REG_DWORD && value == 1)
            accepted = TRUE;
        RegCloseKey(key);
    }
    return accepted;
}

static void Accept(void)
{
    HKEY key = NULL;
    DWORD value = 1;
    WCHAR profile[] = L"portable";

    if (RegCreateKeyExW(HKEY_CURRENT_USER, kKey, 0, NULL, 0, KEY_WRITE,
                        NULL, &key, NULL) != ERROR_SUCCESS)
        return;

    RegSetValueExW(key, L"EulaAccepted", 0, REG_DWORD,
                   (const BYTE *)&value, sizeof(value));
    RegSetValueExW(key, L"LastProfile", 0, REG_SZ,
                   (const BYTE *)profile, (DWORD)(wcslen(profile) + 1) * sizeof(WCHAR));
    RegCloseKey(key);
    WriteMarker();
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev, LPWSTR cmdline, int show)
{
    WCHAR autoRun[8];
    BOOL automatic = GetEnvironmentVariableW(L"AUTORUNS_STUB_AUTO", autoRun, 8) > 0;

    (void)instance; (void)prev; (void)cmdline; (void)show;

    if (!IsAccepted())
    {
        if (!automatic)
        {
            int answer = MessageBoxW(
                NULL,
                L"ТЕСТОВАЯ ЗАГЛУШКА (не Autoruns).\n\n"
                L"Это не лицензия Sysinternals и не Autoruns.\n"
                L"Заглушка изображает поведение программы: принятие лицензии\n"
                L"записывает EulaAccepted=1 в HKCU\\Software\\Sysinternals\\Autoruns,\n"
                L"а обёртка удаляет эту запись после выхода.\n\n"
                L"Согласиться (записать ключ)?",
                L"Autoruns TEST STUB — заглушка", MB_YESNO | MB_ICONWARNING);
            if (answer != IDYES)
                return 2;
        }
        Accept();
    }

    if (automatic)
    {
        Sleep(1500);
        return 0;
    }

    MessageBoxW(NULL,
                L"ТЕСТОВАЯ ЗАГЛУШКА (не Autoruns).\n\n"
                L"Autoruns.exe здесь не запускается: это подмена для проверки\n"
                L"обёртки. После закрытия окна обёртка удалит ключ,\n"
                L"который заглушка записала в реестр.",
                L"Autoruns TEST STUB — заглушка", MB_OK | MB_ICONINFORMATION);
    return 0;
}
