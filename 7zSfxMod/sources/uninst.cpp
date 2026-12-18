/*---------------------------------------------------------------------------*/
/* uninst.exe: small uninstaller for the 7zSFX dialog modules.
 *
 * The module writes uninstall.ini next to this program and extracts it only
 * when Uninstall="1" is set. The manifest lists exactly what the install
 * created: the install folder, the registry keys and values, the portable
 * DataDir and the processes that must be closed first.
 *
 *   [uninstall]
 *   InstallDir=C:\Program Files\My App
 *   DataDir=C:\Program Files\My App\Data
 *   KeepData=0
 *   Process=App.exe;AppUpdater.exe
 *   Registry1=HKCU\Software\Vendor\App
 *   Value1=HKCU\Software\Vendor\App|FirstRun
 *
 * Modes:
 *   uninst.exe                       - normal uninstall
 *   uninst.exe /keepdata             - keep DataDir
 *   uninst.exe /silent               - no final message
 *   uninst.exe /cleanup <pid> <exe> <dir> - internal: wait for the parent,
 *                                      remove the folder and the copy itself
 *
 * Built without the C runtime (see build_uninst.cmd), so the binary stays
 * a few kilobytes: no CRT, no STL, no C++ exceptions.
 */
/*---------------------------------------------------------------------------*/
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include "resource.h"

#define U_MAX_ITEMS	64
#define U_LEN		300
#define U_PATH		( MAX_PATH * 2 )

static WCHAR	g_szSelf[ U_PATH ];
static WCHAR	g_szDir[ U_PATH ];
static int		g_nErrors;
static BOOL		g_fSilent;
static BOOL		g_fAdminInstall = FALSE;

static WCHAR	g_Keys[ U_MAX_ITEMS ][ U_LEN ];
static int		g_nKeys;
static WCHAR	g_Values[ U_MAX_ITEMS ][ U_LEN ];
static int		g_nValues;

/*---------------------------------------------------------------------------*/
/* tiny replacements: the CRT is not linked at all */
/*---------------------------------------------------------------------------*/
#pragma function( memset, memcpy )

extern "C" void * __cdecl memset( void * dst, int c, size_t size )
{
	unsigned char * p = (unsigned char *)dst;
	while( size-- )
		*p++ = (unsigned char)c;
	return dst;
}

extern "C" void * __cdecl memcpy( void * dst, const void * src, size_t size )
{
	unsigned char * d = (unsigned char *)dst;
	const unsigned char * s = (const unsigned char *)src;
	while( size-- )
		*d++ = *s++;
	return dst;
}

static int SfxStrLen( LPCWSTR s )
{
	int n = 0;
	while( s[ n ] != L'\0' )
		n++;
	return n;
}

static WCHAR SfxUpper( WCHAR c )
{
	return ( c >= L'a' && c <= L'z' ) ? (WCHAR)( c - L'a' + L'A' ) : c;
}

static BOOL SfxEqI( LPCWSTR a, LPCWSTR b )
{
	while( *a != L'\0' && *b != L'\0' )
	{
		if( SfxUpper( *a ) != SfxUpper( *b ) )
			return FALSE;
		a++;
		b++;
	}
	return ( *a == L'\0' && *b == L'\0' ) ? TRUE : FALSE;
}

static BOOL SfxStartsI( LPCWSTR s, LPCWSTR prefix )
{
	while( *prefix != L'\0' )
	{
		if( SfxUpper( *s ) != SfxUpper( *prefix ) )
			return FALSE;
		s++;
		prefix++;
	}
	return TRUE;
}

static void SfxCopy( WCHAR * dst, int cap, LPCWSTR src )
{
	int i = 0;
	if( cap <= 0 )
		return;
	while( src[ i ] != L'\0' && i < cap - 1 )
	{
		dst[ i ] = src[ i ];
		i++;
	}
	dst[ i ] = L'\0';
}

static void SfxAppend( WCHAR * dst, int cap, LPCWSTR src )
{
	int n = SfxStrLen( dst );
	SfxCopy( dst + n, cap - n, src );
}

static void SfxTrim( WCHAR * s )
{
	int n = SfxStrLen( s );
	int start = 0;
	while( start < n && ( s[ start ] == L' ' || s[ start ] == L'\t' ||
			s[ start ] == L'\r' || s[ start ] == L'\n' ) )
		start++;
	while( n > start && ( s[ n - 1 ] == L' ' || s[ n - 1 ] == L'\t' ||
			s[ n - 1 ] == L'\r' || s[ n - 1 ] == L'\n' ) )
		n--;
	if( start > 0 )
	{
		int i = 0;
		while( start < n )
			s[ i++ ] = s[ start++ ];
		s[ i ] = L'\0';
	}
	else
		s[ n ] = L'\0';
}

static BOOL SfxIsRussian()
{
	return ( PRIMARYLANGID( ::GetUserDefaultUILanguage() ) == LANG_RUSSIAN ) ? TRUE : FALSE;
}

static BOOL SfxIsElevated()
{
	HANDLE hToken = NULL;
	TOKEN_ELEVATION te;
	DWORD cb = sizeof( te );
	BOOL ok = FALSE;
	if( ::OpenProcessToken( ::GetCurrentProcess(), TOKEN_QUERY, &hToken ) != FALSE )
	{
		if( ::GetTokenInformation( hToken, TokenElevation, &te, cb, &cb ) != FALSE )
			ok = ( te.TokenIsElevated != 0 ) ? TRUE : FALSE;
		::CloseHandle( hToken );
	}
	return ok;
}

static BOOL SfxRelaunchElevated()
{
	LPCWSTR p = ::GetCommandLineW();
	if( *p == L'"' )
	{
		p++;
		while( *p != L'\0' && *p != L'"' )
			p++;
		if( *p == L'"' )
			p++;
	}
	else
	{
		while( *p != L'\0' && *p != L' ' && *p != L'\t' )
			p++;
	}
	while( *p == L' ' || *p == L'\t' )
		p++;
	SHELLEXECUTEINFOW sei;
	memset( &sei, 0, sizeof( sei ) );
	sei.cbSize = sizeof( sei );
	sei.fMask = SEE_MASK_NOCLOSEPROCESS;
	sei.lpVerb = L"runas";
	sei.lpFile = g_szSelf;
	sei.lpParameters = ( *p != L'\0' ) ? p : NULL;
	sei.nShow = SW_SHOWNORMAL;
	if( ::ShellExecuteExW( &sei ) == FALSE )
		return FALSE;
	if( sei.hProcess != NULL )
		::CloseHandle( sei.hProcess );
	return TRUE;
}

/*---------------------------------------------------------------------------*/
/* progress window                                                            */
/*---------------------------------------------------------------------------*/
#define U_UI_CLASS		L"SfxUninstWnd"
#define U_ICON_QUESTION	0
#define U_ICON_OK		1
#define U_ICON_ERROR	2
#define U_MODE_CONFIRM	1
#define U_MODE_PROGRESS	2
#define U_MODE_MESSAGE	3

static HWND		g_hUiWnd = NULL;
static int		g_nUiMode = U_MODE_PROGRESS;
static int		g_nUiIcon = U_ICON_QUESTION;
static BOOL		g_fUiTwo = FALSE;
static BOOL		g_fUiResult = FALSE;
static BOOL		g_fUiDark = FALSE;
static WCHAR	g_szUiText[ 1024 ];
static WCHAR	g_szBtn1[ 64 ];
static WCHAR	g_szBtn2[ 32 ];
static int		g_nUiTimerLeft = 0;
static int		g_nCloseTimeout = 0;

static int		g_nProgressTotal = 0;
static int		g_nProgressDone = 0;
static DWORD	g_dwLastProgUpdate = 0;
static WCHAR	g_progTitleBase[ 160 ];
static WCHAR	g_progAction[ 160 ];
static WCHAR	g_progCurItem[ U_PATH ];
static WCHAR	g_progLine[ 512 ];

static BOOL SfxProgIsDark()
{
	HKEY hKey = NULL;
	DWORD dwValue = 1, dwSize = sizeof( dwValue ), dwType = 0;
	BOOL dark = FALSE;
	if( ::RegOpenKeyExW( HKEY_CURRENT_USER,
			L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
			0, KEY_READ, &hKey ) == ERROR_SUCCESS )
	{
		if( ::RegQueryValueExW( hKey, L"AppsUseLightTheme", NULL, &dwType,
				(BYTE *)&dwValue, &dwSize ) == ERROR_SUCCESS && dwType == REG_DWORD )
			dark = ( dwValue == 0 ) ? TRUE : FALSE;
		::RegCloseKey( hKey );
	}
	return dark;
}

static void SfxProgApplyDarkTitle( HWND hwnd )
{
	if( g_fUiDark == FALSE )
		return;
	HMODULE hDwm = ::LoadLibraryW( L"dwmapi.dll" );
	if( hDwm == NULL )
		return;
	typedef HRESULT (WINAPI * SfxDwmSetAttrProc)( HWND, DWORD, LPCVOID, DWORD );
	SfxDwmSetAttrProc pfn = (SfxDwmSetAttrProc)::GetProcAddress( hDwm, "DwmSetWindowAttribute" );
	if( pfn != NULL )
	{
		BOOL v = TRUE;
		if( FAILED( pfn( hwnd, 20, &v, sizeof( v ) ) ) )
			pfn( hwnd, 19, &v, sizeof( v ) );
	}
	::FreeLibrary( hDwm );
}

static int SfxUiTextHeight( LPCWSTR text, int width )
{
	int nHeight = 0;
	HDC hdc = ::GetDC( NULL );
	if( hdc != NULL )
	{
		HFONT hFont = (HFONT)::GetStockObject( DEFAULT_GUI_FONT );
		HGDIOBJ hOld = NULL;
		if( hFont != NULL )
			hOld = ::SelectObject( hdc, hFont );
		RECT rc;
		rc.left = 0;
		rc.top = 0;
		rc.right = width;
		rc.bottom = 0;
		::DrawTextW( hdc, text, -1, &rc, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL );
		nHeight = rc.bottom;
		if( hOld != NULL )
			::SelectObject( hdc, hOld );
		::ReleaseDC( NULL, hdc );
	}
	return nHeight;
}

static void SfxUiDrawButton( HDC hdc, const RECT * rc, LPCWSTR text, BOOL primary )
{
	COLORREF crBg, crText, crBorder;
	if( g_fUiDark != FALSE )
	{
		if( primary != FALSE )
		{
			crBg = RGB( 96, 205, 255 );
			crText = RGB( 16, 16, 16 );
			crBorder = crBg;
		}
		else
		{
			crBg = RGB( 51, 51, 51 );
			crText = RGB( 240, 240, 240 );
			crBorder = RGB( 85, 85, 85 );
		}
	}
	else
	{
		if( primary != FALSE )
		{
			crBg = RGB( 0, 120, 215 );
			crText = RGB( 255, 255, 255 );
			crBorder = crBg;
		}
		else
		{
			crBg = RGB( 243, 243, 243 );
			crText = RGB( 26, 26, 26 );
			crBorder = RGB( 160, 160, 160 );
		}
	}
	HBRUSH hbr = ::CreateSolidBrush( crBg );
	HPEN hpen = ::CreatePen( PS_SOLID, 1, crBorder );
	HGDIOBJ hOldBrush = ::SelectObject( hdc, hbr );
	HGDIOBJ hOldPen = ::SelectObject( hdc, hpen );
	::RoundRect( hdc, rc->left, rc->top, rc->right, rc->bottom, 8, 8 );
	::SelectObject( hdc, hOldPen );
	::SelectObject( hdc, hOldBrush );
	::DeleteObject( hpen );
	::DeleteObject( hbr );
	HFONT hFont = (HFONT)::GetStockObject( DEFAULT_GUI_FONT );
	HGDIOBJ hOldFont = NULL;
	if( hFont != NULL )
		hOldFont = ::SelectObject( hdc, hFont );
	::SetBkMode( hdc, TRANSPARENT );
	::SetTextColor( hdc, crText );
	RECT rt = *rc;
	::DrawTextW( hdc, text, -1, &rt, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX );
	if( hOldFont != NULL )
		::SelectObject( hdc, hOldFont );
}

static void SfxUiDrawIcon( HDC hdc, int x, int y, int d, int kind )
{
	SHSTOCKICONID siid = SIID_HELP;
	if( kind == U_ICON_OK )
		siid = SIID_INFO;
	else if( kind == U_ICON_ERROR )
		siid = SIID_ERROR;
	SHSTOCKICONINFO sii;
	memset( &sii, 0, sizeof( sii ) );
	sii.cbSize = sizeof( sii );
	if( ::SHGetStockIconInfo( siid, SHGSI_ICON | SHGSI_LARGEICON, &sii ) == S_OK &&
			sii.hIcon != NULL )
	{
		::DrawIconEx( hdc, x, y, sii.hIcon, d, d, 0, NULL, DI_NORMAL );
		::DestroyIcon( sii.hIcon );
		return;
	}
	LPCWSTR res = IDI_QUESTION;
	if( kind == U_ICON_OK )
		res = IDI_INFORMATION;
	else if( kind == U_ICON_ERROR )
		res = IDI_ERROR;
	HICON hIcon = (HICON)::LoadIconW( NULL, res );
	if( hIcon != NULL )
		::DrawIconEx( hdc, x, y, hIcon, d, d, 0, NULL, DI_NORMAL );
}

static void SfxUiPaintMessage( HWND hwnd, HDC hdc )
{
	RECT rc;
	::GetClientRect( hwnd, &rc );
	int w = rc.right - rc.left;
	int h = rc.bottom - rc.top;
	COLORREF crBg = g_fUiDark ? RGB( 32, 32, 32 ) : ::GetSysColor( COLOR_WINDOW );
	COLORREF crText = g_fUiDark ? RGB( 240, 240, 240 ) : ::GetSysColor( COLOR_WINDOWTEXT );
	HBRUSH hbrBg = ::CreateSolidBrush( crBg );
	::FillRect( hdc, &rc, hbrBg );
	::DeleteObject( hbrBg );

	int pad = 16;
	int iconD = 32;
	SfxUiDrawIcon( hdc, pad, 18, iconD, g_nUiIcon );

	int btnH = 30;
	int btnY = h - pad - btnH;
	RECT b1, b2;
	b1.top = btnY;
	b1.bottom = btnY + btnH;
	if( g_fUiTwo != FALSE )
	{
		b2.right = w - pad;
		b2.left = b2.right - 100;
		b2.top = btnY;
		b2.bottom = btnY + btnH;
		b1.right = b2.left - 8;
		b1.left = b1.right - 104;
		SfxUiDrawButton( hdc, &b2, g_szBtn2, FALSE );
	}
	else
	{
		b1.right = w - pad;
		b1.left = b1.right - 132;
	}
	SfxUiDrawButton( hdc, &b1, g_szBtn1, TRUE );

	HFONT hFont = (HFONT)::GetStockObject( DEFAULT_GUI_FONT );
	HGDIOBJ hOldFont = NULL;
	if( hFont != NULL )
		hOldFont = ::SelectObject( hdc, hFont );
	::SetBkMode( hdc, TRANSPARENT );
	::SetTextColor( hdc, crText );
	RECT tr;
	tr.left = pad + iconD + 12;
	tr.right = w - pad;
	tr.top = 18;
	tr.bottom = btnY - 10;
	::DrawTextW( hdc, g_szUiText, -1, &tr,
			DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL );
	if( hOldFont != NULL )
		::SelectObject( hdc, hOldFont );
}

static void SfxProgPaint( HWND hwnd, HDC hdc )
{
	RECT rc;
	::GetClientRect( hwnd, &rc );
	int w = rc.right - rc.left;
	int h = rc.bottom - rc.top;

	COLORREF crBg = g_fUiDark ? RGB( 32, 32, 32 ) : ::GetSysColor( COLOR_WINDOW );
	COLORREF crText = g_fUiDark ? RGB( 240, 240, 240 ) : ::GetSysColor( COLOR_WINDOWTEXT );
	COLORREF crTrack = g_fUiDark ? RGB( 58, 58, 58 ) : RGB( 224, 224, 224 );
	COLORREF crFill = g_fUiDark ? RGB( 96, 205, 255 ) : ::GetSysColor( COLOR_HIGHLIGHT );

	HBRUSH hbrBg = ::CreateSolidBrush( crBg );
	::FillRect( hdc, &rc, hbrBg );
	::DeleteObject( hbrBg );

	int total = g_nProgressTotal > 0 ? g_nProgressTotal : 1;
	int done = g_nProgressDone;
	if( done < 0 ) done = 0;
	if( done > total ) done = total;
	int percent = ( done * 100 ) / total;

	int padX = 16;
	int nTop = 14;
	HFONT hFont = (HFONT)::GetStockObject( DEFAULT_GUI_FONT );
	HGDIOBJ hOldFont = NULL;
	if( hFont != NULL )
		hOldFont = ::SelectObject( hdc, hFont );
	::SetBkMode( hdc, TRANSPARENT );
	::SetTextColor( hdc, crText );

	WCHAR szPct[ 16 ];
	wsprintfW( szPct, L"%d%%", percent );
	RECT rcText = rc;
	rcText.left = padX;
	rcText.right = w - padX - 52;
	rcText.top = nTop;
	rcText.bottom = nTop + 22;
	::DrawTextW( hdc, g_progLine, -1, &rcText,
			DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX );
	RECT rcPct = rc;
	rcPct.right = w - padX;
	rcPct.left = rcPct.right - 46;
	rcPct.top = nTop;
	rcPct.bottom = nTop + 22;
	::DrawTextW( hdc, szPct, -1, &rcPct,
			DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX );

	int barH = 14;
	int barY = h - 16 - barH;
	RECT rcBar;
	rcBar.left = padX;
	rcBar.right = w - padX;
	rcBar.top = barY;
	rcBar.bottom = barY + barH;

	HBRUSH hbrTrack = ::CreateSolidBrush( crTrack );
	HBRUSH hbrFill = ::CreateSolidBrush( crFill );
	HPEN hpenNull = (HPEN)::GetStockObject( NULL_PEN );
	HGDIOBJ hOldPen = ::SelectObject( hdc, hpenNull );
	HGDIOBJ hOldBrush = ::SelectObject( hdc, hbrTrack );
	int radius = barH / 2;
	::RoundRect( hdc, rcBar.left, rcBar.top, rcBar.right, rcBar.bottom, radius * 2, radius * 2 );
	int fillW = ( w - 2 * padX ) * done / total;
	if( fillW > 0 )
	{
		RECT rcFill = rcBar;
		rcFill.right = rcBar.left + fillW;
		int r = ( rcFill.right - rcFill.left ) / 2;
		if( r > radius ) r = radius;
		::SelectObject( hdc, hbrFill );
		if( r > 0 )
			::RoundRect( hdc, rcFill.left, rcFill.top, rcFill.right, rcFill.bottom, r * 2, r * 2 );
		else
			::FillRect( hdc, &rcFill, hbrFill );
	}
	::SelectObject( hdc, hOldBrush );
	::SelectObject( hdc, hOldPen );
	::DeleteObject( hbrTrack );
	::DeleteObject( hbrFill );
	if( hOldFont != NULL )
		::SelectObject( hdc, hOldFont );
}

static int SfxUiHitButton( HWND hwnd, int x, int y )
{
	if( g_nUiMode == U_MODE_PROGRESS )
		return 0;
	RECT rc;
	::GetClientRect( hwnd, &rc );
	int w = rc.right;
	int h = rc.bottom;
	int btnH = 30;
	int btnY = h - 16 - btnH;
	RECT b1, b2;
	b1.top = btnY;
	b1.bottom = btnY + btnH;
	if( g_fUiTwo != FALSE )
	{
		b2.right = w - 16;
		b2.left = b2.right - 100;
		b2.top = btnY;
		b2.bottom = btnY + btnH;
		b1.right = b2.left - 8;
		b1.left = b1.right - 104;
		if( x >= b2.left && x < b2.right && y >= b2.top && y < b2.bottom )
			return 2;
	}
	else
	{
		b1.right = w - 16;
		b1.left = b1.right - 132;
	}
	if( x >= b1.left && x < b1.right && y >= b1.top && y < b1.bottom )
		return 1;
	return 0;
}

static LRESULT CALLBACK SfxUiWndProc( HWND hwnd, UINT msg, WPARAM wp, LPARAM lp )
{
	if( msg == WM_TIMER && wp == 1 )
	{
		if( g_nUiTimerLeft > 0 )
			g_nUiTimerLeft--;
		if( g_nUiTimerLeft <= 0 )
		{
			g_fUiResult = TRUE;
			::DestroyWindow( hwnd );
		}
		else
		{
			wsprintfW( g_szBtn1, SfxIsRussian() != FALSE ?
					L"Закрыть (%d с)" : L"Close (%d s)", g_nUiTimerLeft );
			::InvalidateRect( hwnd, NULL, FALSE );
		}
		return 0;
	}
	if( msg == WM_CLOSE )
	{
		if( g_nUiMode == U_MODE_PROGRESS )
			return 0;
		g_fUiResult = ( g_nUiMode == U_MODE_CONFIRM ) ? FALSE : TRUE;
		::DestroyWindow( hwnd );
		return 0;
	}
	if( msg == WM_DESTROY )
	{
		if( g_hUiWnd == hwnd )
			g_hUiWnd = NULL;
		return 0;
	}
	if( msg == WM_ERASEBKGND )
		return 1;
	if( msg == WM_PAINT )
	{
		PAINTSTRUCT ps;
		HDC hdc = ::BeginPaint( hwnd, &ps );
		if( hdc != NULL )
		{
			if( g_nUiMode == U_MODE_PROGRESS )
				SfxProgPaint( hwnd, hdc );
			else
				SfxUiPaintMessage( hwnd, hdc );
		}
		::EndPaint( hwnd, &ps );
		return 0;
	}
	if( msg == WM_LBUTTONUP )
	{
		int hit = SfxUiHitButton( hwnd, (short)LOWORD( lp ), (short)HIWORD( lp ) );
		if( hit == 1 )
		{
			g_fUiResult = TRUE;
			::DestroyWindow( hwnd );
		}
		else if( hit == 2 )
		{
			g_fUiResult = FALSE;
			::DestroyWindow( hwnd );
		}
		return 0;
	}
	if( msg == WM_KEYDOWN )
	{
		if( wp == VK_RETURN )
		{
			if( g_nUiMode != U_MODE_PROGRESS )
			{
				g_fUiResult = TRUE;
				::DestroyWindow( hwnd );
			}
		}
		else if( wp == VK_ESCAPE )
		{
			if( g_nUiMode == U_MODE_CONFIRM )
			{
				g_fUiResult = FALSE;
				::DestroyWindow( hwnd );
			}
			else if( g_nUiMode != U_MODE_PROGRESS )
			{
				g_fUiResult = TRUE;
				::DestroyWindow( hwnd );
			}
		}
		return 0;
	}
	return ::DefWindowProcW( hwnd, msg, wp, lp );
}

static HWND SfxUiCreateWindow( LPCWSTR title, int clientW, int clientH )
{
	WNDCLASSEXW wc;
	memset( &wc, 0, sizeof( wc ) );
	wc.cbSize = sizeof( wc );
	wc.lpfnWndProc = SfxUiWndProc;
	wc.hInstance = ::GetModuleHandleW( NULL );
	wc.hCursor = ::LoadCursorW( NULL, IDC_ARROW );
	wc.hbrBackground = NULL;
	wc.lpszClassName = U_UI_CLASS;
	::RegisterClassExW( &wc );

	DWORD style = WS_POPUP | WS_CAPTION | WS_BORDER;
	DWORD exStyle = WS_EX_DLGMODALFRAME;
	RECT rc;
	rc.left = 0;
	rc.top = 0;
	rc.right = clientW;
	rc.bottom = clientH;
	::AdjustWindowRectEx( &rc, style, FALSE, exStyle );
	int w = rc.right - rc.left;
	int h = rc.bottom - rc.top;
	int sw = ::GetSystemMetrics( SM_CXSCREEN );
	int sh = ::GetSystemMetrics( SM_CYSCREEN );
	int x = ( sw - w ) / 2;
	int y = ( sh - h ) / 2;
	HWND hwnd = ::CreateWindowExW( exStyle, U_UI_CLASS, title, style, x, y, w, h,
			NULL, NULL, wc.hInstance, NULL );
	if( hwnd != NULL )
	{
		g_hUiWnd = hwnd;
		SfxProgApplyDarkTitle( hwnd );
		::ShowWindow( hwnd, SW_SHOWNORMAL );
		::UpdateWindow( hwnd );
	}
	return hwnd;
}

static void SfxUiWait( HWND hwnd )
{
	MSG msg;
	while( ::IsWindow( hwnd ) != FALSE && ::GetMessageW( &msg, NULL, 0, 0 ) > 0 )
	{
		::TranslateMessage( &msg );
		::DispatchMessageW( &msg );
	}
}

static BOOL SfxUiShowMessage( LPCWSTR title, LPCWSTR text, int nIcon, BOOL fTwo,
		LPCWSTR btn1, LPCWSTR btn2 )
{
	g_fUiDark = SfxProgIsDark();
	g_nUiMode = ( fTwo != FALSE ) ? U_MODE_CONFIRM : U_MODE_MESSAGE;
	g_nUiIcon = nIcon;
	g_fUiTwo = fTwo;
	g_fUiResult = FALSE;
	SfxCopy( g_szUiText, 1024, text );
	g_nUiTimerLeft = 0;
	SfxCopy( g_szBtn1, 64, btn1 );
	SfxCopy( g_szBtn2, 32, ( btn2 != NULL ) ? btn2 : L"" );
	int textW = 460 - 32 - 44;
	int textH = SfxUiTextHeight( text, textW );
	if( textH < 36 )
		textH = 36;
	int clientH = 18 + textH + 12 + 30 + 16;
	HWND hwnd = SfxUiCreateWindow( title, 460, clientH );
	if( hwnd == NULL )
		return FALSE;
	SfxUiWait( hwnd );
	return g_fUiResult;
}

static void SfxProgressPump()
{
	MSG msg;
	while( ::PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE ) != FALSE )
	{
		::TranslateMessage( &msg );
		::DispatchMessageW( &msg );
	}
}

static void SfxProgressUpdate( BOOL fForce )
{
	if( g_hUiWnd == NULL || g_nUiMode != U_MODE_PROGRESS )
		return;
	DWORD now = ::GetTickCount();
	if( fForce == FALSE && ( now - g_dwLastProgUpdate ) < 30 )
		return;
	g_dwLastProgUpdate = now;
	int total = g_nProgressTotal > 0 ? g_nProgressTotal : 1;
	int done = g_nProgressDone;
	if( done > total )
		done = total;
	if( done < 0 )
		done = 0;
	int percent = ( done * 100 ) / total;
	if( g_progTitleBase[0] != L'\0' )
	{
		WCHAR title[ 256 ];
		wsprintfW( title, L"%s — %d%%", g_progTitleBase, percent );
		::SetWindowTextW( g_hUiWnd, title );
	}
	if( g_progCurItem[0] != L'\0' )
	{
		LPCWSTR base = g_progCurItem;
		for( LPCWSTR p = g_progCurItem; *p != L'\0'; p++ )
			if( *p == L'\\' || *p == L'/' )
				base = p + 1;
		wsprintfW( g_progLine, L"%s %s", g_progAction, base );
		g_progCurItem[0] = L'\0';
	}
	::InvalidateRect( g_hUiWnd, NULL, FALSE );
	SfxProgressPump();
}

static BOOL SfxProgressOpen( int nTotal )
{
	if( g_fSilent != FALSE )
		return FALSE;
	g_nProgressTotal = nTotal > 0 ? nTotal : 1;
	g_nProgressDone = 0;
	g_dwLastProgUpdate = 0;
	g_progCurItem[0] = L'\0';
	g_fUiDark = SfxProgIsDark();
	BOOL ru = SfxIsRussian();
	SfxCopy( g_progTitleBase, 160, ru != FALSE ? L"Удаление программы" : L"Uninstalling" );
	SfxCopy( g_progAction, 160, ru != FALSE ? L"Удаление:" : L"Removing:" );
	SfxCopy( g_progLine, 512, g_progAction );
	g_nUiMode = U_MODE_PROGRESS;
	g_fUiTwo = FALSE;
	g_nUiTimerLeft = 0;
	g_hUiWnd = NULL;
	if( SfxUiCreateWindow( g_progTitleBase, 460, 90 ) == NULL )
		return FALSE;
	SfxProgressUpdate( TRUE );
	return TRUE;
}

static void SfxProgressStep( LPCWSTR lpwszItem )
{
	g_nProgressDone++;
	if( g_hUiWnd == NULL )
		return;
	if( lpwszItem != NULL && lpwszItem[0] != L'\0' )
		SfxCopy( g_progCurItem, U_PATH, lpwszItem );
	SfxProgressUpdate( FALSE );
}

static void SfxProgressFinish( BOOL fOk )
{
	HWND hwnd = g_hUiWnd;
	if( hwnd == NULL )
		return;
	g_nProgressDone = g_nProgressTotal;
	BOOL ru = SfxIsRussian();
	g_nUiMode = U_MODE_MESSAGE;
	g_nUiIcon = ( fOk != FALSE ) ? U_ICON_OK : U_ICON_ERROR;
	g_fUiTwo = FALSE;
	g_nUiTimerLeft = g_nCloseTimeout;
	if( g_nUiTimerLeft > 0 )
		wsprintfW( g_szBtn1, ru != FALSE ? L"Закрыть (%d с)" : L"Close (%d s)", g_nUiTimerLeft );
	else
		SfxCopy( g_szBtn1, 64, ru != FALSE ? L"Закрыть" : L"Close" );
	SfxCopy( g_szBtn2, 32, L"" );
	if( ru != FALSE )
	{
		SfxCopy( g_progTitleBase, 160, L"Удаление программы" );
		if( fOk != FALSE )
			SfxCopy( g_szUiText, 1024, L"Удаление завершено успешно." );
		else
			wsprintfW( g_szUiText, L"Удаление завершено с ошибками: %d.\r\n\r\n"
					L"Часть файлов или ключей реестра удалить не удалось.", g_nErrors );
	}
	else
	{
		SfxCopy( g_progTitleBase, 160, L"Uninstall" );
		if( fOk != FALSE )
			SfxCopy( g_szUiText, 1024, L"The program was removed successfully." );
		else
			wsprintfW( g_szUiText, L"Uninstall finished with %d error(s).\r\n\r\n"
					L"Some files or registry keys could not be removed.", g_nErrors );
	}
	::SetWindowTextW( hwnd, g_progTitleBase );
	int textW = 460 - 32 - 44;
	int textH = SfxUiTextHeight( g_szUiText, textW );
	if( textH < 36 )
		textH = 36;
	int clientH = 18 + textH + 12 + 30 + 16;
	RECT rc;
	rc.left = 0;
	rc.top = 0;
	rc.right = 460;
	rc.bottom = clientH;
	::AdjustWindowRectEx( &rc, WS_POPUP | WS_CAPTION | WS_BORDER, FALSE, WS_EX_DLGMODALFRAME );
	RECT wr;
	::GetWindowRect( hwnd, &wr );
	::SetWindowPos( hwnd, NULL, wr.left, wr.top, rc.right - rc.left, rc.bottom - rc.top,
			SWP_NOZORDER | SWP_NOACTIVATE );
	::InvalidateRect( hwnd, NULL, FALSE );
	if( g_nUiTimerLeft > 0 )
		::SetTimer( hwnd, 1, 1000, NULL );
	SfxUiWait( hwnd );
	if( ::IsWindow( hwnd ) != FALSE )
		::DestroyWindow( hwnd );
	g_hUiWnd = NULL;
}

/*---------------------------------------------------------------------------*/
/* manifest */
/*---------------------------------------------------------------------------*/
static WCHAR * SfxReadText( LPCWSTR path )
{
	HANDLE h;
	DWORD size, got = 0;
	char * raw;
	WCHAR * out = NULL;
	int n;

	h = ::CreateFileW( path, GENERIC_READ, FILE_SHARE_READ, NULL,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return NULL;
	size = ::GetFileSize( h, NULL );
	if( size == INVALID_FILE_SIZE || size > 1024 * 1024 )
	{
		::CloseHandle( h );
		return NULL;
	}
	raw = (char *)::HeapAlloc( ::GetProcessHeap(), 0, size + 1 );
	if( raw == NULL )
	{
		::CloseHandle( h );
		return NULL;
	}
	::ReadFile( h, raw, size, &got, NULL );
	::CloseHandle( h );
	raw[ got ] = 0;

	n = ::MultiByteToWideChar( CP_UTF8, 0, raw, (int)got, NULL, 0 );
	if( n > 0 )
	{
		out = (WCHAR *)::HeapAlloc( ::GetProcessHeap(), 0, ( n + 1 ) * sizeof(WCHAR) );
		if( out != NULL )
		{
			::MultiByteToWideChar( CP_UTF8, 0, raw, (int)got, out, n );
			out[ n ] = L'\0';
		}
	}
	::HeapFree( ::GetProcessHeap(), 0, raw );
	return out;
}

/*---------------------------------------------------------------------------*/
/* registry */
/*---------------------------------------------------------------------------*/
static HKEY SfxRootFromName( LPCWSTR name, int * pnSkip )
{
	if( SfxStartsI( name, L"HKCU\\" ) )
	{
		*pnSkip = 5;
		return HKEY_CURRENT_USER;
	}
	if( SfxStartsI( name, L"HKLM\\" ) )
	{
		*pnSkip = 5;
		return HKEY_LOCAL_MACHINE;
	}
	if( SfxStartsI( name, L"HKCR\\" ) )
	{
		*pnSkip = 5;
		return HKEY_CLASSES_ROOT;
	}
	if( SfxStartsI( name, L"HKU\\" ) )
	{
		*pnSkip = 4;
		return HKEY_USERS;
	}
	*pnSkip = 0;
	return NULL;
}

static BOOL SfxSplitEntry( LPCWSTR entry, HKEY * phRoot, WCHAR * path, int capPath,
		WCHAR * name, int capName )
{
	LPCWSTR bar = NULL;
	LPCWSTR p;
	int n = 0, skip = 0;

	for( p = entry; *p != L'\0'; p++ )
		if( *p == L'|' )
		{
			bar = p;
			break;
		}
	n = ( bar != NULL ) ? (int)( bar - entry ) : SfxStrLen( entry );
	*phRoot = SfxRootFromName( entry, &skip );
	if( *phRoot == NULL || n - skip <= 0 || n - skip >= capPath )
		return FALSE;

	SfxCopy( path, capPath, entry + skip );
	path[ n - skip ] = L'\0';

	name[ 0 ] = L'\0';
	if( bar != NULL )
	{
		SfxCopy( name, capName, bar + 1 );
		SfxTrim( name );
	}
	return TRUE;
}

static BOOL SfxDeleteKeyPath( HKEY root, LPCWSTR path )
{
	HKEY h = NULL;
	WCHAR sub[ U_LEN ];
	WCHAR full[ U_PATH ];
	DWORD index = 0, size;
	LONG rc;

	if( ::RegOpenKeyExW( root, path, 0, KEY_READ | DELETE, &h ) != ERROR_SUCCESS )
		return TRUE;
	for( ;; )
	{
		size = U_LEN;
		rc = ::RegEnumKeyExW( h, index, sub, &size, NULL, NULL, NULL, NULL );
		if( rc != ERROR_SUCCESS )
			break;
		index++;
		SfxCopy( full, U_PATH, path );
		SfxAppend( full, U_PATH, L"\\" );
		SfxAppend( full, U_PATH, sub );
		SfxDeleteKeyPath( root, full );
	}
	::RegCloseKey( h );
	rc = ::RegDeleteKeyW( root, path );
	return ( rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND ) ? TRUE : FALSE;
}

static BOOL SfxDeleteValue( HKEY root, LPCWSTR path, LPCWSTR name )
{
	HKEY h = NULL;
	LONG rc;
	if( ::RegOpenKeyExW( root, path, 0, KEY_SET_VALUE, &h ) != ERROR_SUCCESS )
		return FALSE;
	rc = ::RegDeleteValueW( h, name );
	::RegCloseKey( h );
	return ( rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND ) ? TRUE : FALSE;
}

/*---------------------------------------------------------------------------*/
/* files */
/*---------------------------------------------------------------------------*/
static int SfxCountTree( LPCWSTR path )
{
	DWORD attr;
	WIN32_FIND_DATAW fd;
	HANDLE h;
	WCHAR mask[ U_PATH ];
	WCHAR child[ U_PATH ];
	int count = 0;

	attr = ::GetFileAttributesW( path );
	if( attr == INVALID_FILE_ATTRIBUTES )
		return 0;
	if( ( attr & FILE_ATTRIBUTE_DIRECTORY ) == 0 )
		return 1;
	count = 1;
	SfxCopy( mask, U_PATH, path );
	SfxAppend( mask, U_PATH, L"\\*" );
	h = ::FindFirstFileW( mask, &fd );
	if( h != INVALID_HANDLE_VALUE )
	{
		do
		{
			if( SfxEqI( fd.cFileName, L"." ) != FALSE || SfxEqI( fd.cFileName, L".." ) != FALSE )
				continue;
			SfxCopy( child, U_PATH, path );
			SfxAppend( child, U_PATH, L"\\" );
			SfxAppend( child, U_PATH, fd.cFileName );
			count += SfxCountTree( child );
		}
		while( ::FindNextFileW( h, &fd ) != FALSE );
		::FindClose( h );
	}
	return count;
}

static BOOL SfxDeleteTree( LPCWSTR path )
{
	DWORD attr;
	WIN32_FIND_DATAW fd;
	HANDLE h;
	WCHAR mask[ U_PATH ];
	WCHAR child[ U_PATH ];
	BOOL ok = TRUE;

	attr = ::GetFileAttributesW( path );
	if( attr == INVALID_FILE_ATTRIBUTES )
		return TRUE;
	::SetFileAttributesW( path, FILE_ATTRIBUTE_NORMAL );
	if( ( attr & FILE_ATTRIBUTE_DIRECTORY ) == 0 )
	{
		SfxProgressStep( path );
		return ::DeleteFileW( path ) != FALSE;
	}

	SfxCopy( mask, U_PATH, path );
	SfxAppend( mask, U_PATH, L"\\*" );
	h = ::FindFirstFileW( mask, &fd );
	if( h != INVALID_HANDLE_VALUE )
	{
		do
		{
			if( SfxEqI( fd.cFileName, L"." ) != FALSE || SfxEqI( fd.cFileName, L".." ) != FALSE )
				continue;
			SfxCopy( child, U_PATH, path );
			SfxAppend( child, U_PATH, L"\\" );
			SfxAppend( child, U_PATH, fd.cFileName );
			if( SfxDeleteTree( child ) == FALSE )
				ok = FALSE;
		}
		while( ::FindNextFileW( h, &fd ) != FALSE );
		::FindClose( h );
	}
	SfxProgressStep( path );
	if( ::RemoveDirectoryW( path ) == FALSE )
		ok = FALSE;
	return ok;
}

/*---------------------------------------------------------------------------*/
/* processes */
/*---------------------------------------------------------------------------*/
static void SfxKillProcesses( LPCWSTR list )
{
	const WCHAR * start = list;
	WCHAR name[ U_LEN ];

	while( *start != L'\0' )
	{
		const WCHAR * pos = start;
		int n = 0;
		HANDLE snap;
		PROCESSENTRY32W pe;

		while( *pos != L'\0' && *pos != L';' )
			pos++;
		while( start < pos && n < U_LEN - 1 )
			name[ n++ ] = *start++;
		name[ n ] = L'\0';
		SfxTrim( name );
		if( *pos == L';' )
			pos++;
		start = pos;
		if( name[ 0 ] == L'\0' )
			continue;

		snap = ::CreateToolhelp32Snapshot( TH32CS_SNAPPROCESS, 0 );
		if( snap == INVALID_HANDLE_VALUE )
			continue;
		pe.dwSize = sizeof( pe );
		if( ::Process32FirstW( snap, &pe ) != FALSE )
		{
			do
			{
				HANDLE proc;
				if( SfxEqI( pe.szExeFile, name ) == FALSE )
					continue;
				if( pe.th32ProcessID == ::GetCurrentProcessId() )
					continue;
				proc = ::OpenProcess( PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID );
				if( proc != NULL )
				{
					::TerminateProcess( proc, 0 );
					::WaitForSingleObject( proc, 3000 );
					::CloseHandle( proc );
				}
			}
			while( ::Process32NextW( snap, &pe ) != FALSE );
		}
		::CloseHandle( snap );
	}
}

/*---------------------------------------------------------------------------*/
/* self copy: the running file cannot delete itself */
/*---------------------------------------------------------------------------*/
static BOOL SfxSelfCopyToTemp( WCHAR * copy, int cap )
{
	WCHAR temp[ U_PATH ];
	WCHAR name[ 64 ];

	if( ::GetTempPathW( U_PATH, temp ) == 0 )
		return FALSE;
	SfxCopy( copy, cap, temp );
	SfxAppend( copy, cap, L"7zsfx_uninst_" );
	wsprintfW( name, L"%u.exe", (unsigned)::GetCurrentProcessId() );
	SfxAppend( copy, cap, name );
	return ( ::CopyFileW( g_szSelf, copy, FALSE ) != FALSE ) ? TRUE : FALSE;
}

static void SfxSpawnCleanup( LPCWSTR copy, LPCWSTR dir )
{
	WCHAR cmd[ U_PATH * 2 ];
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;

	wsprintfW( cmd, L"\"%s\" /cleanup %u \"%s\" \"%s\"", copy,
			(unsigned)::GetCurrentProcessId(), g_szSelf, dir );
	si.cb = sizeof( si );
	si.lpReserved = NULL;
	si.lpDesktop = NULL;
	si.lpTitle = NULL;
	si.dwFlags = STARTF_USESHOWWINDOW;
	si.wShowWindow = SW_HIDE;
	si.cbReserved2 = 0;
	si.lpReserved2 = NULL;
	pi.hProcess = NULL;
	pi.hThread = NULL;
	pi.dwProcessId = 0;
	pi.dwThreadId = 0;
	if( ::CreateProcessW( NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW,
			NULL, NULL, &si, &pi ) != FALSE )
	{
		::CloseHandle( pi.hThread );
		::CloseHandle( pi.hProcess );
	}
}

static void SfxSelfDelete( LPCWSTR exe )
{
	WCHAR cmd[ U_PATH * 2 ];
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;

	wsprintfW( cmd, L"cmd.exe /c ping -n 2 127.0.0.1 >nul & del /f /q \"%s\"", exe );
	si.cb = sizeof( si );
	si.lpReserved = NULL;
	si.lpDesktop = NULL;
	si.lpTitle = NULL;
	si.dwFlags = STARTF_USESHOWWINDOW;
	si.wShowWindow = SW_HIDE;
	si.cbReserved2 = 0;
	si.lpReserved2 = NULL;
	pi.hProcess = NULL;
	pi.hThread = NULL;
	pi.dwProcessId = 0;
	pi.dwThreadId = 0;
	if( ::CreateProcessW( NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW,
			NULL, NULL, &si, &pi ) != FALSE )
	{
		::CloseHandle( pi.hThread );
		::CloseHandle( pi.hProcess );
	}
}

static int SfxCleanupMode( LPCWSTR pidText, LPCWSTR exe, LPCWSTR dir )
{
	WCHAR temp[ U_PATH ];
	DWORD pid = 0;
	HANDLE h;

	while( *pidText >= L'0' && *pidText <= L'9' )
		pid = pid * 10 + (DWORD)( *pidText++ - L'0' );

	// the install folder must not be our current directory, otherwise it cannot go
	if( ::GetTempPathW( U_PATH, temp ) != 0 )
		::SetCurrentDirectoryW( temp );

	h = ::OpenProcess( SYNCHRONIZE, FALSE, pid );
	if( h != NULL )
	{
		::WaitForSingleObject( h, 15000 );
		::CloseHandle( h );
	}
	::Sleep( 300 );
	if( dir != NULL && dir[ 0 ] != L'\0' )
		SfxDeleteTree( dir );
	if( exe != NULL && exe[ 0 ] != L'\0' )
	{
		::SetFileAttributesW( exe, FILE_ATTRIBUTE_NORMAL );
		::DeleteFileW( exe );
	}
	SfxSelfDelete( g_szSelf );
	return 0;
}

/*---------------------------------------------------------------------------*/
/* error message in the same custom themed window                              */
/*---------------------------------------------------------------------------*/
static void SfxUiError( LPCWSTR text )
{
	BOOL ru = SfxIsRussian();
	WCHAR title[ 128 ];
	SfxCopy( title, 128, ru != FALSE ? L"Удаление программы" : L"Uninstall" );
	SfxUiShowMessage( title, text, U_ICON_ERROR, FALSE,
			ru != FALSE ? L"Закрыть" : L"Close", L"" );
}

/*---------------------------------------------------------------------------*/
/* command line */
/*---------------------------------------------------------------------------*/
static int SfxParseArgs( WCHAR * cmd, WCHAR * argv[], int maxArgs )
{
	int argc = 0;
	WCHAR * p = cmd;

	while( *p != L'\0' && argc < maxArgs )
	{
		while( *p == L' ' || *p == L'\t' )
			p++;
		if( *p == L'\0' )
			break;
		if( *p == L'"' )
		{
			p++;
			argv[ argc++ ] = p;
			while( *p != L'\0' && *p != L'"' )
				p++;
		}
		else
		{
			argv[ argc++ ] = p;
			while( *p != L'\0' && *p != L' ' && *p != L'\t' )
				p++;
		}
		if( *p != L'\0' )
			*p++ = L'\0';
	}
	return argc;
}

/*---------------------------------------------------------------------------*/
static WCHAR	g_cmdLine[ 1024 ];
static WCHAR	g_ini[ U_PATH ];
static WCHAR	g_installDir[ U_PATH ];
static WCHAR	g_dataDir[ U_PATH ];
static WCHAR	g_name[ U_LEN ];
static WCHAR	g_startMenu[ U_PATH ];
static WCHAR	g_desktopShortcut[ U_PATH ];
static WCHAR	g_process[ U_LEN ];
static WCHAR	g_buf[ U_PATH ];
static WCHAR	g_copy[ U_PATH ];
static WCHAR	g_mask[ U_PATH ];
static WCHAR	g_child[ U_PATH ];

static void SfxConfirmName( WCHAR * dst, int cap )
{
	if( g_name[0] != L'\0' )
	{
		SfxCopy( dst, cap, g_name );
		return;
	}
	LPCWSTR base = g_installDir;
	for( LPCWSTR p = g_installDir; *p != L'\0'; p++ )
		if( *p == L'\\' || *p == L'/' )
			base = p + 1;
	SfxCopy( dst, cap, base );
}

static BOOL SfxConfirmRemoval()
{
	if( g_fSilent != FALSE )
		return TRUE;
	WCHAR name[ U_LEN ];
	SfxConfirmName( name, U_LEN );
	WCHAR text[ 1024 ];
	if( SfxIsRussian() != FALSE )
		wsprintfW( text, L"Удалить программу \"%s\"?\n\nПапка установки:\n%s\n\nВсе файлы программы будут удалены.", name, g_installDir );
	else
		wsprintfW( text, L"Remove \"%s\"?\n\nInstallation folder:\n%s\n\nAll program files will be deleted.", name, g_installDir );
	BOOL ru = SfxIsRussian();
	LPCWSTR title = ( ru != FALSE ) ? L"Подтверждение удаления" : L"Confirm uninstall";
	return SfxUiShowMessage( title, text, U_ICON_QUESTION, TRUE,
			ru != FALSE ? L"Удалить" : L"Uninstall",
			ru != FALSE ? L"Отмена" : L"Cancel" );
}

static int SfxRun()
{
	WCHAR * argv[ 8 ];
	int argc, i;
	WCHAR * text;
	WCHAR * line;
	BOOL keepData = FALSE;
	BOOL fOk = TRUE;

	SfxCopy( g_cmdLine, 1024, ::GetCommandLineW() );
	argc = SfxParseArgs( g_cmdLine, argv, 8 );

	if( argc >= 4 && SfxEqI( argv[ 1 ], L"/cleanup" ) != FALSE )
		return SfxCleanupMode( argv[ 2 ], argv[ 3 ], ( argc >= 5 ) ? argv[ 4 ] : L"" );

	for( i = 1; i < argc; i++ )
	{
		if( SfxEqI( argv[ i ], L"/silent" ) != FALSE )
			g_fSilent = TRUE;
	}

	if( ::GetModuleFileNameW( NULL, g_szSelf, U_PATH ) == 0 )
		return 2;
	SfxCopy( g_szDir, U_PATH, g_szSelf );
	for( i = SfxStrLen( g_szDir ) - 1; i >= 0; i-- )
	{
		if( g_szDir[ i ] == L'\\' )
		{
			g_szDir[ i ] = L'\0';
			break;
		}
	}

	SfxCopy( g_ini, U_PATH, g_szDir );
	SfxAppend( g_ini, U_PATH, L"\\uninstall.ini" );
	text = SfxReadText( g_ini );
	if( text == NULL )
	{
		SfxCopy( g_cmdLine, 1024, SfxIsRussian() != FALSE ?
				L"Не найден uninstall.ini рядом с uninst.exe." :
				L"uninstall.ini was not found next to uninst.exe." );
		SfxUiError( g_cmdLine );
		return 3;
	}

	g_installDir[ 0 ] = L'\0';
	g_dataDir[ 0 ] = L'\0';
	g_name[ 0 ] = L'\0';
	g_startMenu[ 0 ] = L'\0';
	g_desktopShortcut[ 0 ] = L'\0';
	g_process[ 0 ] = L'\0';
	g_nKeys = 0;
	g_nValues = 0;

	line = text;
	while( *line != L'\0' )
	{
		int n = 0;
		WCHAR * eq;

		while( *line != L'\0' && n < U_PATH - 1 )
		{
			if( *line == L'\r' || *line == L'\n' )
			{
				if( *line == L'\r' && line[ 1 ] == L'\n' )
					line++;
				line++;
				break;
			}
			g_buf[ n++ ] = *line++;
		}
		g_buf[ n ] = L'\0';
		SfxTrim( g_buf );
		if( g_buf[ 0 ] == L'\0' || g_buf[ 0 ] == L'#' || g_buf[ 0 ] == L';' || g_buf[ 0 ] == L'[' )
			continue;

		eq = g_buf;
		while( *eq != L'\0' && *eq != L'=' )
			eq++;
		if( *eq != L'=' )
			continue;
		*eq++ = L'\0';
		SfxTrim( g_buf );
		SfxTrim( eq );

		if( SfxEqI( g_buf, L"InstallDir" ) != FALSE )
			SfxCopy( g_installDir, U_PATH, eq );
		else if( SfxEqI( g_buf, L"DataDir" ) != FALSE )
			SfxCopy( g_dataDir, U_PATH, eq );
		else if( SfxEqI( g_buf, L"Name" ) != FALSE )
			SfxCopy( g_name, U_LEN, eq );
		else if( SfxEqI( g_buf, L"StartMenuFolder" ) != FALSE )
			SfxCopy( g_startMenu, U_PATH, eq );
		else if( SfxEqI( g_buf, L"DesktopShortcut" ) != FALSE )
			SfxCopy( g_desktopShortcut, U_PATH, eq );
		else if( SfxEqI( g_buf, L"KeepData" ) != FALSE )
			keepData = ( eq[ 0 ] == L'1' ) ? TRUE : FALSE;
		else if( SfxEqI( g_buf, L"Admin" ) != FALSE )
			g_fAdminInstall = ( eq[ 0 ] == L'1' ) ? TRUE : FALSE;
		else if( SfxEqI( g_buf, L"CloseTimeout" ) != FALSE )
		{
			int nTimeout = 0;
			LPCWSTR p = eq;
			while( *p >= L'0' && *p <= L'9' )
			{
				nTimeout = nTimeout * 10 + (int)( *p - L'0' );
				p++;
			}
			if( nTimeout > 0 && nTimeout <= 86400 )
				g_nCloseTimeout = nTimeout;
		}
		else if( SfxEqI( g_buf, L"Process" ) != FALSE )
			SfxCopy( g_process, U_LEN, eq );
		else if( SfxStartsI( g_buf, L"Registry" ) != FALSE && g_nKeys < U_MAX_ITEMS )
			SfxCopy( g_Keys[ g_nKeys++ ], U_LEN, eq );
		else if( SfxStartsI( g_buf, L"Value" ) != FALSE && g_nValues < U_MAX_ITEMS )
			SfxCopy( g_Values[ g_nValues++ ], U_LEN, eq );
	}
	::HeapFree( ::GetProcessHeap(), 0, text );

	if( g_installDir[ 0 ] == L'\0' )
	{
		SfxCopy( g_cmdLine, 1024, SfxIsRussian() != FALSE ?
				L"В uninstall.ini нет InstallDir." :
				L"uninstall.ini has no InstallDir." );
		SfxUiError( g_cmdLine );
		return 3;
	}

	// the install was elevated: remove with the same rights
	if( g_fAdminInstall != FALSE && SfxIsElevated() == FALSE )
	{
		SfxRelaunchElevated();
		return 0;
	}

	for( i = 1; i < argc; i++ )
	{
		if( SfxEqI( argv[ i ], L"/keepdata" ) != FALSE )
			keepData = TRUE;
	}

	// explicit confirmation before anything is removed
	if( SfxConfirmRemoval() == FALSE )
		return 0;

	BOOL fDeleteData = ( keepData == FALSE && g_dataDir[0] != L'\0' &&
			SfxEqI( g_dataDir, g_installDir ) == FALSE ) ? TRUE : FALSE;
	int nTotal = 4 + g_nValues + g_nKeys;
	if( g_startMenu[0] != L'\0' )
		nTotal += SfxCountTree( g_startMenu );
	if( g_desktopShortcut[0] != L'\0' )
		nTotal += SfxCountTree( g_desktopShortcut );
	if( fDeleteData != FALSE )
		nTotal += SfxCountTree( g_dataDir );
	nTotal += SfxCountTree( g_installDir );
	SfxProgressOpen( nTotal );

	if( g_process[ 0 ] != L'\0' )
		SfxKillProcesses( g_process );
	SfxProgressStep( L"" );

	for( i = 0; i < g_nValues; i++ )
	{
		HKEY root = NULL;
		WCHAR path[ U_LEN ];
		WCHAR name[ U_LEN ];
		if( SfxSplitEntry( g_Values[ i ], &root, path, U_LEN, name, U_LEN ) != FALSE )
		{
			if( name[ 0 ] == L'\0' || SfxDeleteValue( root, path, name ) == FALSE )
				g_nErrors++;
		}
		else
			g_nErrors++;
		SfxProgressStep( L"" );
	}

	for( i = 0; i < g_nKeys; i++ )
	{
		HKEY root = NULL;
		WCHAR path[ U_LEN ];
		WCHAR name[ U_LEN ];
		if( SfxSplitEntry( g_Keys[ i ], &root, path, U_LEN, name, U_LEN ) != FALSE )
		{
			if( SfxDeleteKeyPath( root, path ) == FALSE )
				g_nErrors++;
		}
		else
			g_nErrors++;
		SfxProgressStep( L"" );
	}

	if( fDeleteData != FALSE )
	{
		if( SfxDeleteTree( g_dataDir ) == FALSE )
			g_nErrors++;
	}

	if( g_startMenu[0] != L'\0' )
	{
		if( SfxDeleteTree( g_startMenu ) == FALSE )
			g_nErrors++;
	}

	if( g_desktopShortcut[0] != L'\0' )
	{
		if( SfxDeleteTree( g_desktopShortcut ) == FALSE )
			g_nErrors++;
	}

	if( SfxSelfCopyToTemp( g_copy, U_PATH ) != FALSE )
		SfxSpawnCleanup( g_copy, g_installDir );
	else
		g_nErrors++;
	SfxProgressStep( L"" );

	// remove everything except this running file; the cleanup copy finishes
	SfxCopy( g_mask, U_PATH, g_installDir );
	SfxAppend( g_mask, U_PATH, L"\\*" );
	{
		WIN32_FIND_DATAW fd;
		HANDLE h = ::FindFirstFileW( g_mask, &fd );
		if( h != INVALID_HANDLE_VALUE )
		{
			do
			{
				if( SfxEqI( fd.cFileName, L"." ) != FALSE || SfxEqI( fd.cFileName, L".." ) != FALSE )
					continue;
				SfxCopy( g_child, U_PATH, g_installDir );
				SfxAppend( g_child, U_PATH, L"\\" );
				SfxAppend( g_child, U_PATH, fd.cFileName );
				if( SfxEqI( g_child, g_szSelf ) != FALSE )
					continue;
				if( SfxDeleteTree( g_child ) == FALSE )
					g_nErrors++;
			}
			while( ::FindNextFileW( h, &fd ) != FALSE );
			::FindClose( h );
		}
		::DeleteFileW( g_ini );
		SfxProgressStep( L"" );
	}

	fOk = ( g_nErrors == 0 ) ? TRUE : FALSE;
	SfxProgressFinish( fOk );
	return 0;
}
extern "C" int WINAPI WinMainCRTStartup( void )
{
	::ExitProcess( (UINT)SfxRun() );
	return 0;
}
