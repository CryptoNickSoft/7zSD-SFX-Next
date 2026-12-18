#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define ID_EDIT 101
#define ID_ABOUT 201
#define ID_EXIT 202

static HWND g_hEdit = NULL;

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg)
	{
	case WM_CREATE:
		g_hEdit = ::CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
				ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | ES_LEFT,
				12, 12, 600, 360, hwnd, (HMENU)ID_EDIT, NULL, NULL);
		::SendMessageW(g_hEdit, WM_SETFONT, (WPARAM)::GetStockObject(DEFAULT_GUI_FONT), TRUE);
		::SetWindowTextW(g_hEdit,
				L"Aurora Notes\r\n\r\n"
				L"Здесь можно вести заметки, планы и списки задач.\r\n"
				L"Это небольшое демонстрационное приложение для примера установщика.\r\n");
		return 0;
	case WM_SIZE:
		if (g_hEdit != NULL)
			::MoveWindow(g_hEdit, 12, 12, LOWORD(lp) - 24, HIWORD(lp) - 24, TRUE);
		return 0;
	case WM_COMMAND:
		if (LOWORD(wp) == ID_ABOUT)
			::MessageBoxW(hwnd,
					L"Aurora Notes 1.0\r\n\r\nПростой блокнот для заметок и списков задач.",
					L"О программе", MB_OK | MB_ICONINFORMATION);
		else if (LOWORD(wp) == ID_EXIT)
			::DestroyWindow(hwnd);
		return 0;
	case WM_DESTROY:
		::PostQuitMessage(0);
		return 0;
	}
	return ::DefWindowProcW(hwnd, msg, wp, lp);
}

extern "C" int WINAPI WinMainCRTStartup(void)
{
	HINSTANCE hInst = ::GetModuleHandleW(NULL);
	WNDCLASSEXW wc;
	wc.cbSize = sizeof(wc);
	wc.style = 0;
	wc.lpfnWndProc = WndProc;
	wc.cbClsExtra = 0;
	wc.cbWndExtra = 0;
	wc.hInstance = hInst;
	wc.hIcon = ::LoadIconW(hInst, MAKEINTRESOURCEW(1));
	wc.hCursor = ::LoadCursorW(NULL, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
	wc.lpszMenuName = NULL;
	wc.lpszClassName = L"AuroraNotesWindow";
	wc.hIconSm = wc.hIcon;
	::RegisterClassExW(&wc);

	HMENU hMenu = ::CreateMenu();
	HMENU hFile = ::CreatePopupMenu();
	::AppendMenuW(hFile, MF_STRING, ID_ABOUT, L"О программе");
	::AppendMenuW(hFile, MF_SEPARATOR, 0, NULL);
	::AppendMenuW(hFile, MF_STRING, ID_EXIT, L"Выход");
	::AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hFile, L"Файл");

	int w = 680, h = 460;
	int sw = ::GetSystemMetrics(SM_CXSCREEN);
	int sh = ::GetSystemMetrics(SM_CYSCREEN);
	HWND hwnd = ::CreateWindowExW(0, L"AuroraNotesWindow",
			L"Aurora Notes — заметки и списки задач",
			WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
			(sw - w) / 2, (sh - h) / 2, w, h,
			NULL, hMenu, hInst, NULL);
	if (hwnd == NULL)
		return 1;
	::ShowWindow(hwnd, SW_SHOWDEFAULT);
	::UpdateWindow(hwnd);

	MSG msg;
	while (::GetMessageW(&msg, NULL, 0, 0) > 0)
	{
		::TranslateMessage(&msg);
		::DispatchMessageW(&msg);
	}
	::ExitProcess((UINT)msg.wParam);
	return 0;
}
