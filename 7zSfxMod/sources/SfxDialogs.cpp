/*---------------------------------------------------------------------------*/
/* File:        SfxDialogs.cpp                                               */
/* Created:     Sat, 13 Jan 2007 02:03:00 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Last update: Fri, 01 Apr 2016 20:42:56 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Revision:    3367                                                         */
/*---------------------------------------------------------------------------*/
/* Revision:    1262                                                         */
/* Updated:     Sun, 27 Jun 2010 06:55:56 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Change 'fErrorShown' variable location						 */
/*				(incorrect work on files overwrites)						 */
/*---------------------------------------------------------------------------*/
/* Revision:    1241                                                         */
/* Updated:     Sun, 06 Jun 2010 09:04:54 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Add CSfxDialog_Warning                                       */
/*---------------------------------------------------------------------------*/
/* Revision:    1165                                                         */
/* Updated:     Mon, 22 Mar 2010 11:30:01 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: New file stamp.                                              */
/*---------------------------------------------------------------------------*/
// IFileOpenDialog (modern folder picker) is declared for Windows Vista+ headers;
// the API is still loaded dynamically at runtime, so old systems fall back.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include "stdafx.h"
#include <shlwapi.h>
#include <shobjidl.h>
#include "7ZSfxModInt.h"
#include "LangStrs.h"
#include "ExtractEngine.h"

#define SDM_BORDER_TOP			16
#define SDM_BORDER_BOTTOM		16
#define SDM_BORDER_LEFT			16
#define SDM_BORDER_RIGHT		20
#define SDM_BUTTONS_CX_SPACING	8
#define SDM_BUTTONS_CY_SPACING	20
#define SDM_PARENT_OFFSET_X		10
#define SDM_PARENT_OFFSET_Y		10
#define SDM_EXTRACTPATH_SPACING	14
//#define SDM_BROWSE_BUTTON_SIZE	22

#define SDM_ICON_OFFSET_CX				0
#define SDM_ICON_OFFSET_CY				2
#define SDM_ICON_TO_TEXT_SPACING		(SDM_BORDER_LEFT-1)
#define SDM_EXTRACT_PATH_SPACE_TO_TEXT	18
#define SDM_EXTRACT_PATH_SPACE_TO_EDIT	5

#define SDM_PROGRESS_TO_TEXT			(10+4)
#define SDM_PROGRESS_TO_PERCENT			5
#define SDM_PROGRESS_BUTTON_SPACING		(10)

#define MAX_PROGRESS_VALUE	30000

/*--------------------------------------------------------------------------*/
// System theme (Windows "app mode"): light by default, dark when the user
// chose it in Windows settings. Older systems have no such value -> light.
// Dark mode for common controls and the title bar is resolved dynamically
// from uxtheme/dwmapi, so the module keeps working on old Windows versions.
/*--------------------------------------------------------------------------*/
static int s_nSfxThemeDark = -1;

BOOL SfxThemeIsDark()
{
	if( s_nSfxThemeDark < 0 )
	{
		s_nSfxThemeDark = 0;
		HKEY hKey = NULL;
		if( ::RegOpenKeyExW( HKEY_CURRENT_USER,
				L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
				0, KEY_READ, &hKey ) == ERROR_SUCCESS )
		{
			DWORD dwValue = 1, dwSize = sizeof( dwValue ), dwType = 0;
			if( ::RegQueryValueExW( hKey, L"AppsUseLightTheme", NULL, &dwType,
					(BYTE *)&dwValue, &dwSize ) == ERROR_SUCCESS && dwType == REG_DWORD )
				s_nSfxThemeDark = ( dwValue == 0 ) ? 1 : 0;
			::RegCloseKey( hKey );
		}
	}
	return s_nSfxThemeDark != 0;
}

COLORREF SfxThemeBg()
{
	return SfxThemeIsDark() ? RGB( 32, 32, 32 ) : ::GetSysColor( COLOR_WINDOW );
}

COLORREF SfxThemeText()
{
	return SfxThemeIsDark() ? RGB( 240, 240, 240 ) : ::GetSysColor( COLOR_WINDOWTEXT );
}

HBRUSH SfxThemeBgBrush()
{
	static HBRUSH s_hbrDark = NULL;
	if( SfxThemeIsDark() != FALSE )
	{
		if( s_hbrDark == NULL )
			s_hbrDark = ::CreateSolidBrush( RGB( 32, 32, 32 ) );
		if( s_hbrDark != NULL )
			return s_hbrDark;
	}
	return (HBRUSH)::GetSysColorBrush( COLOR_WINDOW );
}

typedef int (WINAPI * SfxSetPreferredAppModeProc)( int );
typedef BOOL (WINAPI * SfxAllowDarkModeForWindowProc)( HWND, BOOL );
typedef HRESULT (WINAPI * SfxSetWindowThemeProc)( HWND, LPCWSTR, LPCWSTR );

static BOOL s_fSfxThemeInit = FALSE;
static SfxAllowDarkModeForWindowProc s_pfnSfxAllowDark = NULL;
static SfxSetWindowThemeProc s_pfnSfxSetWindowTheme = NULL;

// must run before the first dialog is created: turns common controls dark
static void SfxThemeInit()
{
	if( s_fSfxThemeInit != FALSE )
		return;
	s_fSfxThemeInit = TRUE;
	HMODULE hTheme = ::LoadLibraryW( L"uxtheme.dll" );
	if( hTheme == NULL )
		return;
	s_pfnSfxSetWindowTheme = (SfxSetWindowThemeProc)::GetProcAddress( hTheme, "SetWindowTheme" );
	if( SfxThemeIsDark() == FALSE )
		return;
	SfxSetPreferredAppModeProc pfnSetAppMode =
		(SfxSetPreferredAppModeProc)::GetProcAddress( hTheme, (LPCSTR)135 /*SetPreferredAppMode*/ );
	if( pfnSetAppMode != NULL )
		pfnSetAppMode( 1 /*AllowDark*/ );
	s_pfnSfxAllowDark = (SfxAllowDarkModeForWindowProc)::GetProcAddress( hTheme, (LPCSTR)133 /*AllowDarkModeForWindow*/ );
}

static void SfxThemeApplyToWindow( HWND hwnd )
{
	if( hwnd == NULL || SfxThemeIsDark() == FALSE )
		return;
	SfxThemeInit();
	if( s_pfnSfxAllowDark != NULL )
	{
		s_pfnSfxAllowDark( hwnd, TRUE );
		HWND hChild = ::GetWindow( hwnd, GW_CHILD );
		while( hChild != NULL )
		{
			s_pfnSfxAllowDark( hChild, TRUE );
			hChild = ::GetWindow( hChild, GW_HWNDNEXT );
		}
	}
	if( s_pfnSfxSetWindowTheme != NULL )
		s_pfnSfxSetWindowTheme( hwnd, L"DarkMode_Explorer", NULL );
}

/*--------------------------------------------------------------------------*/
// Dark palette for the owner-drawn buttons and the progress bar. The system
// common controls stay light in dark mode on Windows 11 (uxtheme no longer
// exposes the dark-mode ordinals), so the base dialogs paint them themselves.
/*--------------------------------------------------------------------------*/
#define SFX_DARK_BTN_BG			RGB( 0x33, 0x33, 0x33 )
#define SFX_DARK_BTN_BG_PRESS	RGB( 0x2A, 0x2A, 0x2A )
#define SFX_DARK_BTN_BORDER		RGB( 0x55, 0x55, 0x55 )
#define SFX_DARK_BTN_BORDER_OFF	RGB( 0x40, 0x40, 0x40 )
#define SFX_DARK_BTN_ACCENT		RGB( 0x60, 0xCD, 0xFF )
#define SFX_DARK_BTN_TEXT		RGB( 0xF0, 0xF0, 0xF0 )
#define SFX_DARK_BTN_TEXT_OFF	RGB( 0x88, 0x88, 0x88 )
#define SFX_DARK_BTN_FOCUS		RGB( 0x60, 0xCD, 0xFF )
#define SFX_DARK_PROGRESS_BG	RGB( 0x2B, 0x2B, 0x2B )
#define SFX_DARK_PROGRESS_FILL	RGB( 0x4C, 0xC2, 0xFF )
#define SFX_BROWSE_ICON_PROP	L"SfxBrowseIcon"

static LRESULT CALLBACK SfxDarkProgressProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	WNDPROC pOld = (WNDPROC)::GetWindowLongPtrW( hwnd, GWLP_USERDATA );
	if( uMsg == WM_ERASEBKGND )
		return 1;
	if( uMsg == WM_PAINT )
	{
		PAINTSTRUCT ps;
		HDC hdc = ::BeginPaint( hwnd, &ps );
		RECT rc;
		::GetClientRect( hwnd, &rc );
		int nWidth = rc.right - rc.left;
		int nHeight = rc.bottom - rc.top;
		if( hdc != NULL && nWidth > 0 && nHeight > 0 )
		{
			HBRUSH hbrTrough = ::CreateSolidBrush( SFX_DARK_PROGRESS_BG );
			if( hbrTrough != NULL )
			{
				::FillRect( hdc, &rc, hbrTrough );
				::DeleteObject( hbrTrough );
			}
			PBRANGE range;
			range.iLow = 0;
			range.iHigh = 100;
			::SendMessageW( hwnd, PBM_GETRANGE, TRUE, (LPARAM)&range );
			int nPos = (int)::SendMessageW( hwnd, PBM_GETPOS, 0, 0 );
			int nSpan = range.iHigh - range.iLow;
			int nFill = 0;
			if( nSpan > 0 )
			{
				if( nPos < range.iLow ) nPos = range.iLow;
				if( nPos > range.iHigh ) nPos = range.iHigh;
				nFill = (int)( (LONGLONG)( nPos - range.iLow ) * nWidth / nSpan );
			}
			if( nFill > 0 )
			{
				RECT rcFill = rc;
				rcFill.right = rc.left + nFill;
				HBRUSH hbrFill = ::CreateSolidBrush( SFX_DARK_PROGRESS_FILL );
				if( hbrFill != NULL )
				{
					::FillRect( hdc, &rcFill, hbrFill );
					::DeleteObject( hbrFill );
				}
			}
			HPEN hpen = ::CreatePen( PS_SOLID, 1, SFX_DARK_BTN_BORDER );
			HGDIOBJ hOldPen = ::SelectObject( hdc, hpen );
			HGDIOBJ hOldBrush = ::SelectObject( hdc, ::GetStockObject( NULL_BRUSH ) );
			::Rectangle( hdc, 0, 0, nWidth, nHeight );
			::SelectObject( hdc, hOldBrush );
			::SelectObject( hdc, hOldPen );
			::DeleteObject( hpen );
		}
		::EndPaint( hwnd, &ps );
		return 0;
	}
	if( pOld != NULL )
		return ::CallWindowProcW( pOld, hwnd, uMsg, wParam, lParam );
	return ::DefWindowProcW( hwnd, uMsg, wParam, lParam );
}

static BOOL SfxDarkIsButton( UINT nCtlID )
{
	return ( nCtlID == SDC_BUTTON1 || nCtlID == SDC_BUTTON2 || nCtlID == SDC_EXTRACTPATHBROWSE ) ? TRUE : FALSE;
}

static BOOL SfxDarkDrawButton( LPDRAWITEMSTRUCT dis )
{
	if( dis == NULL || dis->CtlType != ODT_BUTTON || dis->hDC == NULL )
		return FALSE;
	if( SfxThemeIsDark() == FALSE || SfxDarkIsButton( dis->CtlID ) == FALSE )
		return FALSE;

	HDC hdc = dis->hDC;
	RECT rc = dis->rcItem;
	BOOL fDisabled = ( dis->itemState & (ODS_DISABLED|ODS_GRAYED) ) != 0;
	BOOL fPressed = ( dis->itemState & ODS_SELECTED ) != 0;
	LRESULT lrDef = ::SendMessage( ::GetParent( dis->hwndItem ), DM_GETDEFID, 0, 0 );
	BOOL fDefault = ( HIWORD( lrDef ) == DC_HASDEFID && (UINT)LOWORD( lrDef ) == dis->CtlID ) ? TRUE : FALSE;

	// corners outside the rounded shape show the dialog background
	::FillRect( hdc, &rc, SfxThemeBgBrush() );

	COLORREF crBg = fPressed ? SFX_DARK_BTN_BG_PRESS : SFX_DARK_BTN_BG;
	COLORREF crBorder = fDisabled ? SFX_DARK_BTN_BORDER_OFF :
			( fDefault ? SFX_DARK_BTN_ACCENT : SFX_DARK_BTN_BORDER );
	COLORREF crText = fDisabled ? SFX_DARK_BTN_TEXT_OFF : SFX_DARK_BTN_TEXT;

	HBRUSH hbrBtn = ::CreateSolidBrush( crBg );
	HPEN hpen = ::CreatePen( PS_SOLID, 1, crBorder );
	HGDIOBJ hOldBrush = ::SelectObject( hdc, hbrBtn );
	HGDIOBJ hOldPen = ::SelectObject( hdc, hpen );
	::RoundRect( hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8 );
	::SelectObject( hdc, hOldPen );
	::SelectObject( hdc, hOldBrush );
	::DeleteObject( hpen );
	::DeleteObject( hbrBtn );

	WCHAR szText[128];
	szText[0] = L'\0';
	::GetWindowTextW( dis->hwndItem, szText, 128 );
	if( szText[0] != L'\0' )
	{
		::SetBkMode( hdc, TRANSPARENT );
		::SetTextColor( hdc, crText );
		HFONT hFont = (HFONT)::SendMessage( dis->hwndItem, WM_GETFONT, 0, 0 );
		HGDIOBJ hOldFont = NULL;
		if( hFont != NULL )
			hOldFont = ::SelectObject( hdc, hFont );
		RECT rt = rc;
		::DrawTextW( hdc, szText, -1, &rt, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS );
		if( hOldFont != NULL )
			::SelectObject( hdc, hOldFont );
	}
	if( dis->CtlID == SDC_EXTRACTPATHBROWSE )
	{
		// the icon is painted here as well: after the folder picker closes the
		// button may be repainted without its window procedure subclass
		HICON hIcon = (HICON)::GetPropW( dis->hwndItem, SFX_BROWSE_ICON_PROP );
		if( hIcon != NULL )
		{
			int nIconCx = ::GetSystemMetrics( SM_CXSMICON );
			int nIconCy = ::GetSystemMetrics( SM_CYSMICON );
			::DrawIconEx( hdc, rc.left + ( rc.right - rc.left - nIconCx ) / 2,
					rc.top + ( rc.bottom - rc.top - nIconCy ) / 2,
					hIcon, nIconCx, nIconCy, 0, NULL, DI_NORMAL );
		}
	}
	if( ( dis->itemState & ODS_FOCUS ) != 0 && fDisabled == FALSE )
	{
		// keyboard focus: a rounded inner outline instead of the dotted rectangle
		RECT rf = rc;
		::InflateRect( &rf, -3, -3 );
		HPEN hpenFocus = ::CreatePen( PS_SOLID, 1, SFX_DARK_BTN_FOCUS );
		HGDIOBJ hOldPenF = ::SelectObject( hdc, hpenFocus );
		HGDIOBJ hOldBrushF = ::SelectObject( hdc, ::GetStockObject( NULL_BRUSH ) );
		::RoundRect( hdc, rf.left, rf.top, rf.right, rf.bottom, 6, 6 );
		::SelectObject( hdc, hOldBrushF );
		::SelectObject( hdc, hOldPenF );
		::DeleteObject( hpenFocus );
	}
	return TRUE;
}

static void SfxMakeButtonOwnerDraw( HWND hButton )
{
	if( hButton == NULL )
		return;
	LONG_PTR lStyle = ::GetWindowLongPtrW( hButton, GWL_STYLE );
	if( ( lStyle & BS_TYPEMASK ) == BS_OWNERDRAW )
		return;
	lStyle &= ~(LONG_PTR)0xFF;
	lStyle |= BS_OWNERDRAW;
	::SetWindowLongPtrW( hButton, GWL_STYLE, lStyle );
	::InvalidateRect( hButton, NULL, TRUE );
}

static void SfxApplyDarkControls( HWND hwndDlg )
{
	if( hwndDlg == NULL )
		return;
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_BUTTON1 ) );
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_BUTTON2 ) );
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_EXTRACTPATHBROWSE ) );
	HWND hProgress = ::GetDlgItem( hwndDlg, SDC_PROGRESS );
	if( hProgress != NULL )
	{
		WNDPROC pOld = (WNDPROC)::GetWindowLongPtrW( hProgress, GWLP_WNDPROC );
		if( pOld != NULL && pOld != SfxDarkProgressProc )
		{
			::SetWindowLongPtrW( hProgress, GWLP_USERDATA, (LONG_PTR)pOld );
			::SetWindowLongPtrW( hProgress, GWLP_WNDPROC, (LONG_PTR)SfxDarkProgressProc );
			::InvalidateRect( hProgress, NULL, TRUE );
		}
	}
}

BYTE CSfxDialog::m_DialogsTemplate[] = {
	0x01, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC8, 0x00, 0xC8, 0x80,
	0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x79, 0x00, 0x79, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x08, 0x00, 0x00, 0x00, 0x00, 0x01, 0x4D, 0x00, 0x53, 0x00, 0x20, 0x00, 0x53, 0x00, 0x68, 0x00,
	0x65, 0x00, 0x6C, 0x00, 0x6C, 0x00, 0x20, 0x00, 0x44, 0x00, 0x6C, 0x00, 0x67, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x50, 0x07, 0x00, 0x07, 0x00,
	0x14, 0x00, 0x14, 0x00, 0xB1, 0x04, 0x00, 0x00, 0xFF, 0xFF, 0x82, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x50, 0x24, 0x00, 0x07, 0x00,
	0x49, 0x00, 0x1A, 0x00, 0xB2, 0x04, 0x00, 0x00, 0xFF, 0xFF, 0x82, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x81, 0x40, 0x07, 0x00, 0x39, 0x00,
	0x51, 0x00, 0x0C, 0x00, 0xB6, 0x04, 0x00, 0x00, 0xFF, 0xFF, 0x81, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x01, 0x40, 0x5F, 0x00, 0x39, 0x00,
	0x13, 0x00, 0x0D, 0x00, 0xB7, 0x04, 0x00, 0x00, 0xFF, 0xFF, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x50, 0x07, 0x00, 0x64, 0x00,
	0x32, 0x00, 0x0E, 0x00, 0xB3, 0x04, 0x00, 0x00, 0xFF, 0xFF, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x50, 0x40, 0x00, 0x64, 0x00,
	0x32, 0x00, 0x0E, 0x00, 0xB4, 0x04, 0x00, 0x00, 0xFF, 0xFF, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x40, 0x07, 0x00, 0x29, 0x00,
	0x6B, 0x00, 0x08, 0x00, 0xB5, 0x04, 0x00, 0x00, 0xFF, 0xFF, 0x82, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x40, 0x07, 0x00, 0x4E, 0x00,
	0x6B, 0x00, 0x0A, 0x00, 0xB8, 0x04, 0x00, 0x00, 0x6D, 0x00, 0x73, 0x00, 0x63, 0x00, 0x74, 0x00,
	0x6C, 0x00, 0x73, 0x00, 0x5F, 0x00, 0x70, 0x00, 0x72, 0x00, 0x6F, 0x00, 0x67, 0x00, 0x72, 0x00,
	0x65, 0x00, 0x73, 0x00, 0x73, 0x00, 0x33, 0x00, 0x32, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};


POINT	CSfxDialog::m_ptCenter={0,0};
CSfxDialog * CSfxDialog::m_pActiveDialog = NULL;
HHOOK	CSfxDialog::m_hMouseHook = NULL;
HHOOK	CSfxDialog::m_hKeyboardHook = NULL;
BOOL	CSfxDialog::m_fTimedOut = FALSE;

CSfxDialog::CSfxDialog()
{
	m_hWnd = NULL;
	m_uType = 0;
	m_lpwszCaption = m_lpwszText = NULL;
	m_nCaptionWidthExtra = 24;
	m_uDlgResourceId = 0;
	m_hOwnFont = NULL;
	if( m_ptCenter.x == 0 && m_ptCenter.y == 0 )
	{
		m_ptCenter.x = ::GetSystemMetrics( SM_CXFULLSCREEN )/2;
		m_ptCenter.y = ::GetSystemMetrics( SM_CYFULLSCREEN )/2;
	}
}

CSfxDialog::~CSfxDialog()
{
}

void CSfxDialog::SetButtonTimerText()
{
	CSfxStringU strButtonText = m_strDefButtonText;
	WCHAR wszTimer[256];
	if( m_nTimer > 0 )
	{
		wsprintf( wszTimer, L" (%d%s)", m_nTimer, GetLanguageString(STR_SECONDS) );
		strButtonText += wszTimer;
	}
	SetDlgItemText( m_nDefButtonID, strButtonText );
}

LRESULT CALLBACK CSfxDialog::hookMouseProc( int code, WPARAM wParam, LPARAM lParam )
{
	static UINT uHookCodes[] = {
		WM_LBUTTONUP, WM_LBUTTONDOWN, WM_LBUTTONDBLCLK,
		WM_RBUTTONUP, WM_RBUTTONDOWN, WM_RBUTTONDBLCLK,
		WM_MBUTTONUP, WM_MBUTTONDOWN, WM_MBUTTONDBLCLK,
		0
	};
	if( m_pActiveDialog != NULL )
	{
		if( m_pActiveDialog->m_nTimer > 0 )
		{
			UINT * msg = uHookCodes;
			while( *msg != 0 )
			{
				if( *msg == wParam )
				{
					RECT rc;
					LPMOUSEHOOKSTRUCT lpmhs = (LPMOUSEHOOKSTRUCT)lParam;
					ScreenToClient( m_pActiveDialog->GetHwnd(), &lpmhs->pt );
					m_pActiveDialog->GetClientRect( &rc );
					if( PtInRect(&rc, lpmhs->pt) != FALSE )
						m_pActiveDialog->DisableTimer();
					break;
				}
				msg++;
			}
		}
		return CallNextHookEx( m_pActiveDialog->m_hMouseHook, code, wParam, lParam );
	}
	return FALSE;
}

LRESULT CALLBACK CSfxDialog::hookKeyboardProc( int code, WPARAM wParam, LPARAM lParam )
{
	if( m_pActiveDialog != NULL )
	{
		m_pActiveDialog->DisableTimer();
		return CallNextHookEx( m_pActiveDialog->m_hKeyboardHook, code, wParam, lParam );
	}
	return FALSE;
}

void CSfxDialog::SetButtonTimer( int nTimer )
{
	if( nTimer == 0 || m_hMouseHook != NULL || m_hKeyboardHook != NULL || m_pActiveDialog != NULL )
		return;
	UINT uButtonID = SDC_BUTTON1;
	if( nTimer < 0 )
	{
		uButtonID = SDC_BUTTON2;
		nTimer = -nTimer;
	}
	m_pActiveDialog = this;
	m_nTimer = nTimer;
	m_nDefButtonID = uButtonID;
	m_strDefButtonText = GetDlgItemText( uButtonID );
	SetButtonTimerText();
	SetDefaultButton( uButtonID );
	if( m_uDlgResourceId == 0 )
	{
		CSfxStringU str = GetDlgItemText( uButtonID );
		ResizeAndPositionButton( uButtonID, str );
	}
	SetTimer( GetHwnd(), 1, 1000, NULL );
}

void CSfxDialog::OnTimer()
{
	m_nTimer--;
	if( m_hMouseHook == NULL )
		m_hMouseHook = ::SetWindowsHookEx( WH_MOUSE, hookMouseProc, NULL, ::GetCurrentThreadId() );
	if( m_hKeyboardHook == NULL )
		m_hKeyboardHook = ::SetWindowsHookEx( WH_KEYBOARD, hookKeyboardProc, NULL, ::GetCurrentThreadId() );
	if( m_nTimer == 0 )
	{
		m_fTimedOut = TRUE;
		EndDialog( m_nDefButtonID == SDC_BUTTON2 ? FALSE : TRUE );
	}
	else
		SetButtonTimerText();
}

INT_PTR CALLBACK CSfxDialog::SfxDialogProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	CSfxDialog * pThis = (CSfxDialog *)::GetWindowLongPtr( hwnd, GWLP_USERDATA );

	if( pThis == NULL && uMsg == WM_INITDIALOG )
	{
		pThis = (CSfxDialog *)lParam;
		::SetWindowLongPtr( hwnd, GWLP_USERDATA, (LONG_PTR)pThis );
		pThis->m_hWnd = hwnd;
		pThis->m_hFont = (HFONT)::SendMessage( hwnd, WM_GETFONT, 0, 0 );
	}
	
	if( pThis != NULL )
		return pThis->DialogProc( uMsg, wParam, lParam );
	return 0;
}

void CSfxDialog::DisableTimer()
{
	if( m_nTimer == 0 )
		return;
	::KillTimer( GetHwnd(), 1 );
	m_nTimer = 0;
	SetButtonTimerText();
}

INT_PTR CSfxDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch( uMsg )
	{
	case WM_INITDIALOG:
		return OnInitDialog();
	case WM_DRAWITEM:
		if( m_uDlgResourceId == 0 && SfxDarkDrawButton( (LPDRAWITEMSTRUCT)lParam ) != FALSE )
			return TRUE;
		break;
	case WM_CTLCOLORDLG:
		if( m_uDlgResourceId == 0 )
			return (INT_PTR)SfxThemeBgBrush();
		break;
	case WM_ERASEBKGND:
		if( m_uDlgResourceId == 0 )
		{
			RECT rc;
			::GetClientRect( GetHwnd(), &rc );
			::FillRect( (HDC)wParam, &rc, SfxThemeBgBrush() );
			return 1;
		}
		break;
	case WM_CTLCOLORBTN:
		if( m_uDlgResourceId == 0 )
		{
			::SetBkColor( (HDC)wParam, SfxThemeBg() );
			::SetTextColor( (HDC)wParam, SfxThemeText() );
			return (INT_PTR)SfxThemeBgBrush();
		}
		break;
	case WM_CTLCOLOREDIT:
		if( m_uDlgResourceId == 0 )
		{
			::SetBkColor( (HDC)wParam, SfxThemeBg() );
			::SetTextColor( (HDC)wParam, SfxThemeText() );
			return (INT_PTR)SfxThemeBgBrush();
		}
		break;
	case WM_CTLCOLORSTATIC:
		if( m_uDlgResourceId == 0 )
		{
			if( SfxLinkIsAttached( (HWND)lParam ) != FALSE )
				::SetTextColor( (HDC)wParam,
					SfxThemeIsDark() ? RGB( 0x66, 0xAA, 0xFF ) : SfxLinkColor( (HWND)lParam ) );
			else
				::SetTextColor( (HDC)wParam, SfxThemeText() );
			::SetBkMode( (HDC)wParam, TRANSPARENT );
			::SetBkColor( (HDC)wParam, SfxThemeBg() );
			return (INT_PTR)SfxThemeBgBrush();
		}
		// HomePageUrl= : paint the footer as a link, with a hover shade
		if( SfxLinkIsAttached( (HWND)lParam ) != FALSE )
		{
			::SetTextColor( (HDC)wParam, SfxLinkColor( (HWND)lParam ) );
			::SetBkColor( (HDC)wParam, ::GetSysColor( COLOR_3DFACE ) );
			return (INT_PTR)::GetSysColorBrush( COLOR_3DFACE );
		}
		break;
	case WM_MOUSEMOVE:
		{
			// a SS_NOTIFY static passes mouse moves to the dialog
			HWND hwndHome = GetDlgItem( SDC_HOMEPAGE );
			if( SfxLinkIsAttached( hwndHome ) != FALSE )
			{
				POINT pt;
				RECT rc;
				::GetCursorPos( &pt );
				::GetWindowRect( hwndHome, &rc );
				if( ::PtInRect( &rc, pt ) != FALSE )
				{
					TRACKMOUSEEVENT tme;
					ZeroMemory( &tme, sizeof(tme) );
					tme.cbSize = sizeof(tme);
					tme.dwFlags = TME_LEAVE;
					tme.hwndTrack = GetHwnd();
					::TrackMouseEvent( &tme );
					SfxLinkSetHover( hwndHome, TRUE );
				}
				else
					SfxLinkSetHover( hwndHome, FALSE );
			}
		}
		break;
	case WM_MOUSELEAVE:
		{
			HWND hwndHome = GetDlgItem( SDC_HOMEPAGE );
			if( SfxLinkIsAttached( hwndHome ) != FALSE )
				SfxLinkSetHover( hwndHome, FALSE );
		}
		break;
	case WM_SETCURSOR:
		{
			HWND hwndHome = GetDlgItem( SDC_HOMEPAGE );
			if( SfxLinkIsAttached( hwndHome ) != FALSE )
			{
				POINT pt;
				RECT rc;
				::GetCursorPos( &pt );
				::GetWindowRect( hwndHome, &rc );
				if( ::PtInRect( &rc, pt ) != FALSE )
				{
					::SetCursor( ::LoadCursor( NULL, IDC_HAND ) );
					return TRUE;
				}
			}
		}
		break;
	case WM_COMMAND:
		OnCommand( LOWORD(wParam) );
		break;
	case WM_DESTROY:
		if( m_hMouseHook != NULL )
		{
			::UnhookWindowsHookEx( m_hMouseHook );
			m_hMouseHook = NULL;
		}
		if( m_hKeyboardHook != NULL )
		{
			::UnhookWindowsHookEx( m_hKeyboardHook );
			m_hKeyboardHook = NULL;
		}
		m_pActiveDialog = NULL;
		OnDestroy();
		break;
	case WM_TIMER:
		OnTimer();
		break;
	}
	return 0;
}

void CSfxDialog::OnDestroy()
{
	if( m_hOwnFont != NULL )
	{
		::DeleteObject( m_hOwnFont );
		m_hOwnFont = NULL;
	}
	// save center
	RECT rc;
	GetWindowRect( GetHwnd(), &rc );
	m_ptCenter.x = (rc.right-rc.left)/2+rc.left;
	m_ptCenter.y = (rc.bottom-rc.top)/2+rc.top;
	m_hWnd = NULL;
}
void CSfxDialog::OnCommand( int nControlID )
{
	switch( nControlID )
	{
	case SDC_BUTTON1:
		OnOK();
		break;
	case IDCANCEL:
	case SDC_BUTTON2:
		OnCancel();
		break;
	case SDC_BACK:
		fUseBackward = true;
		EndDialog(FALSE);
		break;
	case SDC_HOMEPAGE:
		// plain text footer: the static is created with SS_NOTIFY.
		// the RTF footer becomes a rich edit and opens the link from its own
		// window procedure - otherwise every EN_* notification would open it again
		{
			HWND hwndCtl = GetDlgItem( SDC_HOMEPAGE );
			char szClassName[64];
			szClassName[0] = '\0';
			if( hwndCtl != NULL &&
					::GetClassNameA( hwndCtl, szClassName, 64 ) != 0 &&
					lstrcmpiA( szClassName, "STATIC" ) == 0 )
			{
				// HomePageUrl= : the target lives in the config, not in the label
				LPCWSTR lpwszUrl = GetTextConfigValue( CFG_HOMEPAGEURL );
				if( lpwszUrl != NULL && lpwszUrl[0] != L'\0' )
					SfxOpenUrl( lpwszUrl );
				else
					SfxOpenUrlFromWindow( hwndCtl );
			}
		}
		break;
	}
}

void CSfxDialog::OnCancel()
{
	CSfxDialog_CancelPrompt	CancelPromptDlg;
	if( CancelPromptDlg.IsCancel( this ) != FALSE )
		EndDialog(FALSE);
}

void CSfxDialog::SetDefaultButton( int nButtonID )
{
	BOOL fDark = ( m_uDlgResourceId == 0 && SfxThemeIsDark() != FALSE ) ? TRUE : FALSE;
	if( fDark == FALSE )
	{
		SendDlgItemMessage( SDC_BUTTON1, BM_SETSTYLE, BS_PUSHBUTTON, TRUE );
		SendDlgItemMessage( SDC_BUTTON2, BM_SETSTYLE, BS_PUSHBUTTON, TRUE );
	}
	SendMessage( DM_SETDEFID, nButtonID, 0 );
	// owner-drawn buttons must keep BS_OWNERDRAW: the default one is marked
	// by an accent border in SfxDarkDrawButton (via DM_GETDEFID)
	if( fDark == FALSE )
		SendDlgItemMessage( nButtonID, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE );
	SetFocus( GetDlgItem(nButtonID) );
	if( fDark != FALSE )
	{
		HWND hButton1 = GetDlgItem( SDC_BUTTON1 );
		HWND hButton2 = GetDlgItem( SDC_BUTTON2 );
		if( hButton1 != NULL ) ::InvalidateRect( hButton1, NULL, TRUE );
		if( hButton2 != NULL ) ::InvalidateRect( hButton2, NULL, TRUE );
	}
}

BOOL CSfxDialog::CalculateTitleSize( LPCWSTR lpwszText, LPSIZE size )
{
	BOOL	Ret = FALSE;

	RECT	rc;
	NONCLIENTMETRICS	ncm;
	ncm.cbSize = sizeof(ncm);
	if( SystemParametersInfo( SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0 ) != FALSE )
	{
		int nTitleWidth = ncm.iCaptionWidth + m_nCaptionWidthExtra - (SDM_BORDER_LEFT+SDM_BORDER_RIGHT);
		if( (GUIFlags&GUIFLAGS_NO_TITLE_ICON) == 0 )
			nTitleWidth += ::GetSystemMetrics( SM_CXSMICON );

		HFONT hTitleFont = ::CreateFontIndirect( &ncm.lfCaptionFont );
		if( hTitleFont != NULL )
		{
			if( CalculateTextRect( lpwszText, &rc, hTitleFont, DT_LEFT|DT_NOPREFIX|DT_SINGLELINE|DT_EXPANDTABS ) != FALSE )
			{
				nTitleWidth += rc.right;
				Ret = TRUE;
			}
			::DeleteObject( hTitleFont );
		}
		size->cx = nTitleWidth;
		size->cy = ncm.iCaptionHeight;
	}

	return Ret;
}

void CSfxDialog::CalculateDialogSize()
{
	int cx, cy;
	cx = cy = 0;
	m_rcText.left = m_rcText.top = m_rcText.right = m_rcText.bottom = 0;

	if( m_fUseIcon != FALSE )
	{
		cx += ::GetSystemMetrics(SM_CXICON) + SDM_ICON_TO_TEXT_SPACING + SDM_ICON_OFFSET_CX;
		cy += ::GetSystemMetrics(SM_CYICON) + SDM_ICON_OFFSET_CY;
	}

	// dialog text
	if( CalculateTextRect( m_lpwszText, &m_rcText, m_hFont, DT_LEFT|DT_NOPREFIX|DT_WORDBREAK|DT_EXPANDTABS ) != FALSE )
	{
		cx += m_rcText.right;
		if( m_rcText.bottom > cy )
			cy = m_rcText.bottom;
	}

	// title
	SIZE	sizeTitle;
	if( CalculateTitleSize( m_lpwszCaption, &sizeTitle ) != FALSE )
	{
		// the caption height is added later by AdjustWindowRectEx
		if( sizeTitle.cx > cx )
			cx = sizeTitle.cx;
	}

	RECT	rc;
	cx += SDM_BORDER_LEFT + SDM_BORDER_RIGHT;
	GetDlgItemRect( SDC_BUTTON1, &rc );
	cy += SDM_BORDER_TOP + SDM_BORDER_BOTTOM + SDM_BUTTONS_CY_SPACING + (rc.bottom-rc.top);

	// never let the dialog leave the visible work area
	RECT rcWork;
	::SystemParametersInfo( SPI_GETWORKAREA, 0, &rcWork, 0 );
	int nMaxCx = (rcWork.right - rcWork.left) - 40;
	int nMaxCy = (rcWork.bottom - rcWork.top) - 60;
	if( nMaxCx > 0 && cx > nMaxCx ) cx = nMaxCx;
	if( nMaxCy > 0 && cy > nMaxCy ) cy = nMaxCy;

	m_dlgSize.cx = cx;
	m_dlgSize.cy = cy;
}

void CSfxDialog::SetDialogPos()
{
	if( GetParent(GetHwnd()) == NULL )
	{
		RECT	rc;
		GetWindowRect( GetHwnd(), &rc );
		SetWindowPos( GetHwnd(), NULL,
						m_ptCenter.x-(rc.right-rc.left)/2, m_ptCenter.y-(rc.bottom-rc.top)/2,
						0,0, SWP_NOZORDER|SWP_NOSIZE );
	}
}
void CSfxDialog::ApplyModernFont()
{
	NONCLIENTMETRICS ncm;
	ncm.cbSize = sizeof( ncm );
	if( ::SystemParametersInfo( SPI_GETNONCLIENTMETRICS, sizeof( ncm ), &ncm, 0 ) == FALSE )
		return;
	HFONT hFont = ::CreateFontIndirect( &ncm.lfMessageFont );
	if( hFont == NULL )
		return;
	m_hOwnFont = hFont;
	m_hFont = hFont;
	::SendMessage( GetHwnd(), WM_SETFONT, (WPARAM)hFont, TRUE );
	HWND hwndChild = ::GetWindow( GetHwnd(), GW_CHILD );
	while( hwndChild != NULL )
	{
		::SendMessage( hwndChild, WM_SETFONT, (WPARAM)hFont, TRUE );
		hwndChild = ::GetWindow( hwndChild, GW_HWNDNEXT );
	}
}

void CSfxDialog::ApplyRoundedCorners()
{
	// Windows 11: round the dialog corners through DWM; older systems ignore it
	typedef HRESULT (WINAPI * DwmSetWindowAttributeProc)( HWND, DWORD, LPCVOID, DWORD );
	HMODULE hDwm = ::LoadLibraryW( L"dwmapi.dll" );
	if( hDwm == NULL )
		return;
	DwmSetWindowAttributeProc pfn = (DwmSetWindowAttributeProc)::GetProcAddress( hDwm, "DwmSetWindowAttribute" );
	if( pfn != NULL )
	{
		DWORD nPreference = 2; // DWMWCP_ROUND
		pfn( GetHwnd(), 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &nPreference, sizeof( nPreference ) );
		// only the base dialogs use the dark theme; resource dialogs stay light,
		// so their title bar must stay light as well
		BOOL fDark = ( m_uDlgResourceId == 0 && SfxThemeIsDark() != FALSE ) ? TRUE : FALSE;
		pfn( GetHwnd(), 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &fDark, sizeof( fDark ) );
		pfn( GetHwnd(), 19 /*same attribute on 1809-1909*/, &fDark, sizeof( fDark ) );
	}
	::FreeLibrary( hDwm );
}

BOOL CSfxDialog::OnInitDialog()
{
	fUseBackward = false;
	if( m_uDlgResourceId == 0 )
	{
		ApplyModernFont();
		SfxThemeApplyToWindow( GetHwnd() );
	}
	ApplyRoundedCorners();
	if( (GUIFlags&GUIFLAGS_NO_TITLE_ICON) == 0 )
	{
		HICON hBigIcon = ::LoadIcon( ::GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_7ZSFX) );
		HICON hSmallIcon = (HICON)::LoadImage( ::GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_7ZSFX), IMAGE_ICON,
												GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0 );
		if( hSmallIcon == NULL ) hSmallIcon = hBigIcon;
		SendMessage( WM_SETICON, ICON_BIG, (LPARAM)hBigIcon );
		SendMessage( WM_SETICON, ICON_SMALL, (LPARAM)hSmallIcon );
	}

	if( GUIFlags&GUIFLAGS_ALLOW_AMPERSAND )
	{
		::SetWindowLongPtr( GetDlgItem(SDC_TEXT), GWL_STYLE, ::GetWindowLongPtr(GetDlgItem(SDC_TEXT),GWL_STYLE)|SS_NOPREFIX );
		::SetWindowLongPtr( GetDlgItem(SDC_TEXT2), GWL_STYLE, ::GetWindowLongPtr(GetDlgItem(SDC_TEXT2),GWL_STYLE)|SS_NOPREFIX );
	}

	SetDlgItemText( SDC_TEXT, m_lpwszText );
	SetCaption( m_lpwszCaption );

	switch( m_uType&SD_BUTTONS_MASK )
	{
	case SD_YESNO:
		SetButtonText( SDC_BUTTON1, GetLanguageString(STR_BUTTON_YES) );
		SetButtonText( SDC_BUTTON2, GetLanguageString(STR_BUTTON_NO) );
		break;
	case SD_OK:
		SetButtonText( SDC_BUTTON1, GetLanguageString(STR_BUTTON_OK) );
		ShowControl( SDC_BUTTON2, FALSE );
		break;
	case SD_CANCEL:
		SetButtonText( SDC_BUTTON2, GetLanguageString(STR_BUTTON_CANCEL) );
		ShowControl( SDC_BUTTON1, FALSE );
		SetDefaultButton( SDC_BUTTON2 );
		break;
	case SD_OKCANCEL:
		SetButtonText( SDC_BUTTON1, GetLanguageString(STR_BUTTON_OK) );
		SetButtonText( SDC_BUTTON2, GetLanguageString(STR_BUTTON_CANCEL) );
		break;
	}

	// HomePageUrl=/HomePageText= : the footer shows a label, the link stays hidden.
	// It must be done before the RTF conversion below, so the footer stays a static
	// (a rich edit would allow selecting the text)
	LPCWSTR lpwszHomeUrl = GetTextConfigValue( CFG_HOMEPAGEURL );
	if( lpwszHomeUrl != NULL && lpwszHomeUrl[0] != L'\0' )
	{
		LPCWSTR lpwszHomeText = GetTextConfigValue( CFG_HOMEPAGETEXT );
		if( lpwszHomeText == NULL || lpwszHomeText[0] == L'\0' )
			lpwszHomeText = lpwszHomeUrl;
		SetDlgItemText( SDC_HOMEPAGE, lpwszHomeText );
	}

	if( m_uDlgResourceId != 0 )
	{
		HWND hwndChild=GetWindow(m_hWnd,GW_CHILD);
		while( hwndChild != NULL )
		{
			ReplaceVariablesInWindow( hwndChild );
			hwndChild = GetWindow(hwndChild,GW_HWNDNEXT);
		}

#ifdef _SFX_USE_RTF_CONTROL
		{
			hwndChild=GetWindow(m_hWnd,GW_CHILD);
			while( hwndChild != NULL )
			{
				if( RecreateAsRichEdit( hwndChild ) != NULL )
					hwndChild=GetWindow(m_hWnd,GW_CHILD);
				else
					hwndChild = GetWindow(hwndChild,GW_HWNDNEXT);
			}
		}
#endif // _SFX_USE_RTF_CONTROL
#ifdef _SFX_USE_IMAGES
		{
			HWND hwndChild=GetWindow(m_hWnd,GW_CHILD);
			while( hwndChild != NULL )
			{
				SetDlgControlImage( hwndChild );
				hwndChild = GetWindow(hwndChild,GW_HWNDNEXT);
			}
		}
#endif // _SFX_USE_IMAGES
		if( (GUIFlags&GUIFLAGS_XPSTYLE) == 0 )
			DisableXPStyles();
		// HomePageUrl= : the footer gets the look and the behaviour of a link
		if( lpwszHomeUrl != NULL && lpwszHomeUrl[0] != L'\0' )
			SfxLinkAttach( GetDlgItem( SDC_HOMEPAGE ) );
		SetDialogPos();
		return FALSE;
	}
	
	// icon
	HICON	hIcon = NULL;
	switch( m_uType&SD_ICON_MASK )
	{
	case SD_ICONMODULE:
		hIcon = ::LoadIcon( ::GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_7ZSFX) );
		break;
	case SD_ICONQUESTION:
		hIcon = ::LoadIcon( NULL, IDI_QUESTION );
		break;
	case SD_ICONSTOP:
		hIcon = ::LoadIcon( NULL, IDI_ERROR );
		break;
	case SD_ICONINFORMATION:
		hIcon = ::LoadIcon( NULL, IDI_INFORMATION );
		break;
#ifdef _SFX_USE_WARNINGS
	case SD_ICONWARNING:
		hIcon = ::LoadIcon( NULL, IDI_WARNING );
		break;
#endif // _SFX_USE_WARNINGS
	}
	if( hIcon != NULL )
	{
		m_fUseIcon = TRUE;
		::SendMessage( GetDlgItem(SDC_ICON), STM_SETIMAGE, IMAGE_ICON, (LPARAM)hIcon );
	}
	else
	{
		m_fUseIcon = FALSE;
		ShowControl( SDC_ICON, FALSE );
	}

	if( (GUIFlags&GUIFLAGS_XPSTYLE) == 0 )
		DisableXPStyles();

	CalculateDialogSize();
	ResizeAndPosition();
	SetDialogPos();
	if( SfxThemeIsDark() != FALSE )
		SfxApplyDarkControls( GetHwnd() );
	
	return FALSE;
}

void CSfxDialog::SetWindowText( HWND hwnd, LPCWSTR lpwszText )
{
	::SetWindowText( hwnd, lpwszText );
	ReplaceVariablesInWindow( hwnd );
}

void CSfxDialog::GetDlgItemRect( int nIDItem, LPRECT rc )
{
	GetChildRect( ::GetDlgItem(GetHwnd(),nIDItem), rc );
}

INT_PTR CSfxDialog::Show( UINT uType, LPCWSTR lpwszCaption, LPCWSTR lpwszText, HWND hwndParent /* = NULL  */ )
{
	if( lpwszCaption == NULL || lpwszText == NULL )
		return FALSE;
	CSfxStringU ustrText = lpwszText;
	CSfxStringU ustrCaption = lpwszCaption;
	ReplaceVariablesEx( ustrText );
	ReplaceVariablesEx( ustrCaption );
	m_uType = uType;
	m_lpwszCaption = ustrCaption;
	m_lpwszText = ustrText;
	return ShowImpl( hwndParent );
}

BOOL CSfxDialog::ShowControl( int nControlID, BOOL fShow )
{
	if( m_uDlgResourceId == 0 )
	{
		HWND hwndContfol = GetDlgItem( nControlID );
		if( hwndContfol == NULL )
			return FALSE;
		return ::ShowWindow( hwndContfol, (fShow == FALSE) ? SW_HIDE: SW_SHOW );
	}
	return TRUE;
}

BOOL CSfxDialog::CalculateTextRect(LPCWSTR lpwszText, LPRECT lpRect, HFONT hFont, UINT uFormat)
{
	BOOL bRet = FALSE;
	HDC hDC = ::GetDC( GetHwnd() );
	if( hDC != NULL )
	{
#ifdef _DEBUG
//		CSfxStringA SfxUnicodeStringToMultiByte( const CSfxStringU &srcString, UINT codePage );
		CSfxStringA tmp = SfxUnicodeStringToMultiByte( CSfxStringU(lpwszText), CP_ACP );
#endif // _DEBUG
		RECT rcWork;
		::SystemParametersInfo( SPI_GETWORKAREA, 0, &rcWork, 0 );
		int nWorkW = rcWork.right - rcWork.left;
		int nWorkH = rcWork.bottom - rcWork.top;
		// comfortable reading width: long texts wrap instead of stretching the dialog off screen
		int nMaxWindowWidth = nWorkW - 160;
		if( nMaxWindowWidth > 560 )
			nMaxWindowWidth = 560;
		if( nMaxWindowWidth < 280 )
			nMaxWindowWidth = 280;
		if( nMaxWindowWidth > nWorkW - 80 )
			nMaxWindowWidth = nWorkW - 80;
		int nMaxWindowHeight = nWorkH - 180;
		if( nMaxWindowHeight < 120 )
			nMaxWindowHeight = 120;
		lpRect->left = lpRect->top = lpRect->bottom = 0;
		lpRect->right = nMaxWindowWidth;
		HFONT hOldFont = (HFONT)::SelectObject( hDC, hFont );
		bRet = (::DrawText( hDC, lpwszText, -1, lpRect, uFormat|DT_CALCRECT ) > 0) ? TRUE : FALSE;
		if( nMaxWindowWidth < lpRect->right )
			lpRect->right = nMaxWindowWidth;
		if( nMaxWindowHeight < lpRect->bottom )
			lpRect->bottom = nMaxWindowHeight;
		::SelectObject( hDC, hOldFont );
		::ReleaseDC( GetHwnd(), hDC );
	}
	return bRet;
}

void CSfxDialog::SetDlgItemPos( int nItemID, int x, int y, int cx, int cy, UINT uFlags )
{
	SetWindowPos( GetDlgItem(nItemID), NULL, x, y, cx, cy, uFlags|SWP_NOZORDER );
}

void CSfxDialog::SetButtonText( int nButtonID, LPCWSTR lpwszText )
{
	if( GetWindowTextLength( GetDlgItem(nButtonID) ) == 0 )
		SetDlgItemText( nButtonID, lpwszText );
}

void CSfxDialog::ResizeAndPosition()
{
	RECT	rc;

	int nOneButtonID = 0;
	int nButton1width, nButton2width;
	int nButtonsWidth, nButtonsHeight;
	nButton1width = nButton2width = nButtonsWidth = 0;
	if( (::GetWindowLongPtr( GetDlgItem(SDC_BUTTON1), GWL_STYLE ) & WS_VISIBLE) != FALSE )
	{
		GetDlgItemRect( SDC_BUTTON1, &rc );
		nButton1width = rc.right-rc.left;
		nButtonsHeight = rc.bottom - rc.top;
		nOneButtonID = SDC_BUTTON1;
	}
	if( (::GetWindowLongPtr( GetDlgItem(SDC_BUTTON2), GWL_STYLE ) & WS_VISIBLE) != FALSE )
	{
		GetDlgItemRect( SDC_BUTTON2, &rc );
		nButton2width = rc.right-rc.left;
		nButtonsHeight = rc.bottom - rc.top;
		nOneButtonID = SDC_BUTTON2;
	}
	if( nButton1width > 0 && nButton2width > 0 )
	{
		if( nButton2width > nButton1width )
			nButton1width = nButton2width;
		else
			nButton2width = nButton1width;
	}
	if( nButton1width != 0 && nButton1width < 84 )
		nButton1width = 84;
	if( nButton2width != 0 && nButton2width < 84 )
		nButton2width = 84;
	if( nButtonsHeight < 28 )
		nButtonsHeight = 28;
	if( nOneButtonID != 0 )
	{
		if( nButton1width != 0 && nButton2width != 0 )
		{
			// 2 buttons
			nButtonsWidth = nButton1width + nButton2width + SDM_BUTTONS_CX_SPACING;
		}
		else
		{
			// 1 button
			nButtonsWidth = (nButton1width == 0) ? nButton2width : nButton1width;
		}
	}
	nButtonsWidth += (SDM_BORDER_LEFT + SDM_BORDER_RIGHT);
	if( nButtonsWidth > m_dlgSize.cx )
		m_dlgSize.cx = nButtonsWidth;
	nButtonsWidth -= (SDM_BORDER_LEFT + SDM_BORDER_RIGHT);

	RECT rcWork;
	::SystemParametersInfo( SPI_GETWORKAREA, 0, &rcWork, 0 );
	// m_dlgSize is the client size: convert it into the outer window size
	RECT rcWin;
	rcWin.left = 0; rcWin.top = 0;
	rcWin.right = m_dlgSize.cx; rcWin.bottom = m_dlgSize.cy;
	::AdjustWindowRectEx( &rcWin,
			(DWORD)::GetWindowLongPtr( GetHwnd(), GWL_STYLE ), FALSE,
			(DWORD)::GetWindowLongPtr( GetHwnd(), GWL_EXSTYLE ) );
	int nWinWidth = rcWin.right - rcWin.left;
	int nWinHeight = rcWin.bottom - rcWin.top;
	int x = rcWork.left + ((rcWork.right - rcWork.left) - nWinWidth) / 2;
	int y = rcWork.top + ((rcWork.bottom - rcWork.top) - nWinHeight) / 2;
	if( x < rcWork.left ) x = rcWork.left;
	if( y < rcWork.top ) y = rcWork.top;
	HWND hwndParent;
	if( (hwndParent = GetParent(GetHwnd())) != NULL )
	{
		::GetClientRect( hwndParent, &rc );
		::ClientToScreen( hwndParent, (LPPOINT)(&rc.left) );
		::ClientToScreen( hwndParent, (LPPOINT)(&rc.right) );
		x = rc.left; y = rc.top;
		if( (rc.right-rc.left) > nWinWidth )
			x += ((rc.right-rc.left-nWinWidth)/2);
		if( (rc.bottom-rc.top) > nWinHeight )
			y += ((rc.bottom-rc.top-nWinHeight)/2);

		x += SDM_PARENT_OFFSET_X;
		y += SDM_PARENT_OFFSET_Y;
	}
	::SetWindowPos( GetHwnd(), NULL, x, y, nWinWidth, nWinHeight, SWP_NOZORDER );
	
	if( m_fUseIcon != FALSE )
	{
		SetDlgItemPos( SDC_ICON, SDM_BORDER_LEFT+SDM_ICON_OFFSET_CX, SDM_BORDER_TOP+SDM_ICON_OFFSET_CY, 0,0, SWP_NOSIZE );
		GetDlgItemRect( SDC_ICON, &rc );
		rc.bottom -= (rc.top-SDM_ICON_OFFSET_CY);
		int nTextTop = (m_rcText.bottom < rc.bottom) ? ((rc.bottom-m_rcText.bottom)/2) : 0;
//		SetDlgItemPos( SDC_TEXT, rc.right+SDM_ICON_TO_TEXT_SPACING, nTextTop+SDM_BORDER_TOP, m_rcText.right+SDM_BORDER_RIGHT-1, m_rcText.bottom+1, 0 );
		SetDlgItemPos( SDC_TEXT, rc.right+SDM_ICON_TO_TEXT_SPACING, nTextTop+SDM_BORDER_TOP, m_rcText.right+1, m_rcText.bottom+1, 0 );
	}
	else
	{
//		SetDlgItemPos( SDC_TEXT, SDM_BORDER_LEFT, SDM_BORDER_TOP, m_rcText.right+SDM_BORDER_RIGHT-1, m_rcText.bottom+1, 0 );
		SetDlgItemPos( SDC_TEXT, SDM_BORDER_LEFT, SDM_BORDER_TOP, m_rcText.right+1, m_rcText.bottom+1, 0 );
	}

	// Reposition button(s): modern right-aligned row at the bottom
	if( nOneButtonID != 0 )
	{
		GetClientRect( &rc );
		int nBtnY = rc.bottom - SDM_BORDER_BOTTOM - nButtonsHeight;
		if( nBtnY < 0 ) nBtnY = 0;
		if( nButton1width != 0 && nButton2width != 0 )
		{
			// 2 buttons
			int nBtnX = rc.right - SDM_BORDER_RIGHT - nButtonsWidth;
			if( nBtnX < SDM_BORDER_LEFT ) nBtnX = SDM_BORDER_LEFT;
			SetDlgItemPos( SDC_BUTTON1, nBtnX, nBtnY, nButton1width, nButtonsHeight, 0 );
			SetDlgItemPos( SDC_BUTTON2, nBtnX + nButton1width + SDM_BUTTONS_CX_SPACING, nBtnY, nButton2width, nButtonsHeight, 0 );
		}
		else
		{
			// 1 button
			int nW = (nButton1width == 0) ? nButton2width : nButton1width;
			int nBtnX = rc.right - SDM_BORDER_RIGHT - nW;
			if( nBtnX < SDM_BORDER_LEFT ) nBtnX = SDM_BORDER_LEFT;
			SetDlgItemPos( nOneButtonID, nBtnX, nBtnY, nW, nButtonsHeight, 0 );
		}
	}
}

void CSfxDialog::ResizeAndPositionButton( int nButtonID, LPCWSTR lpwszText )
{
	RECT	rc1;
	RECT	rc2;
	if( CalculateTextRect( lpwszText, &rc1, m_hFont, DT_SINGLELINE ) != FALSE )
	{
		rc1.right += 32;
		GetDlgItemRect( nButtonID, &rc2 );
		if( (rc2.right-rc2.left) < rc1.right )
		{
			if( m_uDlgResourceId == 0 )
			{
				int nExtra = (rc1.right-rc2.right+rc2.left+1)/2;
				SetDlgItemPos( nButtonID, rc2.left-nExtra, rc2.top, (rc2.right-rc2.left+nExtra*2), rc2.bottom-rc2.top, 0 );
			}
			else
			{
				// resource dialog: keep the right edge and grow to the left inside
				// the window; disabled neighbours on the same row that would be
				// overlapped are hidden (otherwise a long caption covers them)
				HWND hwndButton = GetDlgItem( nButtonID );
				RECT rcClient;
				GetClientRect( &rcClient );
				int nRight = rc2.right;
				int nWidth = rc1.right;
				int nMaxW = nRight - rcClient.left - 8;
				if( nWidth > nMaxW ) nWidth = nMaxW;
				if( nWidth < (rc2.right-rc2.left) )
					nWidth = rc2.right - rc2.left;
				int nLeft = nRight - nWidth;
				HWND hwndChild = ::GetWindow( GetHwnd(), GW_CHILD );
				while( hwndChild != NULL )
				{
					if( hwndChild != hwndButton )
					{
						int nCtlID = ::GetDlgCtrlID( hwndChild );
						if( ( nCtlID == SDC_BUTTON1 || nCtlID == SDC_BUTTON2 || nCtlID == SDC_BACK ) &&
								( ::GetWindowLongPtr( hwndChild, GWL_STYLE ) & WS_VISIBLE ) != 0 &&
								::IsWindowEnabled( hwndChild ) == FALSE )
						{
							RECT rcSibling;
							GetChildRect( hwndChild, &rcSibling );
							if( rcSibling.right > nLeft && rcSibling.left < nRight &&
									rcSibling.bottom > rc2.top && rcSibling.top < rc2.bottom )
								::ShowWindow( hwndChild, SW_HIDE );
						}
					}
					hwndChild = ::GetWindow( hwndChild, GW_HWNDNEXT );
				}
				SetDlgItemPos( nButtonID, nLeft, rc2.top, nWidth, rc2.bottom-rc2.top, 0 );
			}
		}
	}
}

void CSfxDialog::DisableXPStyles()
{
	typedef HRESULT (WINAPI * SetWindowTheme_Proc)(HWND, LPCWSTR, LPCWSTR);
	SetWindowTheme_Proc	procSetWindowTheme;

	HWND hwnd;
	HMODULE	hThemeDll = LoadLibraryA( "uxtheme" );
	if( hThemeDll != NULL &&
			(procSetWindowTheme = (SetWindowTheme_Proc)::GetProcAddress(hThemeDll,"SetWindowTheme")) != NULL &&
				(hwnd = ::GetWindow(GetHwnd(), GW_CHILD)) != NULL )
	{
		do {
			procSetWindowTheme( hwnd, L" ", L" " );
		} while( (hwnd = ::GetWindow(hwnd,GW_HWNDNEXT)) != NULL );
	}
}

INT_PTR CSfxDialog::ShowImpl( HWND hwndParent )
{
	BYTE LocalDlgTemplate[sizeof(m_DialogsTemplate)];
	memcpy( LocalDlgTemplate, m_DialogsTemplate, sizeof(m_DialogsTemplate) );
	NONCLIENTMETRICS	ncm;
	ncm.cbSize = sizeof(ncm);
	if( SystemParametersInfo( SPI_GETNONCLIENTMETRICS, 0, &ncm, 0 ) != FALSE )
	{
		HDC hdc = ::GetDC( NULL );
		int nHeight = -MulDiv( ncm.lfMessageFont.lfHeight, 72, GetDeviceCaps(hdc, LOGPIXELSY) );
		::ReleaseDC( NULL, hdc );
		*((LPWORD)(LocalDlgTemplate+32)) = (WORD)nHeight;
		*((LPWORD)(LocalDlgTemplate+34)) = (WORD)ncm.lfMessageFont.lfWeight;
		*((LPBYTE)(LocalDlgTemplate+36)) = ncm.lfMessageFont.lfItalic;
	}
	// new
	HMODULE hRsrcModule = GetModuleHandle(NULL);
	LPCDLGTEMPLATE lpDlgTemplate = NULL;
	if( m_uDlgResourceId != 0 )
	{
#ifdef _SFX_USE_LANG
		lpDlgTemplate = (LPCDLGTEMPLATE)LoadInterfaceResource( (LPCSTR)RT_DIALOG, MAKEINTRESOURCEA(m_uDlgResourceId) );
#else
		HRSRC hRsrc = FindResourceA( hRsrcModule, MAKEINTRESOURCEA(m_uDlgResourceId), (LPCSTR)RT_DIALOG );
		if( hRsrc != NULL )
		{
			HGLOBAL hGb = LoadResource( hRsrcModule, hRsrc );
			if( hGb != NULL )
			{
				lpDlgTemplate = (LPCDLGTEMPLATE)LockResource( hGb );
			}
		}
#endif // _SFX_USE_LANG
	}
	if( lpDlgTemplate == NULL )
	{
		lpDlgTemplate = (LPCDLGTEMPLATE)LocalDlgTemplate;
		m_uDlgResourceId = 0;
	}
	SfxThemeInit();
	return DialogBoxIndirectParam( hRsrcModule, lpDlgTemplate, hwndParent, SfxDialogProc, (LPARAM)this );
}

void CSfxDialog::SetCaption( LPCWSTR lpwszCaption )
{
	CSfxStringU ustrCaption;
	while( *lpwszCaption != L'\0' )
	{
		if( *lpwszCaption < ' ' )
			ustrCaption += L' ';
		else
			ustrCaption += *lpwszCaption;
		lpwszCaption++;
	}
	SetWindowText( GetHwnd(), ustrCaption );
}
/*--------------------------------------------------------------------------*/
// CSfxDialog_BeginPromptClassic
/*--------------------------------------------------------------------------*/
#ifdef _SFX_USE_BEGINPROMPTTIMEOUT
BOOL CSfxDialog_BeginPromptClassic::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	SetButtonTimer( BeginPromptTimeout );
	if( m_uDlgResourceId == 0 )
		ResizeAndPosition();
	return FALSE;
}
#endif // _SFX_USE_BEGINPROMPTTIMEOUT
/*--------------------------------------------------------------------------*/
// CSfxDialog_Error
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_Error::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	MessageBeep( MB_ICONHAND );
	return FALSE;
}

#ifdef _SFX_USE_WARNINGS
/*--------------------------------------------------------------------------*/
// CSfxDialog_Warning
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_Warning::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	SetDefaultButton( SDC_BUTTON2 );
	MessageBeep( MB_ICONEXCLAMATION );
	return FALSE;
}
#endif // _SFX_USE_WARNINGS

/*--------------------------------------------------------------------------*/
// CSfxDialog_CancelPrompt
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_CancelPrompt::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	SetDefaultButton( SDC_BUTTON2 );
	MessageBeep( MB_ICONEXCLAMATION );
	return FALSE;
}

BOOL CSfxDialog_CancelPrompt::IsCancel( CSfxDialog * pParent )
{
	if( (GUIFlags&GUIFLAGS_CONFIRM_CANCEL) == 0 )
		return TRUE;
#ifdef _SFX_USE_TEST
	if( pParent != NULL && TSD_Flags.IsEmpty() == false )
		return TRUE;
#endif // _SFX_USE_TEST
	return (BOOL)CSfxDialog::Show( SD_YESNO|SD_ICONQUESTION, lpwszTitle, lpwszCancelPrompt, (pParent == NULL) ? NULL : pParent->GetHwnd() );
}


/*--------------------------------------------------------------------------*/
// CSfxDialog_ExtractPath
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_ExtractPath::OnInitDialog()
{
	BOOL	retValue;
	RECT	rc;
	GetDlgItemRect( SDC_EXTRACTPATHEDIT, &rc );
	m_nBrowseButtonSize = rc.bottom-rc.top+2;
	ShowControl( SDC_EXTRACTPATHEDIT, TRUE );
	ShowControl( SDC_EXTRACTPATHBROWSE, TRUE );
	
	TCHAR		szPath[MAX_PATH+1];
	SHFILEINFO	shfi = { 0 };

	GetSystemDirectory( szPath, MAX_PATH );
	SHGetFileInfo( szPath, 0, &shfi, sizeof(shfi), SHGFI_ICON|SHGFI_SMALLICON|SHGFI_OPENICON );
	m_hBrowseIcon = shfi.hIcon;
	::SetPropW( GetDlgItem(SDC_EXTRACTPATHBROWSE), SFX_BROWSE_ICON_PROP, (HANDLE)m_hBrowseIcon );

	m_pfnOldButtonProc = (WNDPROC)::SetWindowLongPtr( GetDlgItem(SDC_EXTRACTPATHBROWSE), GWLP_WNDPROC, (LONG_PTR)ButtonIconProc );
	retValue = CSfxDialog::OnInitDialog();
	SetPathText();
	return retValue;
}

void CSfxDialog_ExtractPath::CalculateDialogSize()
{
	CSfxDialog::CalculateDialogSize();

	RECT	rc;

	if( m_dlgSize.cx < (ExtractPathWidth-::GetSystemMetrics(SM_CXDLGFRAME)) )
		m_dlgSize.cx = ExtractPathWidth-::GetSystemMetrics(SM_CXDLGFRAME);
	GetDlgItemRect( SDC_EXTRACTPATHEDIT, &rc );
	m_dlgSize.cy += (rc.bottom-rc.top) + SDM_EXTRACTPATH_SPACING;
}

void CSfxDialog_ExtractPath::ResizeAndPosition()
{
	CSfxDialog::ResizeAndPosition();

	RECT	rc1;
	RECT	rc2;

	GetDlgItemRect( SDC_BUTTON1, &rc1 );
	GetDlgItemRect( SDC_EXTRACTPATHEDIT, &rc2 );
	rc1.top -= (rc2.bottom-rc2.top+SDM_BUTTONS_CY_SPACING);
	rc1.bottom = rc1.top + (rc2.bottom-rc2.top);
	rc1.left = SDM_BORDER_LEFT;
	GetClientRect( &rc2 );
	rc1.right = rc2.right - m_nBrowseButtonSize - SDM_BORDER_RIGHT+1;
	SetDlgItemPos( SDC_EXTRACTPATHEDIT, rc1.left, rc1.top, rc1.right-rc1.left, rc1.bottom-rc1.top, 0 );
	SetDlgItemPos( SDC_EXTRACTPATHBROWSE, rc2.right-m_nBrowseButtonSize-SDM_BORDER_RIGHT+3, rc1.top-1,
					m_nBrowseButtonSize, m_nBrowseButtonSize, 0 );
}

INT_PTR CALLBACK CSfxDialog_ExtractPath::ButtonIconProc( HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam )
{
	CSfxDialog_ExtractPath * pThis = (CSfxDialog_ExtractPath *)GetWindowLongPtr( GetParent(hwnd), GWLP_USERDATA );
	if( pThis == NULL )
		return DefWindowProc( hwnd, message, wParam, lParam );
	
	INT_PTR Result = 0;
	if( pThis->m_pfnOldButtonProc != NULL )
		Result = ::CallWindowProc( pThis->m_pfnOldButtonProc, hwnd, message, wParam, lParam );
	
	HDC		hDC;
	RECT	rc;
	int		nIconCx = ::GetSystemMetrics( SM_CXSMICON );
	int		nIconCy = ::GetSystemMetrics( SM_CYSMICON );
	switch( message )
	{
	case WM_PAINT:
		// in dark mode the owner-drawn button paints its icon itself
		if( ( ::GetWindowLongPtrW( hwnd, GWL_STYLE ) & BS_TYPEMASK ) != BS_OWNERDRAW )
		{
			hDC = ::GetWindowDC( hwnd );
			::GetWindowRect( hwnd, &rc );
			::DrawIconEx( hDC, (rc.right-rc.left-nIconCx)/2,(rc.bottom-rc.top-nIconCy)/2, pThis->m_hBrowseIcon, nIconCx, nIconCy, 0, NULL, DI_MASK|DI_IMAGE );
			::ReleaseDC( hwnd, hDC );
		}
		break;
	case WM_DESTROY:
		::SetWindowLongPtr( hwnd, GWLP_WNDPROC, (LONG_PTR)pThis->m_pfnOldButtonProc );
		break;
	}

	return Result;
}

void CSfxDialog_ExtractPath::SetPathText()
{
	::SetFocus( GetDlgItem(SDC_EXTRACTPATHEDIT) );
	SetDlgItemText( SDC_EXTRACTPATHEDIT, extractPath );
	SendDlgItemMessage( SDC_EXTRACTPATHEDIT, EM_SETSEL, extractPath.Len(), extractPath.Len() );
}

void CSfxDialog_ExtractPath::OnCommand( int nControlID )
{
	if( nControlID == SDC_EXTRACTPATHBROWSE )
	{
		BrowseExtractPath();
	}
	else
		if( nControlID == SDC_BUTTON1 )
		{
			extractPath = GetDlgItemText(SDC_EXTRACTPATHEDIT);
		}
	CSfxDialog::OnCommand( nControlID );
}

// Modern folder picker (IFileOpenDialog with FOS_PICKFOLDERS): it follows the
// Windows theme and looks native on Windows 11. Returns FALSE when the dialog
// cannot be created/shown, so the caller can fall back to SHBrowseForFolder.
static BOOL SfxPickFolderModern( HWND hwndOwner, LPCWSTR lpwszTitle, LPCWSTR lpwszInitial, CSfxStringU &strPath )
{
	// the class id is written out here so the module does not depend on uuid.lib;
	// SHCreateItemFromParsingName is resolved dynamically (absent on Windows XP)
	static const CLSID s_clsidFileOpenDialog = { 0xDC1C5A9C, 0xE88A, 0x4DDE, { 0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7 } };
	typedef HRESULT (WINAPI * SfxSHCreateItemFromParsingNameProc)( PCWSTR, IBindCtx *, REFIID, void ** );

	IFileOpenDialog * pDlg = NULL;
	HRESULT hr = ::CoCreateInstance( s_clsidFileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS( &pDlg ) );
	if( FAILED( hr ) || pDlg == NULL )
		return FALSE;

	BOOL fHandled = FALSE;
	DWORD dwOptions = 0;
	if( SUCCEEDED( pDlg->GetOptions( &dwOptions ) ) &&
			SUCCEEDED( pDlg->SetOptions( dwOptions | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST ) ) )
	{
		if( lpwszTitle != NULL && lpwszTitle[0] != L'\0' )
			pDlg->SetTitle( lpwszTitle );
		if( lpwszInitial != NULL && lpwszInitial[0] != L'\0' )
		{
			HMODULE hShell = ::GetModuleHandleW( L"shell32.dll" );
			if( hShell == NULL )
				hShell = ::LoadLibraryW( L"shell32.dll" );
			SfxSHCreateItemFromParsingNameProc pfnCreate = (SfxSHCreateItemFromParsingNameProc)
				::GetProcAddress( hShell, "SHCreateItemFromParsingName" );
			if( pfnCreate != NULL )
			{
				IShellItem * pFolder = NULL;
				if( SUCCEEDED( pfnCreate( lpwszInitial, NULL, IID_PPV_ARGS( &pFolder ) ) ) && pFolder != NULL )
				{
					pDlg->SetFolder( pFolder );
					pFolder->Release();
				}
			}
		}
		hr = pDlg->Show( hwndOwner );
		if( hr == HRESULT_FROM_WIN32( ERROR_CANCELLED ) )
			fHandled = TRUE;	// the user cancelled: do not open the legacy dialog
		else if( SUCCEEDED( hr ) )
		{
			IShellItem * pItem = NULL;
			if( SUCCEEDED( pDlg->GetResult( &pItem ) ) && pItem != NULL )
			{
				PWSTR pszPath = NULL;
				if( SUCCEEDED( pItem->GetDisplayName( SIGDN_FILESYSPATH, &pszPath ) ) && pszPath != NULL )
				{
					strPath = pszPath;
					::CoTaskMemFree( pszPath );
				}
				pItem->Release();
			}
			fHandled = TRUE;
		}
	}
	pDlg->Release();
	return fHandled;
}

void CSfxDialog_ExtractPath::BrowseExtractPath()
{
	CSfxStringU strInitial = GetDlgItemText( SDC_EXTRACTPATHEDIT );
	CSfxStringU strPath;
	BOOL fHandled = SfxPickFolderModern( GetHwnd(), lpwszExtractPathTitle, (LPCWSTR)strInitial, strPath );
	if( fHandled == FALSE )
	{
		BROWSEINFO	bi;
		TCHAR		szPath[MAX_PATH+1];

		memset( &bi, 0, sizeof(bi) );
		bi.hwndOwner = GetHwnd();
		bi.ulFlags = BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;

		LPITEMIDLIST pidl = safe_SHBrowseForFolder( &bi );
		if( pidl != NULL )
		{
			szPath[0] = '\0';
			if( SHGetPathFromIDList( pidl, szPath ) != FALSE )
				strPath = szPath;
			IMalloc *pMalloc = NULL;
			if( SHGetMalloc( &pMalloc ) == NOERROR && pMalloc != NULL )
			{
				pMalloc->Free( pidl );
				pMalloc->Release();
			}
		}
		else
			strPath.Empty();
	}

	if( strPath.IsEmpty() == false )
	{
		extractPath = strPath;
		SetPathText();
	}

	// the picker repaints its owner dialog and the browse button may lose the
	// icon painted by ButtonIconProc: repaint it right after the dialog closes
	HWND hwndBrowse = GetDlgItem( SDC_EXTRACTPATHBROWSE );
	if( hwndBrowse != NULL )
	{
		::InvalidateRect( hwndBrowse, NULL, TRUE );
		::UpdateWindow( hwndBrowse );
	}
}


/*--------------------------------------------------------------------------*/
// CSfxDialog_BeginPromptWithExtractPath
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_BeginPromptWithExtractPath::OnInitDialog()
{
	ShowControl( SDC_TEXT2, TRUE );
	SetDlgItemText( SDC_TEXT2, lpwszExtractPathText );
	SetPathText();

	CSfxDialog_ExtractPath::OnInitDialog();

#ifdef _SFX_USE_BEGINPROMPTTIMEOUT
	SetButtonTimer( BeginPromptTimeout );
#endif // _SFX_USE_BEGINPROMPTTIMEOUT
	if( m_uDlgResourceId == 0 )
		ResizeAndPosition();

	return FALSE;
}

void CSfxDialog_BeginPromptWithExtractPath::CalculateDialogSize()
{
	CSfxDialog_ExtractPath::CalculateDialogSize();

	m_rcExtractPathText.left = m_rcExtractPathText.top =
		m_rcExtractPathText.right = m_rcExtractPathText.bottom = 0;
	CSfxStringU ustrExtractPathText = GetDlgItemText(SDC_TEXT2);
	if( CalculateTextRect( (LPCWSTR)ustrExtractPathText, &m_rcExtractPathText, m_hFont, DT_LEFT|DT_NOPREFIX|DT_WORDBREAK|DT_EXPANDTABS ) != FALSE )
	{
		if( (m_rcExtractPathText.right+SDM_BORDER_LEFT+SDM_BORDER_RIGHT) > m_dlgSize.cx )
			m_dlgSize.cx = m_rcExtractPathText.right+SDM_BORDER_LEFT+SDM_BORDER_RIGHT;
		m_dlgSize.cy += m_rcExtractPathText.bottom + SDM_EXTRACT_PATH_SPACE_TO_TEXT +
							SDM_EXTRACT_PATH_SPACE_TO_EDIT - SDM_EXTRACTPATH_SPACING;
	}
}

void CSfxDialog_BeginPromptWithExtractPath::ResizeAndPosition()
{
	CSfxDialog_ExtractPath::ResizeAndPosition();

	RECT	rc;
	GetDlgItemRect( SDC_EXTRACTPATHEDIT, &rc );
	SetDlgItemPos( SDC_TEXT2, rc.left, rc.top - m_rcExtractPathText.bottom - SDM_EXTRACT_PATH_SPACE_TO_EDIT,
//										m_rcExtractPathText.right+SDM_BORDER_RIGHT-1, m_rcExtractPathText.bottom+1, 0 );
										m_rcExtractPathText.right+1, m_rcExtractPathText.bottom+1, 0 );
	SetPathText();
}


/*--------------------------------------------------------------------------*/
// CSfxDialog_FinishMessage
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_FinishMessage::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	// RunOnFinish= : optional "run the program" checkbox in the finish dialog
	LPCWSTR lpwszRun = GetTextConfigValue( CFG_RUNONFINISH );
	HWND hwndRun = GetDlgItem( SDC_RUNONFINISH );
	if( lpwszRun != NULL && lpwszRun[0] != L'\0' )
	{
		LPCWSTR lpwszLabel = GetTextConfigValue( CFG_RUNONFINISHTEXT );
		if( lpwszLabel == NULL || lpwszLabel[0] == L'\0' )
			lpwszLabel = GetLanguageString( STR_RUN_ON_FINISH );
		m_fRunOnFinish = TRUE;
		SetDlgItemText( SDC_RUNONFINISH, lpwszLabel );
		if( hwndRun != NULL )
			::ShowWindow( hwndRun, SW_SHOW );
	}
	else
	{
		if( hwndRun != NULL )
			::ShowWindow( hwndRun, SW_HIDE );
	}
	if( FinishMessage > 1 )
		SetButtonTimer( FinishMessage );
	MessageBeep( MB_ICONASTERISK );
	return FALSE;
}

void CSfxDialog_FinishMessage::UpdateRunOnFinishState()
{
	if( m_fRunOnFinish == FALSE )
		return;
	// read it while the control still exists: on WM_DESTROY the children are gone
	m_fRunOnFinishChecked =
		( SendDlgItemMessage( SDC_RUNONFINISH, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
}

void CSfxDialog_FinishMessage::OnCommand( int nControlID )
{
	// the checkbox click arrives here before the dialog is closed
	UpdateRunOnFinishState();
	CSfxDialog::OnCommand( nControlID );
}

void CSfxDialog_FinishMessage::OnOK()
{
	UpdateRunOnFinishState();
	CSfxDialog::OnOK();
}


/*--------------------------------------------------------------------------*/
// CSfxDialog_License: description/agreement page with the acceptance checkbox
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_License::OnInitDialog()
{
	LPCWSTR lpwszAccept;
	LPCWSTR lpwszRequired;
	HWND hwndText;

	CSfxDialog::OnInitDialog();

	lpwszAccept = GetTextConfigValue( CFG_LICENSEACCEPTTEXT );
	if( lpwszAccept == NULL || lpwszAccept[ 0 ] == L'\0' )
		lpwszAccept = GetLanguageString( STR_LICENSE_ACCEPT );
	SetDlgItemText( SDC_LICENSEACCEPT, lpwszAccept );

	lpwszRequired = GetTextConfigValue( CFG_LICENSEREQUIRED );
	m_fRequired = ( lpwszRequired != NULL && lpwszRequired[ 0 ] == L'0' ) ? FALSE : TRUE;

	ShowControl( SDC_BACK, FALSE );
	if( m_fRequired != FALSE )
	{
		SetButtonText( SDC_BUTTON1, GetLanguageString( STR_LICENSE_ACCEPT_BUTTON ) );
		::EnableWindow( GetDlgItem( SDC_BUTTON1 ), FALSE );
	}

	// a real license text is longer than the dialog: let it scroll
	hwndText = GetDlgItem( SDC_TEXT );
	if( hwndText != NULL )
	{
		LONG_PTR style = ::GetWindowLongPtrW( hwndText, GWL_STYLE );
		::SetWindowLongPtrW( hwndText, GWL_STYLE, style | WS_VSCROLL );
	}
	return FALSE;
}

void CSfxDialog_License::OnCommand( int nControlID )
{
	if( nControlID == SDC_LICENSEACCEPT )
	{
		if( m_fRequired != FALSE )
		{
			BOOL fChecked = ( SendDlgItemMessage( SDC_LICENSEACCEPT, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
			::EnableWindow( GetDlgItem( SDC_BUTTON1 ), fChecked );
		}
		return;
	}
	CSfxDialog::OnCommand( nControlID );
}

BOOL SfxLicenseDialog( LPCWSTR lpwszText )
{
	CSfxDialog_License dlg;
	LPCWSTR lpwszTitle = GetTextConfigValue( CFG_LICENSETITLE );
	if( lpwszTitle == NULL || lpwszTitle[ 0 ] == L'\0' )
		lpwszTitle = GetLanguageString( STR_LICENSE_TITLE );
	return dlg.Show( SD_OKCANCEL|SD_ICONINFORMATION, lpwszTitle, lpwszText );
}
/*--------------------------------------------------------------------------*/
// CSfxDialog_Contents: what is inside the archive, shown before extraction
/*--------------------------------------------------------------------------*/
static void SfxFillContentsList( HWND hwndList )
{
	UInt32 num = gSfxArchive.GetItemsCount();
	for( UInt32 i = 0; i < num; i++ )
	{
		NWindows::NCOM::CPropVariant prop;
		NWindows::NCOM::CPropVariant propDir;
		BOOL fDir = FALSE;
		CSfxStringU line;

		if( gSfxArchive.GetProperty( i, kpidPath, &prop ) != S_OK || prop.vt != VT_BSTR )
			continue;
		line = prop.bstrVal;
		if( line.IsEmpty() != false )
			continue;
		if( gSfxArchive.GetProperty( i, kpidIsDir, &propDir ) == S_OK && propDir.vt == VT_BOOL )
			fDir = ( propDir.boolVal != VARIANT_FALSE ) ? TRUE : FALSE;
		if( fDir != FALSE )
		{
			CSfxStringU dir = L"[";
			dir += line;
			dir += L"]";
			line = dir;
		}
		::SendMessageW( hwndList, LB_ADDSTRING, 0, (LPARAM)(LPCWSTR)line );
	}
}

BOOL CSfxDialog_Contents::OnInitDialog()
{
	LPCWSTR lpwszText;
	HWND hwndList;

	CSfxDialog::OnInitDialog();
	ShowControl( SDC_BACK, FALSE );

	lpwszText = GetTextConfigValue( CFG_CONTENTSTEXT );
	if( lpwszText == NULL || lpwszText[ 0 ] == L'\0' )
		lpwszText = GetLanguageString( STR_CONTENTS_TEXT );
	SetDlgItemText( SDC_TEXT, lpwszText );

	hwndList = GetDlgItem( SDC_CONTENTSLIST );
	if( hwndList != NULL )
		SfxFillContentsList( hwndList );
	return FALSE;
}

BOOL SfxContentsDialog()
{
	CSfxDialog_Contents dlg;
	LPCWSTR lpwszTitle = GetTextConfigValue( CFG_CONTENTSTITLE );
	if( lpwszTitle == NULL || lpwszTitle[ 0 ] == L'\0' )
		lpwszTitle = GetLanguageString( STR_CONTENTS_TITLE );
	return dlg.Show( SD_OKCANCEL|SD_ICONINFORMATION, lpwszTitle, L"" );
}
/*--------------------------------------------------------------------------*/
// CSfxDialog_Extract
/*--------------------------------------------------------------------------*/
HWND hwndExtractDlg = NULL;
CSfxDialog_Extract * pwndExtractDialog = NULL;
BOOL fCancelExtract = FALSE;

#ifdef _SFX_USE_WIN7_PROGRESSBAR
	void CSfxDialog_Extract::SetTaskbarState( TBPFLAG tbpFlags )
	{
		if( m_pTaskbarList != NULL )
			m_pTaskbarList->SetProgressState( GetHwnd(), tbpFlags );
	}
#endif // _SFX_USE_WIN7_PROGRESSBAR

void CSfxDialog_Extract::SetPercentTextFont()
{
	if( (GUIFlags&GUIFLAGS_PERCENT_BOLD) != 0 )
	{
		LOGFONT	logFont;
		if( ::GetObject( m_hFont,sizeof(LOGFONT),&logFont ) != 0 )
		{
			logFont.lfWeight = FW_BOLD;
			HFONT hFont = ::CreateFontIndirect( &logFont );
			if( hFont != NULL )
				SendDlgItemMessage( SDC_TEXT2, WM_SETFONT, (WPARAM)hFont, FALSE );
		}
	}
}

BOOL CSfxDialog_Extract::OnInitDialog()
{
	hwndExtractDlg = GetHwnd();
	pwndExtractDialog = this;
	ShowControl(SDC_PROGRESS, TRUE);
	SendDlgItemMessage(SDC_PROGRESS, PBM_SETRANGE, 0, MAKELPARAM(0, MAX_PROGRESS_VALUE));
	if( m_uDlgResourceId == 0 )
	{
		// taller progress bar: 22 px at 96 dpi (proportional to the template height)
		RECT rcProgress;
		GetDlgItemRect( SDC_PROGRESS, &rcProgress );
		int nProgressH = rcProgress.bottom - rcProgress.top;
		if( nProgressH > 0 )
		{
			int nNewH = ( nProgressH * 11 ) / 9;
			if( nNewH < 22 ) nNewH = 22;
			SetDlgItemPos( SDC_PROGRESS, rcProgress.left, rcProgress.top,
					rcProgress.right - rcProgress.left, nNewH, 0 );
		}
	}
	if (lpwszCancelText != NULL)
	{
		ResizeAndPositionButton(SDC_BUTTON2, lpwszCancelText);
		SetDlgItemText(SDC_BUTTON2, lpwszCancelText);
	}
	if ((GUIFlags&GUIFLAGS_PERCENT_TEXT) != 0)
	{
		ShowControl(SDC_TEXT2, TRUE);
		LONG_PTR dwStyle = ::GetWindowLongPtr(GetDlgItem(SDC_TEXT2), GWL_STYLE);
		dwStyle &= (~SS_LEFT); dwStyle |= SS_CENTER;
		::SetWindowLongPtr(GetDlgItem(SDC_TEXT2), GWL_STYLE, dwStyle);
		SetPercentTextFont();
	}
	if (GUIMode == GUIMODE_NOCANCEL)
	{
		ShowControl(SDC_BUTTON2, FALSE);
		HMENU hMenu = GetSystemMenu(GetHwnd(), FALSE);
		if (hMenu != NULL)
			EnableMenuItem(hMenu, SC_CLOSE, MF_GRAYED | MF_BYCOMMAND);
	}

	SetFocus(GetDlgItem(SDC_BUTTON2));

#ifdef _SFX_USE_TEST
	if (TSD_ExtractTimeout != 0)
	{
		m_i64TestCurrent = 0;
		m_i64ProgressTotal = 100;
		SetTimer(GetHwnd(), 1, TSD_ExtractTimeout * 10, NULL);
	}
#endif // _SFX_USE_TEST

#ifdef _SFX_USE_WIN7_PROGRESSBAR
	m_pTaskbarList = NULL;
	if ((GUIFlags&GUIFLAGS_NO_WIN7_PROGRESSBAR) == 0 &&
			CoCreateInstance(CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_pTaskbarList)) == S_OK )
	{
		SetTaskbarState( TBPF_INDETERMINATE );
	}
#endif // _SFX_USE_WIN7_PROGRESSBAR

	if( GUIMode == GUIMODE_NOCANCEL )
	{
		if( ::IsWindow( GetDlgItem(IDCANCEL) ) != FALSE )
			EnableWindow( GetDlgItem(IDCANCEL), FALSE );
	}
	if( (GUIFlags&GUIFLAGS_PERCENT_TEXT) == 0 )
		ShowWindow( GetDlgItem(SDC_TEXT2), SW_HIDE );
	__int64 i64Init = 0;
	SetPercents( (LPARAM)(&i64Init) );
	return CSfxDialog::OnInitDialog();
}

void CSfxDialog_Extract::CalculateDialogSize()
{
#define PERCENTS_100	L" 100%% "

	CSfxDialog::CalculateDialogSize();

	if( m_dlgSize.cx < (ExtractDialogWidth-::GetSystemMetrics(SM_CXDLGFRAME)) )
		m_dlgSize.cx = ExtractDialogWidth-::GetSystemMetrics(SM_CXDLGFRAME);

	// title
	SIZE	sizeTitle;
	CSfxStringU strFullTitle = m_lpwszCaption;
	if( (GUIFlags&GUIFLAGS_TITLE_PERCENT_NONE) == 0 )
		strFullTitle += PERCENTS_100;
	if( CalculateTitleSize( strFullTitle, &sizeTitle ) != FALSE && sizeTitle.cx > m_dlgSize.cx )
		m_dlgSize.cx = sizeTitle.cx;

	RECT	rc;
	GetDlgItemRect( SDC_PROGRESS, &rc );
	m_dlgSize.cy += (rc.bottom-rc.top) + SDM_PROGRESS_TO_TEXT;
	if( (GUIFlags&GUIFLAGS_PERCENT_TEXT) != 0 )
	{
		if( CalculateTextRect( PERCENTS_100, &m_rcPercentText, m_hFont, DT_LEFT|DT_NOPREFIX|DT_SINGLELINE ) != FALSE )
		{
			m_dlgSize.cy += m_rcPercentText.bottom;
		}
		m_dlgSize.cy += SDM_PROGRESS_TO_PERCENT;
	}
	m_dlgSize.cy -= SDM_BUTTONS_CY_SPACING;
	if( GUIMode == GUIMODE_NOCANCEL )
	{
		GetDlgItemRect( SDC_BUTTON2, &rc );
		m_dlgSize.cy -= (rc.bottom-rc.top);
	}
	else
	{
		m_dlgSize.cy += SDM_PROGRESS_BUTTON_SPACING;
	}
}

void CSfxDialog_Extract::ResizeAndPosition()
{
	CSfxDialog::ResizeAndPosition();

	RECT	rc;
	int nBottom;
	if( GUIMode == GUIMODE_NOCANCEL )
	{
		GetClientRect( &rc );
		nBottom = rc.bottom-SDM_BORDER_BOTTOM;
	}
	else
	{
		GetDlgItemRect( SDC_BUTTON2, &rc );
		nBottom = rc.top - SDM_PROGRESS_BUTTON_SPACING;
	}

	GetClientRect( &rc );
	int nClientWidth = rc.right - SDM_BORDER_LEFT - SDM_BORDER_RIGHT + 2;
	if( (GUIFlags&GUIFLAGS_PERCENT_TEXT) != 0 )
	{
		nBottom -= m_rcPercentText.bottom;
		SetDlgItemPos( SDC_TEXT2, SDM_BORDER_LEFT, nBottom, nClientWidth, m_rcPercentText.bottom+1, 0 );
		nBottom -= SDM_PROGRESS_TO_PERCENT;
	}

	GetDlgItemRect( SDC_PROGRESS, &rc );
	nBottom -= (rc.bottom-rc.top);
	SetDlgItemPos( SDC_PROGRESS, SDM_BORDER_LEFT, nBottom, nClientWidth, rc.bottom-rc.top, 0 );
}

void CSfxDialog_Extract::SetPercents( LPARAM lPercents )
{
	int			ipos;
	WCHAR		wszPercentText[12];
	CSfxStringU	Title;

	if( m_i64ProgressTotal != 0 )
		ipos = (int)((*((__int64 *)lPercents) * MAX_PROGRESS_VALUE) / m_i64ProgressTotal);
	else
		ipos = 0;
	if( ipos > MAX_PROGRESS_VALUE )
		ipos = MAX_PROGRESS_VALUE;
	SendDlgItemMessage( SDC_PROGRESS, PBM_SETPOS, ipos, 0 );
	wsprintf( wszPercentText, L"%d%%", (ipos+((MAX_PROGRESS_VALUE/100)-1))/(MAX_PROGRESS_VALUE/100) );
	if( (GUIFlags&GUIFLAGS_PERCENT_TEXT) != 0 )
	{
		SetDlgItemText( SDC_TEXT2, wszPercentText );
	}
	if( (GUIFlags&GUIFLAGS_TITLE_PERCENT_NONE) == 0 )
	{
		// percents in title present
		if( (GUIFlags&GUIFLAGS_TITLE_PERCENT_RIGHT) != 0 )
		{
			// percents on right
			Title = lpwszExtractTitle;
			Title += L' ';
			Title += wszPercentText;
		}
		else
		{
			// percents on left
			Title = wszPercentText;
			Title += L' ';
			Title += lpwszExtractTitle;
		}
		SetCaption( Title );
	}
#ifdef _SFX_USE_WIN7_PROGRESSBAR
	if( m_pTaskbarList != NULL )
	{
		m_pTaskbarList->SetProgressState( GetHwnd(), TBPF_NORMAL );
		m_pTaskbarList->SetProgressValue( GetHwnd(), *((__int64 *)lPercents), m_i64ProgressTotal );
	}
#endif // _SFX_USE_WIN7_PROGRESSBAR
}

INT_PTR CSfxDialog_Extract::DialogProc( UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	switch( uMsg )
	{
#ifdef _SFX_USE_TEST
	case WM_TIMER:
		m_i64TestCurrent++;
		if( m_i64TestCurrent > 100 )
			EndDialog( TRUE );
		SendMessage( WM_7ZSFX_SETCOMPLETED, 0, (LPARAM)&m_i64TestCurrent );
		break;
#endif // _SFX_USE_TEST
	case WM_7ZSFX_SETTOTAL:
		m_i64ProgressTotal = *((__int64 *)lParam);
		#ifdef _SFX_USE_WIN7_PROGRESSBAR
			if( m_pTaskbarList != NULL )
			{
				m_pTaskbarList->SetProgressState( GetHwnd(), TBPF_NORMAL );
				m_pTaskbarList->SetProgressValue( GetHwnd(), 0, m_i64ProgressTotal );
			}
		#endif // _SFX_USE_WIN7_PROGRESSBAR
		break;
	case WM_7ZSFX_SETCOMPLETED:
		SetPercents( lParam );
		break;
	}
	
	return CSfxDialog::DialogProc( uMsg, wParam, lParam );
}

BOOL CSfxDialog_Extract::IsCancel()
{
	CSfxDialog_CancelPrompt	cancelPrompt;
#ifdef _SFX_USE_WIN7_PROGRESSBAR
	SetTaskbarState( TBPF_PAUSED );
#endif // _SFX_USE_WIN7_PROGRESSBAR
	BOOL bRet = cancelPrompt.IsCancel(this);
#ifdef _SFX_USE_WIN7_PROGRESSBAR
	SetTaskbarState( TBPF_NORMAL );
#endif // _SFX_USE_WIN7_PROGRESSBAR
	return bRet;
}

#if defined(_MSC_VER) && _MSC_VER == 1900
	#pragma warning(disable:6258)
#endif // _MSC_VER && _MSC_VER == 1200

void CSfxDialog_Extract::OnCancel()
{
#ifdef _SFX_USE_TEST
	if( TSD_Flags.IsEmpty() == false )
		EndDialog( FALSE );
	if( TSD_ExtractTimeout != 0 )
	{
		KillTimer( GetHwnd(), 1 );
		if( (GUIFlags&GUIFLAGS_CONFIRM_CANCEL) == 0 || IsCancel() != FALSE )
		{
			EndDialog( FALSE );
			return;
		}
		SetTimer( GetHwnd(), 1, TSD_ExtractTimeout * 10, NULL );
	}
#endif // _SFX_USE_TEST

	if( GUIMode == GUIMODE_NOCANCEL )
		return;
	HANDLE hExtractThread = SfxExtractEngine->GetExtractThread();
	if( hExtractThread == NULL )
		return;
	::SuspendThread( hExtractThread );
	if( (GUIFlags&GUIFLAGS_CONFIRM_CANCEL) == 0 || IsCancel() != FALSE )
	{
		fCancelExtract = TRUE;
		::TerminateThread( hExtractThread, 22 );
		EndDialog(FALSE);
		return;
	}
	else
	{
		::ResumeThread( hExtractThread );
	}
	return;
}

#if defined(_MSC_VER) && _MSC_VER == 1900
	#pragma warning(default:6258)
#endif // _MSC_VER && _MSC_VER == 1200

#ifdef SFX_CRYPTO
/*--------------------------------------------------------------------------*/
// CSfxDialog_Password
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_Password::OnInitDialog()
{
	CSfxDialog_ExtractPath::OnInitDialog();

	RECT	rc1;
	RECT	rc2;

	ShowControl( SDC_EXTRACTPATHBROWSE, FALSE );
	GetDlgItemRect( SDC_EXTRACTPATHBROWSE, &rc2 );
	GetDlgItemRect( SDC_PASSWORDEDIT, &rc1 );
	::DestroyWindow( GetDlgItem(SDC_PASSWORDEDIT) );
	::CreateWindowExA( WS_EX_CLIENTEDGE,
						WC_EDITA, "",
						WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_PASSWORD|ES_LEFT|ES_AUTOHSCROLL,
						rc1.left,rc1.top, rc2.right-rc1.left, rc1.bottom-rc1.top,
						GetHwnd(), (HMENU)SDC_PASSWORDEDIT, NULL, NULL );
	SendDlgItemMessage( SDC_PASSWORDEDIT, WM_SETFONT, SendMessage(WM_GETFONT,0,0), 1 );
	SetFocus( GetDlgItem(SDC_PASSWORDEDIT) );
	return 0;
}

void CSfxDialog_Password::OnCommand( int nControlID )
{
	if( nControlID == SDC_BUTTON1 )
		m_strPassword = GetDlgItemText(SDC_PASSWORDEDIT);
	CSfxDialog::OnCommand( nControlID );
}
#endif // SFX_CRYPTO

///////////////////////////////////////////////////////////////////////////////
BOOL SfxBeginPrompt( LPCWSTR lpwszCaption, LPCWSTR lpwszText )
{
	UINT uType = (GUIFlags&GUIFLAGS_BP_OKCANCEL) != 0 ? SD_OKCANCEL : SD_YESNO;
	if( (GUIFlags&GUIFLAGS_BP_MODULEICON) != 0 )
	{
		uType += SD_ICONMODULE;
	}
	else
	{
		if( (GUIFlags&GUIFLAGS_BP_OKCANCEL) != 0 )
			uType += SD_ICONINFORMATION;
		else
			uType += SD_ICONQUESTION;
	}
	if( (GUIFlags&GUIFLAGS_EXTRACT_PATH1) == 0 )
	{
		CSfxDialog_BeginPromptClassic bp;
		return (BOOL)bp.Show( uType, lpwszCaption, lpwszText );
	}
	else
	{
		CSfxDialog_BeginPromptWithExtractPath bp;
		return (BOOL)bp.Show( uType, lpwszCaption, lpwszText );
	}
}

BOOL SfxExtractPathDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText )
{
	UINT uType = SD_OKCANCEL;
	if( (GUIFlags&GUIFLAGS_EPD_USEICON) != 0 )
		uType += SD_ICONMODULE;
	CSfxDialog_ExtractPath	dlg;
	return (BOOL)dlg.Show( uType, lpwszTitle, lpwszText );
}

/*--------------------------------------------------------------------------*/
// CSfxDialog_Version: modern "About" style window for -sfxversion
// (header with the module icon, info cards, method chips, build options;
//  follows the system theme like the other dialogs)
/*--------------------------------------------------------------------------*/
struct SfxVersionLines
{
	LPCWSTR pLines[16];
	int nCount;
};

static void SfxVersionParseLines( LPCWSTR lpwszText, LPWSTR pBuf, int nBufCch, SfxVersionLines &lines )
{
	lines.nCount = 0;
	if( lpwszText == NULL || pBuf == NULL || nBufCch <= 0 )
		return;
	int nLen = lstrlenW( lpwszText );
	if( nLen >= nBufCch )
		nLen = nBufCch - 1;
	for( int i = 0; i < nLen; i++ )
		pBuf[i] = lpwszText[i];
	pBuf[nLen] = L'\0';

	LPWSTR p = pBuf;
	while( *p != L'\0' && lines.nCount < 16 )
	{
		LPWSTR pLine = p;
		while( *p != L'\0' && *p != L'\n' ) p++;
		LPWSTR pEnd = p;
		if( *p == L'\n' )
		{
			*p = L'\0';
			p++;
		}
		while( pLine < pEnd && ( *pLine == L' ' || *pLine == L'\t' || *pLine == L'\r' ) ) pLine++;
		while( pEnd > pLine && ( pEnd[-1] == L' ' || pEnd[-1] == L'\t' || pEnd[-1] == L'\r' ) ) pEnd--;
		*pEnd = L'\0';
		if( pEnd > pLine )
			lines.pLines[lines.nCount++] = pLine;
	}
}

// "SFX module - Copyright ..." -> head "SFX module", returns the tail after " - "
static LPCWSTR SfxVersionSplitDash( LPWSTR pHeadBuf, int nHeadCch, LPCWSTR lpwszLine )
{
	if( nHeadCch > 0 )
		pHeadBuf[0] = L'\0';
	if( lpwszLine == NULL )
		return NULL;
	LPCWSTR pSep = ::StrStrIW( lpwszLine, L" - " );
	if( pSep == NULL )
	{
		lstrcpynW( pHeadBuf, lpwszLine, nHeadCch );
		return NULL;
	}
	int n = (int)( pSep - lpwszLine );
	if( n >= nHeadCch )
		n = nHeadCch - 1;
	for( int i = 0; i < n; i++ )
		pHeadBuf[i] = lpwszLine[i];
	pHeadBuf[n] = L'\0';
	return pSep + 3;
}

static HFONT SfxVersionFont( int nPxHeight, BOOL fBold, LPCWSTR lpwszFace, HDC hdc )
{
	int nDpi = ( hdc != NULL ) ? ::GetDeviceCaps( hdc, LOGPIXELSY ) : 96;
	if( nDpi <= 0 ) nDpi = 96;
	return ::CreateFontW( -::MulDiv( nPxHeight, nDpi, 96 ), 0, 0, 0, ( fBold != FALSE ) ? FW_BOLD : FW_NORMAL,
			FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, lpwszFace );
}

static int SfxVersionTextWidth( HDC hdc, LPCWSTR lpwszText, HFONT hFont )
{
	if( lpwszText == NULL || lpwszText[0] == L'\0' )
		return 0;
	SIZE sz;
	sz.cx = 0; sz.cy = 0;
	HGDIOBJ hOld = ::SelectObject( hdc, hFont );
	::GetTextExtentPoint32W( hdc, lpwszText, lstrlenW( lpwszText ), &sz );
	::SelectObject( hdc, hOld );
	return sz.cx;
}

static int SfxVersionTextHeight( HDC hdc, LPCWSTR lpwszText, HFONT hFont, int nWidth )
{
	if( lpwszText == NULL || lpwszText[0] == L'\0' || nWidth <= 0 )
		return 0;
	HGDIOBJ hOld = ::SelectObject( hdc, hFont );
	RECT rc;
	rc.left = 0; rc.top = 0; rc.right = nWidth; rc.bottom = 0;
	::DrawTextW( hdc, lpwszText, -1, &rc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT );
	::SelectObject( hdc, hOld );
	return rc.bottom - rc.top;
}

static void SfxVersionDrawText( HDC hdc, LPCWSTR lpwszText, int x, int y, int nWidth, HFONT hFont, COLORREF cr, UINT uFormat )
{
	if( lpwszText == NULL || lpwszText[0] == L'\0' )
		return;
	HGDIOBJ hOld = ::SelectObject( hdc, hFont );
	::SetBkMode( hdc, TRANSPARENT );
	::SetTextColor( hdc, cr );
	RECT rc;
	rc.left = x; rc.top = y; rc.right = x + nWidth; rc.bottom = y + 2000;
	::DrawTextW( hdc, lpwszText, -1, &rc, uFormat );
	::SelectObject( hdc, hOld );
}

static void SfxVersionRoundBox( HDC hdc, int x, int y, int w, int h, int nRadius, COLORREF crBg, COLORREF crBorder )
{
	HBRUSH hbr = ::CreateSolidBrush( crBg );
	HPEN hpen = ::CreatePen( PS_SOLID, 1, crBorder );
	HGDIOBJ hOldBrush = ::SelectObject( hdc, hbr );
	HGDIOBJ hOldPen = ::SelectObject( hdc, hpen );
	::RoundRect( hdc, x, y, x + w, y + h, nRadius, nRadius );
	::SelectObject( hdc, hOldPen );
	::SelectObject( hdc, hOldBrush );
	::DeleteObject( hpen );
	::DeleteObject( hbr );
}

static int SfxVersionCard( HDC hdc, int x, int y, int w,
		LPCWSTR lpszHeading, LPCWSTR lpszRight, HFONT hRightFont, COLORREF crRight, LPCWSTR lpszSub,
		HFONT hHeadFont, HFONT hSmallFont, COLORREF crText, COLORREF crSecondary,
		COLORREF crCardBg, COLORREF crCardBorder, BOOL fDraw )
{
	const int nPad = 12;
	int nInnerX = x + nPad;
	int nInnerW = w - 2 * nPad;
	if( nInnerW < 40 ) nInnerW = 40;

	int nHeadW = SfxVersionTextWidth( hdc, lpszHeading, hHeadFont );
	int nHeadH = SfxVersionTextHeight( hdc, lpszHeading, hHeadFont, nInnerW );
	int nRowH = nHeadH;
	BOOL fRightSameRow = FALSE;
	int nRightH = 0;
	if( lpszRight != NULL && lpszRight[0] != L'\0' )
	{
		int nRightW = SfxVersionTextWidth( hdc, lpszRight, hRightFont );
		if( nHeadW + 12 + nRightW <= nInnerW )
		{
			fRightSameRow = TRUE;
			nRightH = SfxVersionTextHeight( hdc, lpszRight, hRightFont, nRightW + 2 );
			if( nRightH > nRowH )
				nRowH = nRightH;
		}
		else
			nRightH = SfxVersionTextHeight( hdc, lpszRight, hRightFont, nInnerW );
	}
	int nSubH = SfxVersionTextHeight( hdc, lpszSub, hSmallFont, nInnerW );

	int nCardH = nPad + nRowH;
	if( nRightH > 0 && fRightSameRow == FALSE )
		nCardH += 3 + nRightH;
	if( nSubH > 0 )
		nCardH += 4 + nSubH;
	nCardH += nPad;

	if( fDraw != FALSE )
	{
		SfxVersionRoundBox( hdc, x, y, w, nCardH, 10, crCardBg, crCardBorder );
		int nY = y + nPad;
		SfxVersionDrawText( hdc, lpszHeading, nInnerX, nY, nInnerW, hHeadFont, crText,
				DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS );
		if( nRightH > 0 )
		{
			if( fRightSameRow != FALSE )
				SfxVersionDrawText( hdc, lpszRight, nInnerX, nY, nInnerW, hRightFont, crRight,
						DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS );
			else
				SfxVersionDrawText( hdc, lpszRight, nInnerX, nY + nRowH + 3, nInnerW, hRightFont, crRight,
						DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX );
		}
		nY += nRowH;
		if( nRightH > 0 && fRightSameRow == FALSE )
			nY += 3 + nRightH;
		if( nSubH > 0 )
		{
			nY += 4;
			SfxVersionDrawText( hdc, lpszSub, nInnerX, nY, nInnerW, hSmallFont, crSecondary,
					DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX );
		}
	}
	return nCardH;
}

static int SfxVersionDrawContent( HDC hdc, int x0, int y0, int nWidth, LPCWSTR lpwszText, BOOL fDraw )
{
	if( hdc == NULL || lpwszText == NULL || nWidth < 80 )
		return y0;

	BOOL fDark = SfxThemeIsDark();
	COLORREF crText = ( fDark != FALSE ) ? RGB( 0xF0, 0xF0, 0xF0 ) : RGB( 0x1A, 0x1A, 0x1A );
	COLORREF crSecondary = ( fDark != FALSE ) ? RGB( 0xA6, 0xA6, 0xA6 ) : RGB( 0x5F, 0x5F, 0x5F );
	COLORREF crCardBg = ( fDark != FALSE ) ? RGB( 0x2A, 0x2A, 0x2A ) : RGB( 0xF5, 0xF5, 0xF5 );
	COLORREF crCardBorder = ( fDark != FALSE ) ? RGB( 0x3B, 0x3B, 0x3B ) : RGB( 0xDA, 0xDA, 0xDA );
	COLORREF crSep = ( fDark != FALSE ) ? RGB( 0x35, 0x35, 0x35 ) : RGB( 0xE2, 0xE2, 0xE2 );
	COLORREF crChipBg = ( fDark != FALSE ) ? RGB( 0x33, 0x33, 0x33 ) : RGB( 0xEC, 0xEC, 0xEC );
	COLORREF crChipBorder = ( fDark != FALSE ) ? RGB( 0x4A, 0x4A, 0x4A ) : RGB( 0xD0, 0xD0, 0xD0 );

	HFONT hFontTitle = SfxVersionFont( 20, TRUE, L"Segoe UI", hdc );
	HFONT hFontSub = SfxVersionFont( 13, FALSE, L"Segoe UI", hdc );
	HFONT hFontHead = SfxVersionFont( 13, TRUE, L"Segoe UI", hdc );
	HFONT hFontSmall = SfxVersionFont( 12, FALSE, L"Segoe UI", hdc );
	HFONT hFontChip = SfxVersionFont( 12, FALSE, L"Segoe UI", hdc );
	HFONT hFontMono = SfxVersionFont( 12, FALSE, L"Consolas", hdc );
	if( hFontTitle == NULL || hFontSub == NULL || hFontHead == NULL ||
			hFontSmall == NULL || hFontChip == NULL || hFontMono == NULL )
	{
		if( hFontTitle != NULL ) ::DeleteObject( hFontTitle );
		if( hFontSub != NULL ) ::DeleteObject( hFontSub );
		if( hFontHead != NULL ) ::DeleteObject( hFontHead );
		if( hFontSmall != NULL ) ::DeleteObject( hFontSmall );
		if( hFontChip != NULL ) ::DeleteObject( hFontChip );
		if( hFontMono != NULL ) ::DeleteObject( hFontMono );
		return y0;
	}

	WCHAR szBuf[4096];
	SfxVersionLines lines;
	SfxVersionParseLines( lpwszText, szBuf, (int)( sizeof( szBuf ) / sizeof( szBuf[0] ) ), lines );

	int y = y0;
	if( lines.nCount < 5 )
	{
		// unexpected text layout: show the raw text
		int nRawH = SfxVersionTextHeight( hdc, lpwszText, hFontSub, nWidth );
		if( fDraw != FALSE )
			SfxVersionDrawText( hdc, lpwszText, x0, y, nWidth, hFontSub, crText, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX );
		::DeleteObject( hFontTitle );
		::DeleteObject( hFontSub );
		::DeleteObject( hFontHead );
		::DeleteObject( hFontSmall );
		::DeleteObject( hFontChip );
		::DeleteObject( hFontMono );
		return y + nRawH;
	}

	WCHAR szHeadA[256];
	WCHAR szHeadB[256];
	LPCWSTR lpwszVersion = lines.pLines[1];
	LPCWSTR lpwszZipVer = lines.pLines[3];
	LPCWSTR lpwszCaption = lines.pLines[4];
	LPCWSTR lpwszCodecs = ( lines.nCount > 5 ) ? lines.pLines[5] : NULL;
	LPCWSTR lpwszBuild = ( lines.nCount > 6 ) ? lines.pLines[6] : NULL;
	LPCWSTR lpwszTailA = SfxVersionSplitDash( szHeadA, 256, lines.pLines[0] );
	LPCWSTR lpwszTailB = SfxVersionSplitDash( szHeadB, 256, lines.pLines[2] );

	// header: module icon + product name + version line
	int nIconSize = ::GetSystemMetrics( SM_CXICON );
	if( nIconSize < 16 ) nIconSize = 32;
	int nIconGap = 12;
	int xHeader = x0 + nIconSize + nIconGap;
	int nHeaderW = nWidth - nIconSize - nIconGap;
	if( nHeaderW < 120 ) { xHeader = x0; nHeaderW = nWidth; }
	int nTitleH = SfxVersionTextHeight( hdc, L"7zSD-SFX-Next", hFontTitle, nHeaderW );
	int nVersionH = SfxVersionTextHeight( hdc, lpwszVersion, hFontSub, nHeaderW );
	int nHeaderH = nTitleH + 2 + nVersionH;
	if( nHeaderH < nIconSize ) nHeaderH = nIconSize;
	if( fDraw != FALSE )
	{
		BOOL fOwnIcon = TRUE;
		HICON hIcon = (HICON)::LoadImageW( ::GetModuleHandleW( NULL ), MAKEINTRESOURCEW( IDI_7ZSFX ), IMAGE_ICON,
				nIconSize, nIconSize, LR_DEFAULTCOLOR );
		if( hIcon == NULL )
		{
			hIcon = ::LoadIconW( NULL, IDI_INFORMATION );
			fOwnIcon = FALSE;
		}
		if( hIcon != NULL )
		{
			::DrawIconEx( hdc, x0, y + ( nHeaderH - nIconSize ) / 2, hIcon, nIconSize, nIconSize, 0, NULL, DI_NORMAL );
			if( fOwnIcon != FALSE )
				::DestroyIcon( hIcon );
		}
		SfxVersionDrawText( hdc, L"7zSD-SFX-Next", xHeader, y, nHeaderW, hFontTitle, crText,
				DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS );
		SfxVersionDrawText( hdc, lpwszVersion, xHeader, y + nTitleH + 2, nHeaderW, hFontSub, crSecondary,
				DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX );
	}
	y += nHeaderH + 12;

	// separator
	if( fDraw != FALSE )
	{
		RECT rs;
		rs.left = x0; rs.top = y; rs.right = x0 + nWidth; rs.bottom = y + 1;
		HBRUSH hbrSep = ::CreateSolidBrush( crSep );
		if( hbrSep != NULL )
		{
			::FillRect( hdc, &rs, hbrSep );
			::DeleteObject( hbrSep );
		}
	}
	y += 1 + 14;

	// info cards
	int nCardH = SfxVersionCard( hdc, x0, y, nWidth, szHeadA, lpwszTailA, hFontSmall, crSecondary, NULL,
			hFontHead, hFontSmall, crText, crSecondary, crCardBg, crCardBorder, fDraw );
	y += nCardH + 8;
	nCardH = SfxVersionCard( hdc, x0, y, nWidth, szHeadB, lpwszZipVer, hFontSub, crText, lpwszTailB,
			hFontHead, hFontSmall, crText, crSecondary, crCardBg, crCardBorder, fDraw );
	y += nCardH + 14;

	// supported methods: caption + chips
	int nCaptionH = SfxVersionTextHeight( hdc, lpwszCaption, hFontHead, nWidth );
	if( fDraw != FALSE )
		SfxVersionDrawText( hdc, lpwszCaption, x0, y, nWidth, hFontHead, crText,
				DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX );
	y += nCaptionH + 8;

	if( lpwszCodecs != NULL && lpwszCodecs[0] != L'\0' )
	{
		int nChipPadX = 9, nChipPadY = 4, nChipGapX = 6, nChipGapY = 6;
		int nChipTextH = SfxVersionTextHeight( hdc, L"Ag", hFontChip, 1000 );
		int nChipH = nChipTextH + 2 * nChipPadY;
		int cx = x0;
		int cy = y;
		BOOL fAnyChip = FALSE;
		WCHAR szCodecs[1024];
		lstrcpynW( szCodecs, lpwszCodecs, 1024 );
		LPCWSTR p = szCodecs;
		while( *p != L'\0' )
		{
			LPCWSTR pTok = p;
			while( *p != L'\0' && *p != L',' ) p++;
			LPCWSTR pEnd = p;
			if( *p == L',' ) p++;
			while( pTok < pEnd && *pTok == L' ' ) pTok++;
			while( pEnd > pTok && pEnd[-1] == L' ' ) pEnd--;
			if( pEnd > pTok )
			{
				WCHAR szTok[96];
				int nTokLen = (int)( pEnd - pTok );
				if( nTokLen >= 96 ) nTokLen = 95;
				for( int i = 0; i < nTokLen; i++ )
					szTok[i] = pTok[i];
				szTok[nTokLen] = L'\0';
				int nTokW = SfxVersionTextWidth( hdc, szTok, hFontChip );
				int nChipW = nTokW + 2 * nChipPadX;
				if( cx > x0 && cx + nChipW > x0 + nWidth )
				{
					cx = x0;
					cy += nChipH + nChipGapY;
				}
				if( fDraw != FALSE )
				{
					SfxVersionRoundBox( hdc, cx, cy, nChipW, nChipH, 12, crChipBg, crChipBorder );
					SfxVersionDrawText( hdc, szTok, cx + nChipPadX, cy + nChipPadY, nTokW + 2, hFontChip, crText,
							DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX );
				}
				fAnyChip = TRUE;
				cx += nChipW + nChipGapX;
			}
		}
		if( fAnyChip != FALSE )
			y = cy + nChipH + 10;
	}

	// build options line
	if( lpwszBuild != NULL && lpwszBuild[0] != L'\0' )
	{
		int nMonoH = SfxVersionTextHeight( hdc, lpwszBuild, hFontMono, nWidth - 20 );
		int nBoxH = nMonoH + 14;
		if( fDraw != FALSE )
		{
			SfxVersionRoundBox( hdc, x0, y, nWidth, nBoxH, 8, crCardBg, crCardBorder );
			SfxVersionDrawText( hdc, lpwszBuild, x0 + 10, y + 7, nWidth - 20, hFontMono, crSecondary,
					DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX );
		}
		y += nBoxH;
	}

	::DeleteObject( hFontTitle );
	::DeleteObject( hFontSub );
	::DeleteObject( hFontHead );
	::DeleteObject( hFontSmall );
	::DeleteObject( hFontChip );
	::DeleteObject( hFontMono );
	return y;
}

BOOL CSfxDialog_Version::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	// the custom painted content replaces the icon and text statics
	HWND hwndIcon = GetDlgItem( SDC_ICON );
	if( hwndIcon != NULL )
		::ShowWindow( hwndIcon, SW_HIDE );
	HWND hwndText = GetDlgItem( SDC_TEXT );
	if( hwndText != NULL )
		::ShowWindow( hwndText, SW_HIDE );
	return FALSE;
}

void CSfxDialog_Version::CalculateDialogSize()
{
	HDC hdc = ::GetDC( GetHwnd() );
	if( hdc == NULL )
	{
		CSfxDialog::CalculateDialogSize();
		return;
	}
	int nDpi = ::GetDeviceCaps( hdc, LOGPIXELSX );
	if( nDpi <= 0 ) nDpi = 96;
	RECT rcWork;
	::SystemParametersInfo( SPI_GETWORKAREA, 0, &rcWork, 0 );
	int nMaxContent = ( rcWork.right - rcWork.left ) - SDM_BORDER_LEFT - SDM_BORDER_RIGHT - 80;
	int nContentW = ::MulDiv( 460, nDpi, 96 );
	if( nContentW > nMaxContent ) nContentW = nMaxContent;
	if( nContentW < 260 ) nContentW = 260;
	int nBottom = SfxVersionDrawContent( hdc, 0, SDM_BORDER_TOP, nContentW, m_lpwszText, FALSE );
	::ReleaseDC( GetHwnd(), hdc );

	m_rcText.left = m_rcText.top = m_rcText.right = m_rcText.bottom = 0;
	RECT rcBtn;
	GetDlgItemRect( SDC_BUTTON1, &rcBtn );
	int nBtnH = rcBtn.bottom - rcBtn.top;
	if( nBtnH < 28 ) nBtnH = 28;
	int nClientW = SDM_BORDER_LEFT + nContentW + SDM_BORDER_RIGHT;
	SIZE sizeTitle;
	if( CalculateTitleSize( m_lpwszCaption, &sizeTitle ) != FALSE && sizeTitle.cx > nClientW )
		nClientW = sizeTitle.cx;
	m_dlgSize.cx = nClientW;
	m_dlgSize.cy = nBottom + SDM_BUTTONS_CY_SPACING + nBtnH + SDM_BORDER_BOTTOM;
}

INT_PTR CSfxDialog_Version::DialogProc( UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	if( uMsg == WM_PAINT )
	{
		PAINTSTRUCT ps;
		HDC hdc = ::BeginPaint( GetHwnd(), &ps );
		if( hdc != NULL )
		{
			RECT rc;
			::GetClientRect( GetHwnd(), &rc );
			::FillRect( hdc, &rc, SfxThemeBgBrush() );
			int nContentW = rc.right - SDM_BORDER_LEFT - SDM_BORDER_RIGHT;
			if( nContentW > 80 )
				SfxVersionDrawContent( hdc, SDM_BORDER_LEFT, SDM_BORDER_TOP, nContentW, m_lpwszText, TRUE );
		}
		::EndPaint( GetHwnd(), &ps );
		return 1;
	}
	return CSfxDialog::DialogProc( uMsg, wParam, lParam );
}

void ShowSfxErrorDialog( LPCWSTR lpwszMessage )
{
	static bool fErrorShown = false;

	if( fErrorShown != false )
		return;
	fErrorShown = true;

	// Silent mode: a modal box would hang the process with no visible window
	if( GUIMode == GUIMODE_HIDDEN )
	{
		CSfxStringU line = L"[error] ";
		line += lpwszMessage;
		SfxLogAppend( line );
		return;
	}

	CSfxDialog_Error	dlg;
#ifdef _SFX_USE_WIN7_PROGRESSBAR
	if( ::IsWindow(hwndExtractDlg) != FALSE && ::IsBadReadPtr(pwndExtractDialog,sizeof(CSfxDialog_Extract)) == FALSE )
		pwndExtractDialog->SetTaskbarState( TBPF_ERROR );
#endif // _SFX_USE_WIN7_PROGRESSBAR
	dlg.Show( SD_OK|SD_ICONSTOP, lpwszErrorTitle, lpwszMessage, hwndExtractDlg );
}

#ifdef _SFX_USE_WARNINGS
	INT_PTR ShowSfxWarningDialog( LPCWSTR lpwszMessage )
	{
		CSfxDialog_Warning	dlg;
	#ifdef _SFX_USE_WIN7_PROGRESSBAR
		if( ::IsWindow(hwndExtractDlg) != FALSE && ::IsBadReadPtr(pwndExtractDialog,sizeof(CSfxDialog_Extract)) == FALSE )
			pwndExtractDialog->SetTaskbarState( TBPF_PAUSED );
	#endif // _SFX_USE_WIN7_PROGRESSBAR
		return dlg.Show( SD_YESNO|SD_ICONWARNING, lpwszWarningTitle, lpwszMessage, hwndExtractDlg );
	}
#endif // _SFX_USE_WARNINGS

void SfxErrorDialog( BOOL fUseLastError, UINT idFormat, ... )
{
	WCHAR buf[1024];
	va_list va;

	LPCWSTR lpwszFormat = GetLanguageString( idFormat );
	va_start( va, idFormat );
	// bounded formatting (shlwapi): a long path must not overrun buf
	wvnsprintfW( buf, _countof( buf ), lpwszFormat, va );
	buf[_countof( buf ) - 1] = L'\0';

	if( fUseLastError != FALSE )
	{
		LPWSTR lpMsgBuf;
		DWORD dwLastError = ::GetLastError();
		if( ::FormatMessage( FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
							 NULL, dwLastError, idSfxLang,
							 (LPWSTR)&lpMsgBuf, 0, &va ) != 0 ||
			::FormatMessage( FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
							 NULL, dwLastError, 0,
							 (LPWSTR)&lpMsgBuf, 0, &va ) != 0 )
		{
			int nMessageLength = lstrlen(buf);
			LPWSTR lpszFullMessage = new WCHAR[lstrlen(lpMsgBuf)+nMessageLength+2];
			lstrcpy( lpszFullMessage, buf );
			lpszFullMessage[nMessageLength] = L'\n';
			lstrcpy( lpszFullMessage+nMessageLength+1, lpMsgBuf );
			ShowSfxErrorDialog( lpszFullMessage );
			delete[] lpszFullMessage;
			::LocalFree( lpMsgBuf );
			return;
		}
	}
	ShowSfxErrorDialog( buf );
}

BOOL ExtractDialog()
{
	UINT	uType = SD_CANCEL;
	if( lpwszExtractDialogText == NULL )
		lpwszExtractDialogText = L"";

	if( (GUIFlags&GUIFLAGS_USEICON) != 0 )
		uType |= SD_ICONMODULE;
	CSfxDialog_Extract	dlg;
	return (BOOL)dlg.Show( uType, lpwszExtractTitle, lpwszExtractDialogText );
}

#if defined(_SFX_USE_SFXAPI) || defined(_SFX_USE_COMPRESSED_CONFIG)
	BOOL CSfxDialog_SfxApiPrepare::OnInitDialog()
	{
		RECT	rc;
		POINT	pt;
		BOOL	bRet = CSfxDialog::OnInitDialog();
		ShowControl( SDC_BUTTON1, FALSE );
		ShowControl( SDC_BUTTON2, FALSE );
		GetDlgItemRect( SDC_BUTTON1, &rc );
		pt.x = rc.left; pt.y = rc.top;
		::ClientToScreen( GetHwnd(), &pt );
		GetWindowRect( GetHwnd(), &rc );
		SetWindowPos( GetHwnd(), NULL, 0,0, (rc.right-rc.left), pt.y-rc.top, SWP_NOZORDER|SWP_NOMOVE );
		::SetWindowLong( GetHwnd(), GWL_STYLE, WS_BORDER );
		::SetWindowLong( GetHwnd(), GWL_EXSTYLE, WS_EX_TOPMOST );
		::GetWindowRect( GetHwnd(), &rc );
		SetDlgItemPos( SDC_TEXT, 0,0, rc.right-rc.left, rc.bottom-rc.top, SWP_NOZORDER );
		::SetWindowLong( GetDlgItem(SDC_TEXT), GWL_STYLE, ::GetWindowLong(GetDlgItem(SDC_TEXT),GWL_STYLE)|SS_CENTER|SS_CENTER|SS_CENTERIMAGE|WS_VISIBLE );
		return bRet;
	}

	HRESULT WINAPI CSfxDialog_SfxApiPrepare::ShowThread( CSfxDialog_SfxApiPrepare * pThis )
	{
		pThis->CSfxDialog::Show( 0, lpwszTitle, ::GetLanguageString(STR_SFXAPI_PREPARE) );
		return S_OK;
	}

	void CSfxDialog_SfxApiPrepare::OnCancel()
	{
#ifdef _SFX_USE_TEST
		if( TSD_Flags.IsEmpty() == false )
			EndDialog(0);
#endif // _SFX_USE_TEST
	}

	void CSfxDialog_SfxApiPrepare::Show()
	{
		if( IsWindow() == FALSE )
			::CreateThread( NULL, 0, (LPTHREAD_START_ROUTINE)CSfxDialog_SfxApiPrepare::ShowThread, this, 0, NULL );
		else
		{
			SetWindowText( GetHwnd(), lpwszTitle );
			SetDlgItemText( SDC_TEXT, ::GetLanguageString(STR_SFXAPI_PREPARE) );
		}
	}

	void CSfxDialog_SfxApiPrepare::Hide()
	{
		if( ::IsWindow(GetHwnd()) != FALSE )
			EndDialog(0);
	}
#endif // defined(_SFX_USE_SFXAPI) || defined(_SFX_USE_COMPRESSED_CONFIG)
