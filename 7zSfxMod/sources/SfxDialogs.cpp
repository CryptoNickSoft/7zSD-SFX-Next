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

static HWND s_hwndWizardHost = NULL;
static WNDPROC s_pfnWizardBrowseOldProc = NULL;
static HFONT s_hWizardBodyFont = NULL;
static HFONT s_hWizardTitleFont = NULL;
static int s_nWizardHostDpi = 96;
static BOOL s_fWizardHostReused = FALSE;
static const UINT SFX_WIZARD_PAGE_END_MSG = WM_APP + 77;
BOOL g_fSfxWizardPageBack = FALSE;
#ifdef _SFX_CLASSIC
static HWND s_hwndClassicParked = NULL;
static const UINT SFX_CLASSIC_MODAL_END_MSG = WM_APP + 78;
#endif
HWND SfxGetWizardHostWindow()
{
	if( s_hwndWizardHost != NULL && ::IsWindow( s_hwndWizardHost ) != FALSE )
		return s_hwndWizardHost;
	return NULL;
}

static HFONT SfxWizardHostBodyFont()
{
	if( s_hWizardBodyFont == NULL )
	{
		NONCLIENTMETRICS ncm;
		::ZeroMemory( &ncm, sizeof( ncm ) );
		ncm.cbSize = sizeof( ncm );
		if( ::SystemParametersInfoW( SPI_GETNONCLIENTMETRICS, sizeof( ncm ), &ncm, 0 ) != FALSE )
			s_hWizardBodyFont = ::CreateFontIndirectW( &ncm.lfMessageFont );
		if( s_hWizardBodyFont == NULL )
			s_hWizardBodyFont = (HFONT)::GetStockObject( DEFAULT_GUI_FONT );
	}
	return s_hWizardBodyFont;
}

static HFONT SfxWizardHostTitleFont()
{
	if( s_hWizardTitleFont == NULL )
	{
		NONCLIENTMETRICS ncm;
		::ZeroMemory( &ncm, sizeof( ncm ) );
		ncm.cbSize = sizeof( ncm );
		if( ::SystemParametersInfoW( SPI_GETNONCLIENTMETRICS, sizeof( ncm ), &ncm, 0 ) != FALSE )
		{
			LOGFONT lf = ncm.lfMessageFont;
			lf.lfHeight = -::MulDiv( 15, s_nWizardHostDpi, 96 );
			lf.lfWeight = FW_SEMIBOLD;
			s_hWizardTitleFont = ::CreateFontIndirectW( &lf );
		}
	}
	return s_hWizardTitleFont;
}

BOOL SfxThemeIsDark()
{
#ifdef _SFX_CLASSIC
	// The classic 7zSFXTools dialog build never follows the Windows theme:
	// all of its windows stay light in both light and dark Windows themes.
	return FALSE;
#else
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
#endif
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

static HBRUSH SfxWizardHeaderBrush()
{
	static HBRUSH s_hbrLight = NULL;
	static HBRUSH s_hbrDark = NULL;
	if( SfxThemeIsDark() != FALSE )
	{
		if( s_hbrDark == NULL )
			s_hbrDark = ::CreateSolidBrush( RGB( 0x24, 0x24, 0x24 ) );
		if( s_hbrDark != NULL )
			return s_hbrDark;
	}
	if( s_hbrLight == NULL )
		s_hbrLight = ::CreateSolidBrush( RGB( 0xFF, 0xFF, 0xFF ) );
	return s_hbrLight != NULL ? s_hbrLight : SfxThemeBgBrush();
}

static HBRUSH SfxWizardFooterBrush()
{
	static HBRUSH s_hbrLight = NULL;
	static HBRUSH s_hbrDark = NULL;
	if( SfxThemeIsDark() != FALSE )
	{
		if( s_hbrDark == NULL )
			s_hbrDark = ::CreateSolidBrush( RGB( 0x2A, 0x2A, 0x2A ) );
		if( s_hbrDark != NULL )
			return s_hbrDark;
	}
	if( s_hbrLight == NULL )
		s_hbrLight = ::CreateSolidBrush( RGB( 0xF0, 0xF0, 0xF0 ) );
	return s_hbrLight != NULL ? s_hbrLight : SfxThemeBgBrush();
}

static COLORREF SfxWizardFooterBg()
{
	return SfxThemeIsDark() != FALSE ? RGB( 0x2A, 0x2A, 0x2A ) : RGB( 0xF0, 0xF0, 0xF0 );
}

static COLORREF SfxWizardHeaderText()
{
	return SfxThemeIsDark() != FALSE ? RGB( 0xF4, 0xF4, 0xF4 ) : RGB( 0x11, 0x11, 0x11 );
}

static COLORREF SfxWizardSeparator()
{
	return SfxThemeIsDark() != FALSE ? RGB( 0x3A, 0x3A, 0x3A ) : RGB( 0xD6, 0xD6, 0xD6 );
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
#ifdef _SFX_CLASSIC
	// No dark-mode opt-in for the classic dialog build: its windows and the
	// common controls inside them must keep the standard system look.
	return;
#endif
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
#ifdef _SFX_CLASSIC
	UNREFERENCED_PARAMETER( hwnd );
	return;
#endif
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
	return ( nCtlID == SDC_BUTTON1 || nCtlID == SDC_BUTTON2 || nCtlID == SDC_BACK ||
			nCtlID == SDC_EXTRACTPATHBROWSE ) ? TRUE : FALSE;
}

static HICON SfxUacShieldIcon()
{
	static HICON s_hShield = NULL;
	static BOOL s_fTried = FALSE;
	if( s_fTried == FALSE )
	{
		s_fTried = TRUE;
		SHSTOCKICONINFO sii;
		::ZeroMemory( &sii, sizeof( sii ) );
		sii.cbSize = sizeof( sii );
		if( ::SHGetStockIconInfo( SIID_SHIELD, SHGSI_ICON | SHGSI_SMALLICON, &sii ) == S_OK )
			s_hShield = sii.hIcon;
	}
	return s_hShield;
}
static BOOL SfxDrawButton( LPDRAWITEMSTRUCT dis, BOOL fWizard )
{
	if( dis == NULL || dis->CtlType != ODT_BUTTON || dis->hDC == NULL )
		return FALSE;
	BOOL fDark = SfxThemeIsDark();
	if( SfxDarkIsButton( dis->CtlID ) == FALSE )
		return FALSE;
	if( fWizard == FALSE && fDark == FALSE )
		return FALSE;

	HDC hdc = dis->hDC;
	RECT rc = dis->rcItem;
	BOOL fDisabled = ( dis->itemState & (ODS_DISABLED|ODS_GRAYED) ) != 0;
	BOOL fPressed = ( dis->itemState & ODS_SELECTED ) != 0;
	BOOL fBrowse = ( dis->CtlID == SDC_EXTRACTPATHBROWSE ) ? TRUE : FALSE;
	LRESULT lrDef = ::SendMessage( ::GetParent( dis->hwndItem ), DM_GETDEFID, 0, 0 );
	BOOL fDefault = ( HIWORD( lrDef ) == DC_HASDEFID && (UINT)LOWORD( lrDef ) == dis->CtlID ) ? TRUE : FALSE;

	COLORREF crBg, crBgPress, crBorder, crBorderOff, crAccent, crText, crTextOff, crFocus;
	if( fWizard != FALSE && fDark == FALSE )
	{
		crBg = RGB( 0xF3, 0xF3, 0xF3 );
		crBgPress = RGB( 0xE5, 0xE5, 0xE5 );
		crBorder = RGB( 0xA0, 0xA0, 0xA0 );
		crBorderOff = RGB( 0xC8, 0xC8, 0xC8 );
		crAccent = RGB( 0x00, 0x78, 0xD7 );
		crText = RGB( 0x1A, 0x1A, 0x1A );
		crTextOff = RGB( 0x90, 0x90, 0x90 );
		crFocus = RGB( 0x00, 0x78, 0xD7 );
	}
	else
	{
		crBg = SFX_DARK_BTN_BG;
		crBgPress = SFX_DARK_BTN_BG_PRESS;
		crBorder = SFX_DARK_BTN_BORDER;
		crBorderOff = SFX_DARK_BTN_BORDER_OFF;
		crAccent = SFX_DARK_BTN_ACCENT;
		crText = SFX_DARK_BTN_TEXT;
		crTextOff = SFX_DARK_BTN_TEXT_OFF;
		crFocus = SFX_DARK_BTN_FOCUS;
	}

	HBRUSH hbrParent = ( fWizard != FALSE && fBrowse == FALSE ) ? SfxWizardFooterBrush() : SfxThemeBgBrush();
	::FillRect( hdc, &rc, hbrParent );

	HBRUSH hbrBtn = ::CreateSolidBrush( fPressed ? crBgPress : crBg );
	HPEN hpen = ::CreatePen( PS_SOLID, 1, fDisabled ? crBorderOff : ( fDefault ? crAccent : crBorder ) );
	HGDIOBJ hOldBrush = ::SelectObject( hdc, hbrBtn );
	HGDIOBJ hOldPen = ::SelectObject( hdc, hpen );
	int nRadius = fWizard != FALSE ? 4 : 8;
	::RoundRect( hdc, rc.left, rc.top, rc.right, rc.bottom, nRadius, nRadius );
	::SelectObject( hdc, hOldPen );
	::SelectObject( hdc, hOldBrush );
	::DeleteObject( hpen );
	::DeleteObject( hbrBtn );

	if( fBrowse == FALSE )
	{
		WCHAR szText[128];
		szText[0] = L'\0';
		::GetWindowTextW( dis->hwndItem, szText, 128 );
		HICON hShield = NULL;
		if( dis->CtlID == SDC_BUTTON1 && ::GetPropW( dis->hwndItem, L"SfxUacShield" ) != NULL )
			hShield = SfxUacShieldIcon();
		if( szText[0] != L'\0' || hShield != NULL )
		{
			::SetBkMode( hdc, TRANSPARENT );
			::SetTextColor( hdc, fDisabled ? crTextOff : crText );
			HFONT hFont = (HFONT)::SendMessage( dis->hwndItem, WM_GETFONT, 0, 0 );
			HGDIOBJ hOldFont = NULL;
			if( hFont != NULL )
				hOldFont = ::SelectObject( hdc, hFont );
			if( hShield != NULL )
			{
				int nIconCx = ::GetSystemMetrics( SM_CXSMICON );
				int nIconCy = ::GetSystemMetrics( SM_CYSMICON );
				if( nIconCx < 1 ) nIconCx = 16;
				if( nIconCy < 1 ) nIconCy = 16;
				SIZE szTextSize = { 0, 0 };
				if( szText[0] != L'\0' )
					::GetTextExtentPoint32W( hdc, szText, lstrlenW( szText ), &szTextSize );
				int nGap = nIconCx / 4;
				if( nGap < 3 ) nGap = 3;
				int nTotalW = nIconCx + ( szTextSize.cx > 0 ? nGap + szTextSize.cx : 0 );
				int nX = rc.left + ( ( rc.right - rc.left ) - nTotalW ) / 2;
				if( nX < rc.left + 4 ) nX = rc.left + 4;
				int nIconY = rc.top + ( ( rc.bottom - rc.top ) - nIconCy ) / 2;
				::DrawIconEx( hdc, nX, nIconY, hShield, nIconCx, nIconCy, 0, NULL, DI_NORMAL );
				if( szTextSize.cx > 0 )
				{
					RECT rt = rc;
					rt.left = nX + nIconCx + nGap;
					rt.right -= 4;
					if( rt.left < rt.right )
						::DrawTextW( hdc, szText, -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS );
				}
			}
			else
			{
				RECT rt = rc;
				::DrawTextW( hdc, szText, -1, &rt, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS );
			}
			if( hOldFont != NULL )
				::SelectObject( hdc, hOldFont );
		}
	}	if( fBrowse != FALSE )
	{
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
		RECT rf = rc;
		::InflateRect( &rf, fWizard != FALSE ? -2 : -3, fWizard != FALSE ? -2 : -3 );
		HPEN hpenFocus = ::CreatePen( PS_SOLID, 1, crFocus );
		HGDIOBJ hOldPenF = ::SelectObject( hdc, hpenFocus );
		HGDIOBJ hOldBrushF = ::SelectObject( hdc, ::GetStockObject( NULL_BRUSH ) );
		::RoundRect( hdc, rf.left, rf.top, rf.right, rf.bottom, fWizard != FALSE ? 2 : 6, fWizard != FALSE ? 2 : 6 );
		::SelectObject( hdc, hOldBrushF );
		::SelectObject( hdc, hOldPenF );
		::DeleteObject( hpenFocus );
	}
	return TRUE;
}

// Anti-aliased radio glyph: GDI Ellipse draws a jagged 15-px ring and the
// checked dot drifts half a pixel up-left because of exclusive right/bottom
// bounds. Supersample the circle so the ring is smooth and both shapes share
// exactly the same center at any DPI.
static void SfxDrawRadioGlyph( HDC hdc, int nLeft, int nTop, int nBox,
		COLORREF crBg, COLORREF crRing, COLORREF crDot, BOOL fChecked )
{
	const int nSS = 8;
	const int nTotal = nSS * nSS;
	double cx = nLeft + (double)nBox * 0.5;
	double cy = nTop + (double)nBox * 0.5;
	double fOuter = (double)nBox * 0.5 - 0.5;
	if( fOuter < 4.0 ) fOuter = 4.0;
	double fRingW = (double)nBox / 15.0 * 1.25;
	if( fRingW < 1.0 ) fRingW = 1.0;
	double fInner = fOuter - fRingW;
	if( fInner < 0.0 ) fInner = 0.0;
	double fDot = (double)nBox * 0.25;
	double fOuter2 = fOuter * fOuter;
	double fInner2 = fInner * fInner;
	double fDot2 = fDot * fDot;
	int nBgR = GetRValue( crBg ), nBgG = GetGValue( crBg ), nBgB = GetBValue( crBg );
	int nRingR = GetRValue( crRing ), nRingG = GetGValue( crRing ), nRingB = GetBValue( crRing );
	int nDotR = GetRValue( crDot ), nDotG = GetGValue( crDot ), nDotB = GetBValue( crDot );
	for( int y = nTop; y < nTop + nBox; y++ )
	{
		for( int x = nLeft; x < nLeft + nBox; x++ )
		{
			int nSumR = 0, nSumG = 0, nSumB = 0;
			for( int sy = 0; sy < nSS; sy++ )
			{
				double py = y + ( (double)sy + 0.5 ) / nSS;
				double dy = py - cy;
				for( int sx = 0; sx < nSS; sx++ )
				{
					double px = x + ( (double)sx + 0.5 ) / nSS;
					double dx = px - cx;
					double d2 = dx * dx + dy * dy;
					if( fChecked != FALSE && d2 <= fDot2 )
					{
						nSumR += nDotR; nSumG += nDotG; nSumB += nDotB;
					}
					else if( d2 <= fOuter2 && d2 >= fInner2 )
					{
						nSumR += nRingR; nSumG += nRingG; nSumB += nRingB;
					}
					else
					{
						nSumR += nBgR; nSumG += nBgG; nSumB += nBgB;
					}
				}
			}
			COLORREF cr = RGB( ( nSumR + nTotal / 2 ) / nTotal,
					( nSumG + nTotal / 2 ) / nTotal,
					( nSumB + nTotal / 2 ) / nTotal );
			::SetPixel( hdc, x, y, cr );
		}
	}
}

static BOOL SfxDrawRadio( LPDRAWITEMSTRUCT dis )
{
	if( dis == NULL || dis->CtlType != ODT_BUTTON || dis->hDC == NULL )
		return FALSE;
	if( dis->CtlID != SDC_INSTALLSCOPE_USER && dis->CtlID != SDC_INSTALLSCOPE_ALL )
		return FALSE;
	HDC hdc = dis->hDC;
	RECT rc = dis->rcItem;
	BOOL fDisabled = ( ( dis->itemState & (ODS_DISABLED|ODS_GRAYED) ) != 0 ||
			::IsWindowEnabled( dis->hwndItem ) == FALSE ) ? TRUE : FALSE;
	BOOL fChecked = ( ::GetPropW( dis->hwndItem, L"SfxRadioChecked" ) != NULL ) ? TRUE : FALSE;
	BOOL fDark = SfxThemeIsDark();
	::FillRect( hdc, &rc, SfxThemeBgBrush() );
	int nDpi = 96;
	{
		HDC hdcScreen = ::GetDC( NULL );
		if( hdcScreen != NULL )
		{
			int n = ::GetDeviceCaps( hdcScreen, LOGPIXELSX );
			if( n > 0 ) nDpi = n;
			::ReleaseDC( NULL, hdcScreen );
		}
	}
	int nBox = ::MulDiv( 15, nDpi, 96 );
	if( nBox < 10 ) nBox = 10;
	int nTop = rc.top + ( ( rc.bottom - rc.top ) - nBox ) / 2;
	int nLeft = rc.left + ::MulDiv( 2, nDpi, 96 );
	COLORREF crRing, crDot, crText;
	if( fDark != FALSE )
	{
		crRing = fDisabled != FALSE ? RGB( 0x60, 0x60, 0x60 ) :
				( fChecked != FALSE ? RGB( 0x60, 0xCD, 0xFF ) : RGB( 0xA8, 0xA8, 0xA8 ) );
		crDot = fDisabled != FALSE ? RGB( 0x70, 0x70, 0x70 ) : RGB( 0x60, 0xCD, 0xFF );
		crText = fDisabled != FALSE ? RGB( 0x8A, 0x8A, 0x8A ) : SfxThemeText();
	}
	else
	{
		crRing = fDisabled != FALSE ? RGB( 0xA8, 0xA8, 0xA8 ) :
				( fChecked != FALSE ? RGB( 0x00, 0x78, 0xD7 ) : RGB( 0x60, 0x60, 0x60 ) );
		crDot = fDisabled != FALSE ? RGB( 0xA8, 0xA8, 0xA8 ) : RGB( 0x00, 0x78, 0xD7 );
		crText = fDisabled != FALSE ? ::GetSysColor( COLOR_GRAYTEXT ) : SfxThemeText();
	}
	SfxDrawRadioGlyph( hdc, nLeft, nTop, nBox, SfxThemeBg(), crRing, crDot, fChecked );
	WCHAR szText[256];
	szText[0] = L'\0';
	::GetWindowTextW( dis->hwndItem, szText, 256 );
	if( szText[0] != L'\0' )
	{
		HFONT hFont = (HFONT)::SendMessage( dis->hwndItem, WM_GETFONT, 0, 0 );
		HGDIOBJ hOldFont = NULL;
		if( hFont != NULL )
			hOldFont = ::SelectObject( hdc, hFont );
		::SetBkMode( hdc, TRANSPARENT );
		::SetTextColor( hdc, crText );
		RECT rt = rc;
		rt.left = nLeft + nBox + ::MulDiv( 8, nDpi, 96 );
		rt.right -= ::MulDiv( 4, nDpi, 96 );
		::DrawTextW( hdc, szText, -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS );
		if( hOldFont != NULL )
			::SelectObject( hdc, hOldFont );
	}
	if( ( dis->itemState & ODS_FOCUS ) != 0 && fDisabled == FALSE )
	{
		RECT rf = rc;
		rf.left = nLeft + nBox;
		::InflateRect( &rf, -2, -2 );
		::DrawFocusRect( hdc, &rf );
	}
	return TRUE;
}
static LRESULT CALLBACK SfxPasswordRevealProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	WNDPROC pOld = (WNDPROC)::GetPropW( hwnd, L"SfxRevealOldProc" );
	if( uMsg == WM_MOUSEMOVE )
	{
		if( ::GetPropW( hwnd, L"SfxRevealHot" ) == NULL )
		{
			TRACKMOUSEEVENT tme;
			::ZeroMemory( &tme, sizeof( tme ) );
			tme.cbSize = sizeof( tme );
			tme.dwFlags = TME_LEAVE;
			tme.hwndTrack = hwnd;
			::TrackMouseEvent( &tme );
			::SetPropW( hwnd, L"SfxRevealHot", (HANDLE)1 );
			::InvalidateRect( hwnd, NULL, FALSE );
		}
	}
	else if( uMsg == WM_MOUSELEAVE )
	{
		if( ::GetPropW( hwnd, L"SfxRevealHot" ) != NULL )
		{
			::RemovePropW( hwnd, L"SfxRevealHot" );
			::InvalidateRect( hwnd, NULL, FALSE );
		}
	}
	else if( uMsg == WM_NCDESTROY )
	{
		if( pOld != NULL )
		{
			::SetWindowLongPtrW( hwnd, GWLP_WNDPROC, (LONG_PTR)pOld );
			::RemovePropW( hwnd, L"SfxRevealOldProc" );
		}
	}
	if( pOld != NULL )
		return ::CallWindowProcW( pOld, hwnd, uMsg, wParam, lParam );
	return ::DefWindowProcW( hwnd, uMsg, wParam, lParam );
}

static BOOL SfxDrawPasswordReveal( LPDRAWITEMSTRUCT dis )
{
	if( dis == NULL || dis->CtlType != ODT_BUTTON || dis->hDC == NULL )
		return FALSE;
	if( dis->CtlID != SDC_PASSWORDREVEAL )
		return FALSE;
	HDC hdc = dis->hDC;
	RECT rc = dis->rcItem;
	BOOL fDark = SfxThemeIsDark();
	BOOL fDisabled = ( ( dis->itemState & (ODS_DISABLED|ODS_GRAYED) ) != 0 ||
			::IsWindowEnabled( dis->hwndItem ) == FALSE ) ? TRUE : FALSE;
	BOOL fPressed = ( dis->itemState & ODS_SELECTED ) != 0;
	BOOL fHot = ( ::GetPropW( dis->hwndItem, L"SfxRevealHot" ) != NULL ) ? TRUE : FALSE;
	BOOL fShown = ( ::GetPropW( dis->hwndItem, L"SfxPasswordShown" ) != NULL ) ? TRUE : FALSE;

	::FillRect( hdc, &rc, SfxThemeBgBrush() );

	int nDpi = 96;
	{
		HDC hdcScreen = ::GetDC( NULL );
		if( hdcScreen != NULL )
		{
			int n = ::GetDeviceCaps( hdcScreen, LOGPIXELSX );
			if( n > 0 ) nDpi = n;
			::ReleaseDC( NULL, hdcScreen );
		}
	}
	int nRadius = ::MulDiv( 4, nDpi, 96 );
	if( ( fHot != FALSE || fPressed != FALSE ) && fDisabled == FALSE )
	{
		COLORREF crHover = ( fPressed != FALSE ) ?
				( fDark != FALSE ? RGB( 0x3A, 0x3A, 0x3A ) : RGB( 0xDD, 0xDD, 0xDD ) ) :
				( fDark != FALSE ? RGB( 0x30, 0x30, 0x30 ) : RGB( 0xEC, 0xEC, 0xEC ) );
		HBRUSH hbrHover = ::CreateSolidBrush( crHover );
		HPEN hpenHover = ::CreatePen( PS_SOLID, 1, crHover );
		if( hbrHover != NULL && hpenHover != NULL )
		{
			HGDIOBJ hOldB = ::SelectObject( hdc, hbrHover );
			HGDIOBJ hOldP = ::SelectObject( hdc, hpenHover );
			::RoundRect( hdc, rc.left + 1, rc.top + 1, rc.right - 1, rc.bottom - 1, nRadius, nRadius );
			::SelectObject( hdc, hOldP );
			::SelectObject( hdc, hOldB );
		}
		if( hpenHover != NULL ) ::DeleteObject( hpenHover );
		if( hbrHover != NULL ) ::DeleteObject( hbrHover );
	}

	COLORREF crIcon;
	if( fDisabled != FALSE )
		crIcon = fDark != FALSE ? RGB( 0x6A, 0x6A, 0x6A ) : RGB( 0xB4, 0xB4, 0xB4 );
	else if( fHot != FALSE || fPressed != FALSE )
		crIcon = fDark != FALSE ? RGB( 0x60, 0xCD, 0xFF ) : RGB( 0x00, 0x78, 0xD7 );
	else
		crIcon = fDark != FALSE ? RGB( 0xA8, 0xA8, 0xA8 ) : RGB( 0x60, 0x60, 0x60 );

	int nW = rc.right - rc.left;
	int nH = rc.bottom - rc.top;
	int nIcon = ::MulDiv( 16, nDpi, 96 );
	int nMaxIcon = ( nW < nH ? nW : nH ) - ::MulDiv( 6, nDpi, 96 );
	if( nMaxIcon < 10 ) nMaxIcon = ( nW < nH ? nW : nH ) - 2;
	if( nIcon > nMaxIcon ) nIcon = nMaxIcon;
	if( nIcon < 8 ) nIcon = 8;
	int nCx = ( rc.left + rc.right ) / 2;
	int nCy = ( rc.top + rc.bottom ) / 2;
	int nHalfW = nIcon / 2;
	int nEyeH = ::MulDiv( nIcon, 10, 16 );
	int nCtrl = ::MulDiv( nEyeH, 2, 3 );
	int nPenW = nIcon >= 20 ? 2 : 1;
	POINT pts[7];
	pts[0].x = nCx - nHalfW; pts[0].y = nCy;
	pts[1].x = nCx - nHalfW / 2; pts[1].y = nCy - nCtrl;
	pts[2].x = nCx + nHalfW / 2; pts[2].y = nCy - nCtrl;
	pts[3].x = nCx + nHalfW; pts[3].y = nCy;
	pts[4].x = nCx + nHalfW / 2; pts[4].y = nCy + nCtrl;
	pts[5].x = nCx - nHalfW / 2; pts[5].y = nCy + nCtrl;
	pts[6].x = nCx - nHalfW; pts[6].y = nCy;

	HPEN hPen = ::CreatePen( PS_SOLID, nPenW, crIcon );
	if( hPen != NULL )
	{
		HGDIOBJ hOldPen = ::SelectObject( hdc, hPen );
		HGDIOBJ hOldBrush = ::SelectObject( hdc, ::GetStockObject( NULL_BRUSH ) );
		::PolyBezier( hdc, pts, 7 );
		int nPupilR = ::MulDiv( nIcon, 15, 100 );
		if( nPupilR < 2 ) nPupilR = 2;
		HBRUSH hbrPupil = ::CreateSolidBrush( crIcon );
		if( hbrPupil != NULL )
		{
			::SelectObject( hdc, hbrPupil );
			::SelectObject( hdc, ::GetStockObject( NULL_PEN ) );
			::Ellipse( hdc, nCx - nPupilR, nCy - nPupilR, nCx + nPupilR + 1, nCy + nPupilR + 1 );
			::DeleteObject( hbrPupil );
		}
		if( fShown != FALSE )
		{
			HPEN hPenSlash = ::CreatePen( PS_SOLID, nPenW, crIcon );
			if( hPenSlash != NULL )
			{
				::SelectObject( hdc, hPenSlash );
				int nSlX = ::MulDiv( nIcon, 36, 100 );
				int nSlY = ::MulDiv( nIcon, 38, 100 );
				::MoveToEx( hdc, nCx - nSlX, nCy + nSlY, NULL );
				::LineTo( hdc, nCx + nSlX, nCy - nSlY );
				::SelectObject( hdc, hOldPen );
				::DeleteObject( hPenSlash );
			}
			else
				::SelectObject( hdc, hOldPen );
		}
		else
			::SelectObject( hdc, hOldPen );
		::SelectObject( hdc, hOldBrush );
		::DeleteObject( hPen );
	}
	return TRUE;
}
struct SfxContentsNode
{
	CSfxStringU	m_name;
	int			m_parent;
	int			m_firstChild;
	int			m_lastChild;
	int			m_nextSibling;
	BOOL		m_fDir;
	BOOL		m_fExpanded;
	SfxContentsNode() : m_parent(-1), m_firstChild(-1), m_lastChild(-1),
			m_nextSibling(-1), m_fDir(FALSE), m_fExpanded(FALSE) {};
};

static CObjectVector<SfxContentsNode> s_contentsTree;
static CObjectVector<int> s_contentsVisible;
static HICON s_hIconFolder = NULL;
static HICON s_hIconFile = NULL;
static HWND s_hwndContentsList = NULL;
static WNDPROC s_pfnContentsOldProc = NULL;

static HICON SfxContentsIcon( BOOL fDir )
{
	HICON * p = ( fDir != FALSE ) ? &s_hIconFolder : &s_hIconFile;
	if( *p == NULL )
	{
		SHSTOCKICONINFO sii;
		memset( &sii, 0, sizeof( sii ) );
		sii.cbSize = sizeof( sii );
		if( ::SHGetStockIconInfo( ( fDir != FALSE ) ? SIID_FOLDER : SIID_DOCNOASSOC,
				SHGSI_ICON | SHGSI_SMALLICON, &sii ) == S_OK )
			*p = sii.hIcon;
	}
	return *p;
}

static int SfxContentsDepth( int nodeIndex )
{
	int depth = 0;
	while( nodeIndex > 0 )
	{
		nodeIndex = s_contentsTree[ nodeIndex ].m_parent;
		if( nodeIndex > 0 )
			depth++;
	}
	return depth;
}

static void SfxContentsDrawNode( HDC hdc, const RECT * prc, int nodeIndex, COLORREF crText )
{
	if( nodeIndex <= 0 || nodeIndex >= (int)s_contentsTree.Size() )
		return;
	const SfxContentsNode & node = s_contentsTree[ nodeIndex ];
	int h = prc->bottom - prc->top;
	int x = prc->left + 4 + SfxContentsDepth( nodeIndex ) * 16;
	if( node.m_fDir != FALSE && node.m_firstChild >= 0 )
	{
		RECT rb;
		rb.left = x;
		rb.right = x + 11;
		rb.top = prc->top + ( h - 11 ) / 2;
		rb.bottom = rb.top + 11;
		HPEN pen = ::CreatePen( PS_SOLID, 1, crText );
		HGDIOBJ oldPen = ::SelectObject( hdc, pen );
		HGDIOBJ oldBrush = ::SelectObject( hdc, ::GetStockObject( NULL_BRUSH ) );
		::Rectangle( hdc, rb.left, rb.top, rb.right, rb.bottom );
		::MoveToEx( hdc, rb.left + 2, ( rb.top + rb.bottom ) / 2, NULL );
		::LineTo( hdc, rb.right - 2, ( rb.top + rb.bottom ) / 2 );
		if( node.m_fExpanded == FALSE )
		{
			::MoveToEx( hdc, ( rb.left + rb.right ) / 2, rb.top + 2, NULL );
			::LineTo( hdc, ( rb.left + rb.right ) / 2, rb.bottom - 2 );
		}
		::SelectObject( hdc, oldBrush );
		::SelectObject( hdc, oldPen );
		::DeleteObject( pen );
	}
	x += 15;
	HICON hIcon = SfxContentsIcon( node.m_fDir );
	if( hIcon != NULL )
	{
		int cx = ::GetSystemMetrics( SM_CXSMICON );
		int cy = ::GetSystemMetrics( SM_CYSMICON );
		::DrawIconEx( hdc, x, prc->top + ( h - cy ) / 2, hIcon, cx, cy, 0, NULL, DI_NORMAL );
	}
	x += ::GetSystemMetrics( SM_CXSMICON ) + 5;
	RECT rt = *prc;
	rt.left = x;
	rt.right -= 4;
	::DrawTextW( hdc, (LPCWSTR)node.m_name, -1, &rt,
			DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS );
}

static BOOL SfxDrawListBoxItem( LPDRAWITEMSTRUCT dis )
{
	if( dis == NULL || dis->CtlType != ODT_LISTBOX || dis->hDC == NULL || dis->hwndItem == NULL )
		return FALSE;
	HDC hdc = dis->hDC;
	RECT rc = dis->rcItem;
	BOOL fDark = SfxThemeIsDark();
	BOOL fSelected = ( dis->itemState & ODS_SELECTED ) != 0;
	BOOL fFocus = ( dis->itemState & ODS_FOCUS ) != 0;
	BOOL fDisabled = ( dis->itemState & (ODS_DISABLED|ODS_GRAYED) ) != 0;

	COLORREF crBg = SfxThemeBg();
	COLORREF crText = fDisabled ? ( fDark != FALSE ? RGB( 0x88, 0x88, 0x88 ) : ::GetSysColor( COLOR_GRAYTEXT ) ) : SfxThemeText();
	if( fSelected != FALSE )
	{
		if( fDark != FALSE )
		{
			crBg = RGB( 0x2D, 0x5B, 0x8C );
			crText = RGB( 0xFF, 0xFF, 0xFF );
		}
		else
		{
			crBg = ::GetSysColor( COLOR_HIGHLIGHT );
			crText = ::GetSysColor( COLOR_HIGHLIGHTTEXT );
		}
	}

	HBRUSH hbr = ::CreateSolidBrush( crBg );
	if( hbr != NULL )
	{
		::FillRect( hdc, &rc, hbr );
		::DeleteObject( hbr );
	}

	CSfxStringU strItem;
	LRESULT itemData = 0;
	if( dis->itemID != (UINT)-1 )
	{
		itemData = ::SendMessageW( dis->hwndItem, LB_GETITEMDATA, (WPARAM)dis->itemID, 0 );
		if( itemData <= 0 )
		{
			int nLen = (int)::SendMessageW( dis->hwndItem, LB_GETTEXTLEN, (WPARAM)dis->itemID, 0 );
			if( nLen > 0 )
			{
				LPWSTR pBuf = strItem.GetBuffer( nLen + 1 );
				if( pBuf != NULL )
				{
					::SendMessageW( dis->hwndItem, LB_GETTEXT, (WPARAM)dis->itemID, (LPARAM)pBuf );
					pBuf[ nLen ] = L'\0';
				}
				strItem.ReleaseBuffer();
			}
		}
	}

	HFONT hFont = (HFONT)::SendMessageW( dis->hwndItem, WM_GETFONT, 0, 0 );
	HGDIOBJ hOldFont = NULL;
	if( hFont != NULL )
		hOldFont = ::SelectObject( hdc, hFont );
	::SetBkMode( hdc, TRANSPARENT );
	::SetTextColor( hdc, crText );
	if( itemData > 0 )
		SfxContentsDrawNode( hdc, &rc, (int)itemData - 1, crText );
	else
	{
		RECT rt = rc;
		rt.left += 4;
		rt.right -= 4;
		if( strItem.IsEmpty() == false )
			::DrawTextW( hdc, (LPCWSTR)strItem, -1, &rt,
					DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS );
	}
	if( fFocus != FALSE && fSelected == FALSE )
	{
		RECT rf = rc;
		::InflateRect( &rf, -2, -2 );
		::DrawFocusRect( hdc, &rf );
	}
	if( hOldFont != NULL )
		::SelectObject( hdc, hOldFont );
	return TRUE;
}

static int SfxListBoxItemHeight( HWND hwndDlg, HFONT hFont, int nPadY )
{
	int nHeight = 0;
	HDC hdc = ::GetDC( hwndDlg );
	if( hdc != NULL )
	{
		HGDIOBJ hOld = NULL;
		if( hFont != NULL )
			hOld = ::SelectObject( hdc, hFont );
		TEXTMETRICW tm;
		if( ::GetTextMetricsW( hdc, &tm ) != FALSE )
			nHeight = tm.tmHeight;
		if( hOld != NULL )
			::SelectObject( hdc, hOld );
		::ReleaseDC( hwndDlg, hdc );
	}
	if( nHeight <= 0 )
		nHeight = 14;
	return nHeight + nPadY;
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

static void SfxDarkScrollRefresh( HWND hwndDlg );
static void SfxWizardSyncScrollBars( HWND hwndDlg );

static void SfxApplyDarkControls( HWND hwndDlg )
{
	if( hwndDlg == NULL )
		return;
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_BUTTON1 ) );
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_BUTTON2 ) );
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_BACK ) );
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

static void SfxApplyWizardButtons( HWND hwndDlg )
{
	if( hwndDlg == NULL )
		return;
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_BUTTON1 ) );
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_BUTTON2 ) );
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_BACK ) );
	SfxMakeButtonOwnerDraw( ::GetDlgItem( hwndDlg, SDC_EXTRACTPATHBROWSE ) );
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
	m_fWizardUi = FALSE;
#ifdef _SFX_CLASSIC
	m_fAllowWizardUi = FALSE;
#else
	m_fAllowWizardUi = TRUE;
#endif
	m_fWizardFixedPage = TRUE;
	m_fWizardNextButton = FALSE;
	m_fWizardWizardPage = TRUE;
	m_fWizardPersistentPage = FALSE;
	m_fWizardDestroyOnEnd = FALSE;
	m_nWizardPageResult = 0;
	m_hWizardTitleFont = NULL;
	m_nDpi = 96;
#ifdef _SFX_CLASSIC
	m_fClassicModal = FALSE;
	m_fClassicModalDone = FALSE;
	m_nClassicModalResult = 0;
#endif
	if( m_ptCenter.x == 0 && m_ptCenter.y == 0 )
	{
		m_ptCenter.x = ::GetSystemMetrics( SM_CXFULLSCREEN )/2;
		m_ptCenter.y = ::GetSystemMetrics( SM_CYFULLSCREEN )/2;
	}
}

CSfxDialog::~CSfxDialog()
{
}

BOOL CSfxDialog::EndDialog( INT_PTR nResult )
{
	if( m_fWizardPersistentPage != FALSE )
	{
		m_nWizardPageResult = nResult;
		HWND hWnd = GetHwnd();
		if( hWnd != NULL )
			::PostMessageW( hWnd, SFX_WIZARD_PAGE_END_MSG, (WPARAM)nResult, 0 );
		return TRUE;
	}
#ifdef _SFX_CLASSIC
	if( m_fClassicModal != FALSE )
	{
		m_nClassicModalResult = nResult;
		m_fClassicModalDone = TRUE;
		HWND hWnd = GetHwnd();
		if( hWnd != NULL )
			::PostMessageW( hWnd, SFX_CLASSIC_MODAL_END_MSG, 0, 0 );
		return TRUE;
	}
#endif
	return ::EndDialog( GetHwnd(), nResult );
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
		if( m_fWizardUi != FALSE )
			ResizeAndPosition();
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
	case WM_PAINT:
		if( m_uDlgResourceId == 0 && m_fWizardUi != FALSE )
		{
			PAINTSTRUCT ps;
			HDC hdc = ::BeginPaint( GetHwnd(), &ps );
			if( hdc != NULL )
			{
				WizardPaint( hdc );
				WizardPaintExtra( hdc );
			}
			::EndPaint( GetHwnd(), &ps );
			return TRUE;
		}
		break;
	case WM_DRAWITEM:
		if( SfxDrawPasswordReveal( (LPDRAWITEMSTRUCT)lParam ) != FALSE )
			return TRUE;
		if( SfxDrawRadio( (LPDRAWITEMSTRUCT)lParam ) != FALSE )
			return TRUE;
		if( SfxDrawButton( (LPDRAWITEMSTRUCT)lParam, m_fWizardUi ) != FALSE )
			return TRUE;
		if( SfxDrawListBoxItem( (LPDRAWITEMSTRUCT)lParam ) != FALSE )
			return TRUE;
		break;
	case WM_MEASUREITEM:
		{
			LPMEASUREITEMSTRUCT mis = (LPMEASUREITEMSTRUCT)lParam;
			if( mis != NULL && mis->CtlType == ODT_LISTBOX )
			{
				mis->itemHeight = (UINT)SfxListBoxItemHeight( GetHwnd(), m_hFont, WizardScale( 6 ) );
				return TRUE;
			}
		}
		break;
	case WM_CTLCOLORDLG:
		if( m_uDlgResourceId == 0 )
			return (INT_PTR)SfxThemeBgBrush();
		break;
	case WM_ERASEBKGND:
		if( m_uDlgResourceId == 0 )
		{
			if( m_fWizardUi != FALSE )
				return 1;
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
	case WM_CTLCOLORLISTBOX:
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
			HWND hCtl = (HWND)lParam;
			BOOL fFooter = ( m_fWizardUi != FALSE && hCtl != NULL &&
					hCtl == GetDlgItem( SDC_HOMEPAGE ) ) ? TRUE : FALSE;
			LPCWSTR lpwszHomeUrl = ( fFooter != FALSE ) ? GetTextConfigValue( CFG_HOMEPAGEURL ) : NULL;
			if( SfxLinkIsAttached( hCtl ) != FALSE )
				::SetTextColor( (HDC)wParam,
					SfxThemeIsDark() ? RGB( 0x66, 0xAA, 0xFF ) : SfxLinkColor( hCtl ) );
			else if( fFooter != FALSE && ( lpwszHomeUrl == NULL || lpwszHomeUrl[0] == L'\0' ) )
				::SetTextColor( (HDC)wParam,
					SfxThemeIsDark() ? RGB( 0x80, 0x80, 0x80 ) : ::GetSysColor( COLOR_GRAYTEXT ) );
			else
				::SetTextColor( (HDC)wParam, SfxThemeText() );
			::SetBkMode( (HDC)wParam, TRANSPARENT );
			::SetBkColor( (HDC)wParam, fFooter ? SfxWizardFooterBg() : SfxThemeBg() );
			return (INT_PTR)( fFooter ? SfxWizardFooterBrush() : SfxThemeBgBrush() );
		}
		// HomePageUrl= : paint the footer as a link, with a hover shade
		if( SfxLinkIsAttached( (HWND)lParam ) != FALSE )
		{
			::SetTextColor( (HDC)wParam, SfxLinkColor( (HWND)lParam ) );
			::SetBkColor( (HDC)wParam, ::GetSysColor( COLOR_3DFACE ) );
			return (INT_PTR)::GetSysColorBrush( COLOR_3DFACE );
		}
		// classic license text: a read-only edit keeps the standard white field colours
		if( m_uDlgResourceId == IDD_LICENSE && lParam != NULL )
		{
			WCHAR szClass[16];
			szClass[0] = L'\0';
			::GetClassNameW( (HWND)lParam, szClass, 16 );
			if( lstrcmpiW( szClass, L"Edit" ) == 0 )
			{
				::SetTextColor( (HDC)wParam, ::GetSysColor( COLOR_WINDOWTEXT ) );
				::SetBkColor( (HDC)wParam, ::GetSysColor( COLOR_WINDOW ) );
				return (INT_PTR)::GetSysColorBrush( COLOR_WINDOW );
			}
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
	case WM_CLOSE:
		if( m_fWizardPersistentPage != FALSE )
		{
			OnCancel();
			return TRUE;
		}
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
#ifdef _SFX_USE_TEST
		if( wParam == 2 )
		{
			::KillTimer( GetHwnd(), 2 );
			EndDialog( TRUE );
			break;
		}
#endif // _SFX_USE_TEST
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
	if( m_hWizardTitleFont != NULL && m_fWizardPersistentPage == FALSE )
	{
		::DeleteObject( m_hWizardTitleFont );
		m_hWizardTitleFont = NULL;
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
				// HomePageUrl= : the target lives in the config, not in the label.
				// Text without a URL is a plain inactive label, clicks do nothing.
				LPCWSTR lpwszUrl = GetTextConfigValue( CFG_HOMEPAGEURL );
				if( lpwszUrl != NULL && lpwszUrl[0] != L'\0' )
					SfxOpenUrl( lpwszUrl );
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
	BOOL fOwnerDraw = ( m_uDlgResourceId == 0 && ( m_fWizardUi != FALSE || SfxThemeIsDark() != FALSE ) ) ? TRUE : FALSE;
	if( fOwnerDraw == FALSE )
	{
		SendDlgItemMessage( SDC_BUTTON1, BM_SETSTYLE, BS_PUSHBUTTON, TRUE );
		SendDlgItemMessage( SDC_BUTTON2, BM_SETSTYLE, BS_PUSHBUTTON, TRUE );
	}
	SendMessage( DM_SETDEFID, nButtonID, 0 );
	// owner-drawn buttons must keep BS_OWNERDRAW: the default one is marked
	// by an accent border in SfxDrawButton (via DM_GETDEFID)
	if( fOwnerDraw == FALSE )
		SendDlgItemMessage( nButtonID, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE );
	SetFocus( GetDlgItem(nButtonID) );
	if( fOwnerDraw != FALSE )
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
	if( m_fWizardUi != FALSE )
	{
		int nBodyW = WizardMinWidth() - 2 * WizardPadX();
		if( m_fUseIcon != FALSE )
		{
			int nIconW = ::GetSystemMetrics( SM_CXICON );
			if( nIconW < 16 ) nIconW = 32;
			nBodyW -= nIconW + WizardScale( 12 );
		}
		if( nBodyW < WizardScale( 120 ) )
			nBodyW = WizardScale( 120 );
		RECT rcText;
		::ZeroMemory( &rcText, sizeof( rcText ) );
		WizardMeasureText( m_lpwszText, &rcText, m_hFont, nBodyW );
		m_rcText = rcText;
		int nTextH = m_rcText.bottom;
		int nExtra = 0;
		HWND hwndRun = GetDlgItem( SDC_RUNONFINISH );
		if( hwndRun != NULL && ( ::GetWindowLongPtrW( hwndRun, GWL_STYLE ) & WS_VISIBLE ) != 0 )
			nExtra = WizardScale( 8 ) + WizardScale( 22 );
		int nBodyH = WizardPadTop() + nTextH + nExtra + WizardPadBottom();
		if( nBodyH < WizardMinBodyH() )
			nBodyH = WizardMinBodyH();
		WizardFinishSize( nBodyH );
		return;
	}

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
	// single wizard host: its position is set once, pages only repaint inside
	if( m_fWizardPersistentPage != FALSE && s_fWizardHostReused != FALSE )
		return;
	// Wizard dialogs without the host (error, cancel prompt) open centered
	if( m_fWizardUi != FALSE )
	{
		HWND hWnd = GetHwnd();
		if( hWnd == NULL || ::IsWindow( hWnd ) == FALSE )
			return;
		RECT rc;
		::GetWindowRect( hWnd, &rc );
		RECT rcWork;
		::SystemParametersInfo( SPI_GETWORKAREA, 0, &rcWork, 0 );
		int nW = rc.right - rc.left;
		int nH = rc.bottom - rc.top;
		int x = rcWork.left + ((rcWork.right - rcWork.left) - nW) / 2;
		int y = rcWork.top + ((rcWork.bottom - rcWork.top) - nH) / 2;
		if( x < rcWork.left ) x = rcWork.left;
		if( y < rcWork.top ) y = rcWork.top;
		::SetWindowPos( hWnd, NULL, x, y, 0, 0, SWP_NOZORDER | SWP_NOSIZE );
		return;
	}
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
	HFONT hFont = NULL;
	if( m_fWizardPersistentPage != FALSE )
	{
		m_hOwnFont = NULL;
		hFont = SfxWizardHostBodyFont();
	}
	else
	{
		NONCLIENTMETRICS ncm;
		ncm.cbSize = sizeof( ncm );
		if( ::SystemParametersInfo( SPI_GETNONCLIENTMETRICS, sizeof( ncm ), &ncm, 0 ) == FALSE )
			return;
		hFont = ::CreateFontIndirect( &ncm.lfMessageFont );
		if( hFont == NULL )
			return;
		m_hOwnFont = hFont;
	}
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
#ifdef _SFX_CLASSIC
	// No DWM corner / dark-title-bar attributes in the classic dialog build
	return;
#endif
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

int CSfxDialog::WizardMeasureText( LPCWSTR lpwszText, LPRECT lpRect, HFONT hFont, int nWidth )
{
	if( lpRect != NULL )
	{
		lpRect->left = 0;
		lpRect->top = 0;
		lpRect->right = nWidth;
		lpRect->bottom = 0;
	}
	if( lpwszText == NULL || lpwszText[0] == L'\0' || nWidth <= 0 )
		return 0;
	HDC hdc = ::GetDC( GetHwnd() );
	if( hdc == NULL )
		return 0;
	HGDIOBJ hOldFont = ::SelectObject( hdc, hFont != NULL ? hFont : m_hFont );
	RECT rc = { 0, 0, nWidth, 0 };
	::DrawTextW( hdc, lpwszText, -1, &rc, DT_LEFT | DT_NOPREFIX | DT_WORDBREAK | DT_EXPANDTABS | DT_CALCRECT );
	::SelectObject( hdc, hOldFont );
	::ReleaseDC( GetHwnd(), hdc );
	if( rc.right < 0 ) rc.right = 0;
	if( rc.bottom < 0 ) rc.bottom = 0;
	if( lpRect != NULL )
		lpRect->bottom = rc.bottom;
	return rc.bottom;
}

HWND CSfxDialog::WizardEnsureControl( int nID, LPCWSTR lpszClass, DWORD dwStyle, DWORD dwExStyle )
{
	HWND hCtrl = GetDlgItem( nID );
	if( hCtrl != NULL )
		return hCtrl;
	hCtrl = ::CreateWindowExW( dwExStyle, lpszClass, L"", WS_CHILD | WS_VISIBLE | dwStyle,
			0, 0, 10, 10, GetHwnd(), (HMENU)(INT_PTR)nID, ::GetModuleHandleW( NULL ), NULL );
	if( hCtrl != NULL )
	{
		HFONT hFont = m_hFont != NULL ? m_hFont : (HFONT)SendMessage( WM_GETFONT, 0, 0 );
		if( hFont != NULL )
			::SendMessageW( hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE );
		SfxThemeApplyToWindow( hCtrl );
	}
	return hCtrl;
}

// Wizard pages use the dynamic template (no dialog resources), so the classic
// RTF-to-RichEdit pass in OnInitDialog never sees them. These helpers do the
// same job for a single control: an RTF text (prefix "{\rtf") turns the static
// or edit into a read-only RichEdit that keeps the control id, position and
// styles; an existing RichEdit gets the new RTF through EM_STREAMIN (SF_RTF).
static BOOL SfxWizardTextIsRtf( LPCWSTR lpwszText )
{
	return ( lpwszText != NULL && MyStrincmp( lpwszText, L"{\\rtf", 5 ) == 0 ) ? TRUE : FALSE;
}

// Largest RTF font size (\fsN is in half-points) so a password prompt rendered
// with richer formatting is measured at the same font size. Measuring RTF
// source with DrawText or measuring its plain text in the dialog font clips
// the second line when the RTF uses a noticeably larger font.
static int SfxWizardRtfMaxFontHalfPoints( LPCWSTR lpwszText )
{
	if( lpwszText == NULL )
		return 0;
	int nMax = 0;
	for( LPCWSTR p = lpwszText; *p != L'\0'; ++p )
	{
		if( p[0] == L'\\' && p[1] == L'f' && p[2] == L's' )
		{
			p += 3;
			int nSign = 1;
			if( *p == L'-' ) { nSign = -1; ++p; }
			int nVal = 0;
			while( *p >= L'0' && *p <= L'9' ) { nVal = nVal * 10 + ( *p - L'0' ); ++p; }
			if( nVal > 0 )
			{
				nVal *= nSign;
				if( nVal > nMax ) nMax = nVal;
			}
			if( *p == L'\0' ) break;
			--p;
		}
	}
	return nMax;
}

static void SfxWizardSetRichText( HWND hRich, LPCWSTR lpwszText, HFONT hFont )
{
	::SendMessageW( hRich, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTICODEPAGE, 0 );
	::SendMessageW( hRich, EM_SETBKGNDCOLOR, 0, SfxThemeBg() );
	if( hFont != NULL )
		::SendMessageW( hRich, WM_SETFONT, (WPARAM)hFont, TRUE );
	SfxWizardLoadRtf( hRich, lpwszText );
	if( SfxThemeIsDark() != FALSE )
	{
		CHARFORMAT2W cf;
		::ZeroMemory( &cf, sizeof( cf ) );
		cf.cbSize = sizeof( cf );
		cf.dwMask = CFM_COLOR;
		cf.crTextColor = SfxThemeText();
		::SendMessageW( hRich, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf );
	}
}

static HWND SfxWizardApplyRichText( HWND hCtrl, LPCWSTR lpwszText, HFONT hFont )
{
	if( hCtrl == NULL || SfxWizardTextIsRtf( lpwszText ) == FALSE )
		return NULL;
	WCHAR szClass[64];
	szClass[0] = L'\0';
	::GetClassNameW( hCtrl, szClass, 64 );
	BOOL fAlreadyRich = ( lstrcmpiW( szClass, RICHEDIT_CLASSW ) == 0 ||
			lstrcmpiW( szClass, L"RichEdit20W" ) == 0 ||
			lstrcmpiW( szClass, L"RICHEDIT50W" ) == 0 ) ? TRUE : FALSE;
	if( fAlreadyRich != FALSE )
	{
		SfxWizardSetRichText( hCtrl, lpwszText, hFont );
		return hCtrl;
	}
	BOOL fStatic = ( lstrcmpiW( szClass, L"STATIC" ) == 0 ) ? TRUE : FALSE;
	BOOL fEdit = ( lstrcmpiW( szClass, L"EDIT" ) == 0 ) ? TRUE : FALSE;
	if( fStatic == FALSE && fEdit == FALSE )
		return NULL;
	LONG_PTR lStyle = ::GetWindowLongPtrW( hCtrl, GWL_STYLE );
	if( fStatic != FALSE && ( lStyle & SS_BITMAP ) != 0 )
		return NULL;
	LONG_PTR lExStyle = ::GetWindowLongPtrW( hCtrl, GWL_EXSTYLE );
	int nID = ::GetDlgCtrlID( hCtrl );
	HWND hParent = ::GetParent( hCtrl );
	if( hParent == NULL )
		return NULL;
	RECT rc;
	if( GetChildRect( hCtrl, &rc ) == FALSE )
		return NULL;
	DWORD dwStyle = WS_CHILD | WS_VISIBLE | ES_READONLY | ES_MULTILINE;
	if( ( lStyle & WS_VSCROLL ) != 0 ) dwStyle |= WS_VSCROLL;
	if( ( lStyle & WS_TABSTOP ) != 0 ) dwStyle |= WS_TABSTOP;
	if( ( lStyle & ES_AUTOVSCROLL ) != 0 ) dwStyle |= ES_AUTOVSCROLL;
	::LoadLibraryA( "riched20" );
	HWND hRich = ::CreateWindowExW( (DWORD)lExStyle, RICHEDIT_CLASSW, L"",
			dwStyle, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
			hParent, (HMENU)(INT_PTR)nID, ::GetModuleHandleW( NULL ), NULL );
	if( hRich == NULL )
		return NULL;
	SfxThemeApplyToWindow( hRich );
	::DestroyWindow( hCtrl );
	SfxWizardSetRichText( hRich, lpwszText, hFont );
	return hRich;
}

void CSfxDialog::WizardApplyButtonStyles()
{
	SfxApplyWizardButtons( GetHwnd() );
}

void CSfxDialog::WizardSetNextButtonText()
{
	CSfxStringU strNext = GetLanguageString( STR_BUTTON_NEXT );
	strNext += L" >";
	SetDlgItemText( SDC_BUTTON1, (LPCWSTR)strNext );
}

void CSfxDialog::WizardFinishSize( int nBodyH )
{
	if( m_fWizardFixedPage != FALSE )
	{
		m_dlgSize.cx = WizardScale( 487 );
		m_dlgSize.cy = WizardPageHeight();
		return;
	}
	m_dlgSize.cx = WizardMinWidth();
	m_dlgSize.cy = WizardHeaderH() + nBodyH + WizardFooterH();
	RECT rcWork;
	if( ::SystemParametersInfo( SPI_GETWORKAREA, 0, &rcWork, 0 ) != FALSE )
	{
		int nMaxH = ( rcWork.bottom - rcWork.top ) - WizardScale( 60 );
		if( nMaxH > WizardHeaderH() + WizardFooterH() + WizardScale( 60 ) && m_dlgSize.cy > nMaxH )
			m_dlgSize.cy = nMaxH;
	}
}

void CSfxDialog::WizardPaint( HDC hdc )
{
	if( hdc == NULL )
		return;
	RECT rc;
	::GetClientRect( GetHwnd(), &rc );
	int nWidth = rc.right - rc.left;
	int nHeight = rc.bottom - rc.top;
	if( nWidth <= 0 || nHeight <= 0 )
		return;
	int nHeaderH = WizardHeaderH();
	int nFooterH = WizardFooterH();
	if( nHeaderH > nHeight ) nHeaderH = nHeight;
	int nFooterTop = nHeight - nFooterH;
	if( nFooterTop < nHeaderH ) nFooterTop = nHeaderH;

	::FillRect( hdc, &rc, SfxThemeBgBrush() );
	RECT rh = { 0, 0, nWidth, nHeaderH };
	::FillRect( hdc, &rh, SfxWizardHeaderBrush() );
	RECT rf = { 0, nFooterTop, nWidth, nHeight };
	::FillRect( hdc, &rf, SfxWizardFooterBrush() );

	HBRUSH hbrSep = ::CreateSolidBrush( SfxWizardSeparator() );
	if( hbrSep != NULL )
	{
		RECT rs = { 0, nHeaderH - 1, nWidth, nHeaderH };
		::FillRect( hdc, &rs, hbrSep );
		rs.top = nFooterTop;
		rs.bottom = nFooterTop + 1;
		::FillRect( hdc, &rs, hbrSep );
		::DeleteObject( hbrSep );
	}

	WCHAR szTitle[512];
	szTitle[0] = L'\0';
	::GetWindowTextW( GetHwnd(), szTitle, 512 );
	if( szTitle[0] != L'\0' )
	{
		HFONT hFont = m_hWizardTitleFont != NULL ? m_hWizardTitleFont : m_hFont;
		HGDIOBJ hOldFont = ::SelectObject( hdc, hFont );
		::SetBkMode( hdc, TRANSPARENT );
		::SetTextColor( hdc, SfxWizardHeaderText() );
		RECT rt = { WizardPadX(), 0, nWidth - WizardPadX(), nHeaderH };
		::DrawTextW( hdc, szTitle, -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE |
				DT_NOPREFIX | DT_END_ELLIPSIS );
		::SelectObject( hdc, hOldFont );
	}
}

void CSfxDialog::WizardPositionControls( int nButton1width, int nButton2width, int nButtonsWidth, int nButtonsHeight )
{
	RECT rc;
	::GetClientRect( GetHwnd(), &rc );
	int nPadX = WizardPadX();
	int nBodyY = WizardHeaderH() + WizardPadTop();
	int nFooterH = WizardFooterH();
	int nFooterTop = rc.bottom - nFooterH;
	if( nFooterTop < WizardHeaderH() ) nFooterTop = WizardHeaderH();
	int nBodyW = rc.right - 2 * nPadX;
	int nTextX = nPadX;
	int nTextW = nBodyW;

	if( m_fUseIcon != FALSE )
	{
		SetDlgItemPos( SDC_ICON, nPadX, nBodyY, 0, 0, SWP_NOSIZE );
		RECT rcIcon;
		GetDlgItemRect( SDC_ICON, &rcIcon );
		int nIconW = rcIcon.right - rcIcon.left;
		if( nIconW > 0 )
		{
			int nGap = WizardScale( 12 );
			nTextX += nIconW + nGap;
			nTextW -= nIconW + nGap;
			if( nTextW < WizardScale( 80 ) )
			{
				nTextX = nPadX;
				nTextW = nBodyW;
				SetDlgItemPos( SDC_ICON, nPadX, nBodyY, 0, 0, SWP_NOSIZE | SWP_HIDEWINDOW );
			}
		}
	}
	if( nTextW < 0 ) nTextW = 0;
	SetDlgItemPos( SDC_TEXT, nTextX, nBodyY, nTextW, m_rcText.bottom + 1, 0 );

	int nPadR = WizardScale( 16 );
	int nGap = WizardScale( 8 );
	int nBtnY = nFooterTop + ( nFooterH - nButtonsHeight ) / 2;
	int nRight = rc.right - nPadR;
	int nLeftLimit = nRight;

	HWND hwndBack = GetDlgItem( SDC_BACK );
	BOOL fShowBack = ( hwndBack != NULL &&
			( ::GetWindowLongPtrW( hwndBack, GWL_STYLE ) & WS_VISIBLE ) != 0 ) ? TRUE : FALSE;
	int nBackW = 0;
	if( fShowBack != FALSE )
	{
		WCHAR szBackText[128];
		szBackText[0] = L'\0';
		::GetWindowTextW( hwndBack, szBackText, 128 );
		SIZE szBack = { 0, 0 };
		HDC hdcBack = ::GetDC( GetHwnd() );
		if( hdcBack != NULL )
		{
			HGDIOBJ hOldBackFont = ::SelectObject( hdcBack, m_hFont );
			::GetTextExtentPoint32W( hdcBack, szBackText, lstrlenW( szBackText ), &szBack );
			::SelectObject( hdcBack, hOldBackFont );
			::ReleaseDC( GetHwnd(), hdcBack );
		}
		nBackW = szBack.cx + WizardScale( 28 );
		if( nBackW < WizardScale( 84 ) ) nBackW = WizardScale( 84 );
	}

	if( nButton1width > 0 && nButton2width > 0 )
	{
		int nX2 = nRight - nButton2width;
		int nX1 = nX2 - nGap - nButton1width;
		if( nX1 < nPadX ) nX1 = nPadX;
		SetDlgItemPos( SDC_BUTTON1, nX1, nBtnY, nButton1width, nButtonsHeight, 0 );
		SetDlgItemPos( SDC_BUTTON2, nX1 + nButton1width + nGap, nBtnY, nButton2width, nButtonsHeight, 0 );
		nLeftLimit = nX1;
		if( fShowBack != FALSE )
		{
			int nBackX = nX1 - nGap - nBackW;
			if( nBackX < nPadX ) nBackX = nPadX;
			SetDlgItemPos( SDC_BACK, nBackX, nBtnY, nBackW, nButtonsHeight, 0 );
			nLeftLimit = nBackX;
		}
	}
	else if( nButton1width > 0 || nButton2width > 0 )
	{
		int nW = nButton1width > 0 ? nButton1width : nButton2width;
		int nID = nButton1width > 0 ? SDC_BUTTON1 : SDC_BUTTON2;
		int nX = nRight - nW;
		if( nX < nPadX ) nX = nPadX;
		SetDlgItemPos( nID, nX, nBtnY, nW, nButtonsHeight, 0 );
		nLeftLimit = nX;
		if( fShowBack != FALSE )
		{
			int nBackX = nX - nGap - nBackW;
			if( nBackX < nPadX ) nBackX = nPadX;
			SetDlgItemPos( SDC_BACK, nBackX, nBtnY, nBackW, nButtonsHeight, 0 );
			nLeftLimit = nBackX;
		}
	}

	int nChkIds[4] = { SDC_RUNONFINISH, SDC_README, SDC_VISITSITE, SDC_REBOOT };
	int nVisibleChecks = 0;
	for( int i = 0; i < 4; i++ )
	{
		HWND hChk = GetDlgItem( nChkIds[i] );
		if( hChk != NULL && ( ::GetWindowLongPtrW( hChk, GWL_STYLE ) & WS_VISIBLE ) != 0 )
			nVisibleChecks++;
	}
	if( nVisibleChecks > 0 )
	{
		int nChkH = WizardScale( 22 );
		int nChkGap = WizardScale( 2 );
		int nTotalH = nVisibleChecks * nChkH + ( nVisibleChecks - 1 ) * nChkGap;
		int nChkY = nFooterTop - WizardPadBottom() - nTotalH;
		if( nChkY < nBodyY ) nChkY = nBodyY;
		for( int i = 0; i < 4; i++ )
		{
			HWND hChk = GetDlgItem( nChkIds[i] );
			if( hChk != NULL && ( ::GetWindowLongPtrW( hChk, GWL_STYLE ) & WS_VISIBLE ) != 0 )
			{
				SetDlgItemPos( nChkIds[i], nPadX, nChkY, nBodyW, nChkH, 0 );
				nChkY += nChkH + nChkGap;
			}
		}
	}

	HWND hwndHome = GetDlgItem( SDC_HOMEPAGE );
	if( hwndHome != NULL && ( ::GetWindowLongPtrW( hwndHome, GWL_STYLE ) & WS_VISIBLE ) != 0 )
	{
		int nMaxW = nLeftLimit - nPadX - nGap;
		if( nMaxW < WizardScale( 24 ) )
			::ShowWindow( hwndHome, SW_HIDE );
		else
		{
			WCHAR szHome[512];
			szHome[0] = L'\0';
			::GetWindowTextW( hwndHome, szHome, 512 );
			SIZE szText = { 0, 0 };
			HDC hdc = ::GetDC( GetHwnd() );
			if( hdc != NULL )
			{
				HGDIOBJ hOldFont = ::SelectObject( hdc, m_hFont );
				::GetTextExtentPoint32W( hdc, szHome, lstrlenW( szHome ), &szText );
				::SelectObject( hdc, hOldFont );
				::ReleaseDC( GetHwnd(), hdc );
			}
			int nW = szText.cx + WizardScale( 8 );
			if( nW > nMaxW ) nW = nMaxW;
			if( nW < WizardScale( 16 ) ) nW = nMaxW;
			SetDlgItemPos( SDC_HOMEPAGE, nPadX, nFooterTop, nW, nFooterH, 0 );
		}
	}
}

BOOL CSfxDialog::OnInitDialog()
{
	fUseBackward = false;
	m_nDpi = 96;
	HDC hdcDpi = ::GetDC( GetHwnd() );
	if( hdcDpi != NULL )
	{
		int nDpi = ::GetDeviceCaps( hdcDpi, LOGPIXELSX );
		if( nDpi > 0 ) m_nDpi = nDpi;
		::ReleaseDC( GetHwnd(), hdcDpi );
	}
	m_fWizardUi = ( m_fWizardPersistentPage != FALSE ||
			( m_fAllowWizardUi != FALSE && UIStyle == UISTYLE_WIZARD && m_uDlgResourceId == 0 ) ) ? TRUE : FALSE;
	if( m_uDlgResourceId == 0 )
	{
		ApplyModernFont();
		SfxThemeApplyToWindow( GetHwnd() );
	}
	if( m_fWizardUi != FALSE )
	{
		if( m_fWizardPersistentPage != FALSE )
		{
			m_hWizardTitleFont = SfxWizardHostTitleFont();
		}
		else if( m_hOwnFont != NULL )
		{
			LOGFONT lf;
			if( ::GetObjectW( m_hOwnFont, sizeof( lf ), &lf ) != 0 )
			{
				lf.lfHeight = -::MulDiv( 15, m_nDpi, 96 );
				lf.lfWeight = FW_SEMIBOLD;
				m_hWizardTitleFont = ::CreateFontIndirectW( &lf );
			}
		}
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
	if( m_fWizardUi != FALSE && m_uDlgResourceId == 0 )
		SfxWizardApplyRichText( GetDlgItem( SDC_TEXT ), m_lpwszText, m_hFont );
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
	if( m_fWizardUi != FALSE && m_fWizardNextButton != FALSE )
	{
		WizardSetNextButtonText();
		HWND hButton2 = GetDlgItem( SDC_BUTTON2 );
		if( hButton2 != NULL && ( ::GetWindowLongPtrW( hButton2, GWL_STYLE ) & WS_VISIBLE ) != 0 )
			SetDlgItemText( SDC_BUTTON2, GetLanguageString( STR_BUTTON_CANCEL ) );
	}
	if( m_fWizardUi != FALSE )
	{
		HWND hBack = WizardEnsureControl( SDC_BACK, L"BUTTON", WS_TABSTOP | BS_PUSHBUTTON );
		if( hBack != NULL )
		{
			CSfxStringU strBack = L"< ";
			strBack += GetLanguageString( STR_BUTTON_BACK );
			::SetWindowTextW( hBack, (LPCWSTR)strBack );
			::ShowWindow( hBack, g_fSfxWizardPageBack != FALSE ? SW_SHOW : SW_HIDE );
			::EnableWindow( hBack, g_fSfxWizardPageBack != FALSE ? TRUE : FALSE );
		}
	}

	// HomePageUrl=/HomePageText= : the footer shows a label. Only a non-empty URL
	// makes it an active link; text without a URL stays a plain grey label.
	// It must be done before the RTF conversion below, so the footer stays a static
	// (a rich edit would allow selecting the text)
	LPCWSTR lpwszHomeUrl = GetTextConfigValue( CFG_HOMEPAGEURL );
	if( lpwszHomeUrl == NULL || lpwszHomeUrl[0] == L'\0' )
		lpwszHomeUrl = NULL;
	LPCWSTR lpwszHomeText = GetTextConfigValue( CFG_HOMEPAGETEXT );
	if( lpwszHomeText != NULL && lpwszHomeText[0] == L'\0' )
		lpwszHomeText = NULL;
	if( lpwszHomeUrl != NULL || lpwszHomeText != NULL )
	{
		LPCWSTR lpwszHomeLabel = ( lpwszHomeText != NULL ) ? lpwszHomeText : lpwszHomeUrl;
		if( m_fWizardUi != FALSE && GetDlgItem( SDC_HOMEPAGE ) == NULL )
			WizardEnsureControl( SDC_HOMEPAGE, L"STATIC",
					SS_LEFT | SS_NOTIFY | SS_CENTERIMAGE | SS_ENDELLIPSIS );
		SetDlgItemText( SDC_HOMEPAGE, lpwszHomeLabel );
		if( m_fWizardUi != FALSE && lpwszHomeUrl != NULL )
			SfxLinkAttach( GetDlgItem( SDC_HOMEPAGE ) );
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
		HWND hwndBack = GetDlgItem( SDC_BACK );
		if( hwndBack != NULL )
		{
			BOOL fShowBack = ( g_fSfxWizardPageBack != FALSE ) ? TRUE : FALSE;
			::ShowWindow( hwndBack, fShowBack != FALSE ? SW_SHOW : SW_HIDE );
			::EnableWindow( hwndBack, fShowBack );
		}
		SetDialogPos();
#ifdef _SFX_USE_TEST
		if( TSD_AutoClose != FALSE && TSD_Flags.IsEmpty() == false )
			::SetTimer( GetHwnd(), 2, 700, NULL );
#endif // _SFX_USE_TEST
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

	if( m_fWizardUi != FALSE )
	{
		WizardApplyButtonStyles();
		if( SfxThemeIsDark() != FALSE )
			SfxApplyDarkControls( GetHwnd() );
	}
	else
	{
		if( (GUIFlags&GUIFLAGS_XPSTYLE) == 0 )
			DisableXPStyles();
		if( SfxThemeIsDark() != FALSE )
			SfxApplyDarkControls( GetHwnd() );
	}

	CalculateDialogSize();
	ResizeAndPosition();
	SetDialogPos();
	::InvalidateRect( GetHwnd(), NULL, FALSE );
#ifdef _SFX_USE_TEST
	if( TSD_AutoClose != FALSE && TSD_Flags.IsEmpty() == false )
		::SetTimer( GetHwnd(), 2, 700, NULL );
#endif // _SFX_USE_TEST
	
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
	HWND hwndContfol = GetDlgItem( nControlID );
	if( hwndContfol == NULL )
		return FALSE;
	return ::ShowWindow( hwndContfol, (fShow == FALSE) ? SW_HIDE: SW_SHOW );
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
	int nMinBtnW = m_fWizardUi != FALSE ? WizardScale( 84 ) : 84;
	int nMinBtnH = m_fWizardUi != FALSE ? WizardScale( 26 ) : 28;
	if( nButton1width != 0 && nButton1width < nMinBtnW )
		nButton1width = nMinBtnW;
	if( nButton2width != 0 && nButton2width < nMinBtnW )
		nButton2width = nMinBtnW;
	if( nButtonsHeight < nMinBtnH )
		nButtonsHeight = nMinBtnH;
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
	// the wizard host keeps its size and position across pages
	if( !( m_fWizardPersistentPage != FALSE && s_fWizardHostReused != FALSE ) )
		::SetWindowPos( GetHwnd(), NULL, x, y, nWinWidth, nWinHeight, SWP_NOZORDER );

	if( m_fWizardUi != FALSE )
	{
		WizardPositionControls( nButton1width, nButton2width, nButtonsWidth, nButtonsHeight );
		SfxWizardSyncScrollBars( GetHwnd() );
		return;
	}
	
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
	SfxWizardSyncScrollBars( GetHwnd() );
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
	if( hThemeDll != NULL )
		::FreeLibrary( hThemeDll );
}

void CSfxDialog::WizardPreparePageReuse()
{
	HWND hHost = GetHwnd();
	if( hHost == NULL )
		return;
	HWND h;
	if( ( h = GetDlgItem( SDC_ICON ) ) != NULL )
		::ShowWindow( h, SW_SHOW );
	if( ( h = GetDlgItem( SDC_TEXT ) ) != NULL )
	{
		::ShowWindow( h, SW_SHOW );
		::SetWindowTextW( h, L"" );
	}
	if( ( h = GetDlgItem( SDC_TEXT2 ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SetWindowTextW( h, L"" );
	}
	if( ( h = GetDlgItem( SDC_BUTTON1 ) ) != NULL )
	{
		::ShowWindow( h, SW_SHOW );
		::SetWindowTextW( h, L"" );
		::EnableWindow( h, TRUE );
		if( ::GetPropW( h, L"SfxUacShield" ) != NULL )
			::RemovePropW( h, L"SfxUacShield" );
	}
	if( ( h = GetDlgItem( SDC_BUTTON2 ) ) != NULL )
	{
		::ShowWindow( h, SW_SHOW );
		::SetWindowTextW( h, L"" );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_EXTRACTPATHEDIT ) ) != NULL )
		::ShowWindow( h, SW_HIDE );
	if( ( h = GetDlgItem( SDC_EXTRACTPATHBROWSE ) ) != NULL )
		::ShowWindow( h, SW_HIDE );
	if( ( h = GetDlgItem( SDC_PASSWORDREVEAL ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::RemovePropW( h, L"SfxPasswordShown" );
		::RemovePropW( h, L"SfxRevealHot" );
	}
	if( ( h = GetDlgItem( SDC_DISKREQUIRED ) ) != NULL )
		::ShowWindow( h, SW_HIDE );
	if( ( h = GetDlgItem( SDC_DISKFREE ) ) != NULL )
		::ShowWindow( h, SW_HIDE );
	if( ( h = GetDlgItem( SDC_PROGRESS ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, PBM_SETPOS, 0, 0 );
	}
	if( ( h = GetDlgItem( SDC_LICENSEACCEPT ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_LICENSEEDIT ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SetWindowTextW( h, L"" );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_CONTENTSLIST ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, LB_RESETCONTENT, 0, 0 );
	}
	if( ( h = GetDlgItem( SDC_RUNONFINISH ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_README ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_REBOOT ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_VISITSITE ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_STARTMENUEDIT ) ) != NULL )
		::ShowWindow( h, SW_HIDE );
	if( ( h = GetDlgItem( SDC_STARTMENUFOLDERCHECK ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_DESKTOPSHORTCUT ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_INSTALLSCOPE_USER ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		::EnableWindow( h, TRUE );
	}
	if( ( h = GetDlgItem( SDC_INSTALLSCOPE_ALL ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		::EnableWindow( h, TRUE );
	}
	for( int nComp = 0; nComp < SDC_COMPONENT_MAX; nComp++ )
	{
		if( ( h = GetDlgItem( SDC_COMPONENT_BASE + nComp ) ) != NULL )
		{
			::ShowWindow( h, SW_HIDE );
			::SendMessageW( h, BM_SETCHECK, BST_UNCHECKED, 0 );
		}
	}
	if( ( h = GetDlgItem( SDC_HOMEPAGE ) ) != NULL )
		::ShowWindow( h, SW_SHOW );
	if( ( h = GetDlgItem( SDC_BACK ) ) != NULL )
	{
		::ShowWindow( h, SW_HIDE );
		::EnableWindow( h, FALSE );
	}
	::SendMessageW( hHost, DM_SETDEFID, SDC_BUTTON1, 0 );
}

void CSfxDialog::WizardCleanupPage()
{
	HWND hHost = GetHwnd();
	if( hHost == NULL )
		return;
	::KillTimer( hHost, 1 );
	m_nTimer = 0;
	if( m_pActiveDialog == this )
		m_pActiveDialog = NULL;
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
	::SetWindowLongPtrW( hHost, GWLP_USERDATA, 0 );
	m_hWnd = NULL;
	if( m_fWizardDestroyOnEnd != FALSE )
	{
		s_hwndWizardHost = NULL;
		s_pfnWizardBrowseOldProc = NULL;
		::DestroyWindow( hHost );
	}
}

INT_PTR CSfxDialog::ShowWizardPersistent( HWND hwndParent )
{
	m_fWizardPersistentPage = TRUE;
	m_nWizardPageResult = 0;
	if( s_hwndWizardHost != NULL && ::IsWindow( s_hwndWizardHost ) == FALSE )
		s_hwndWizardHost = NULL;

	if( s_hwndWizardHost == NULL )
	{
		s_fWizardHostReused = FALSE;
		BYTE LocalDlgTemplate[sizeof(m_DialogsTemplate)];
		memcpy( LocalDlgTemplate, m_DialogsTemplate, sizeof(m_DialogsTemplate) );
		NONCLIENTMETRICS ncm;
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
		HDC hdcDpi = ::GetDC( NULL );
		if( hdcDpi != NULL )
		{
			int nDpi = ::GetDeviceCaps( hdcDpi, LOGPIXELSX );
			if( nDpi > 0 ) s_nWizardHostDpi = nDpi;
			::ReleaseDC( NULL, hdcDpi );
		}
		SfxThemeInit();
		HMODULE hRsrcModule = ::GetModuleHandleW( NULL );
		HWND hHost = ::CreateDialogIndirectParam( hRsrcModule, (LPCDLGTEMPLATE)LocalDlgTemplate,
				hwndParent, SfxDialogProc, (LPARAM)this );
		if( hHost == NULL )
		{
			m_fWizardPersistentPage = FALSE;
			return 0;
		}
		s_hwndWizardHost = hHost;
		::ShowWindow( hHost, SW_SHOW );
		::UpdateWindow( hHost );
	}
	else
	{
		s_fWizardHostReused = TRUE;
		HWND hHost = s_hwndWizardHost;
		m_hWnd = hHost;
		::SetWindowLongPtrW( hHost, GWLP_USERDATA, (LONG_PTR)this );
		::SendMessageW( hHost, WM_SETREDRAW, FALSE, 0 );
		WizardPreparePageReuse();
		m_hFont = (HFONT)::SendMessageW( hHost, WM_GETFONT, 0, 0 );
		OnInitDialog();
	}

	HWND hHost = s_hwndWizardHost;
	if( hHost == NULL )
		return m_nWizardPageResult;
	if( hwndParent != NULL )
		::EnableWindow( hwndParent, FALSE );
	HWND hCurFocus = ::GetFocus();
	BOOL fHaveChildFocus = ( hCurFocus != NULL && ::IsChild( hHost, hCurFocus ) != FALSE &&
			::IsWindowVisible( hCurFocus ) != FALSE && ::IsWindowEnabled( hCurFocus ) != FALSE ) ? TRUE : FALSE;
	if( fHaveChildFocus == FALSE )
	{
		HWND hFocus = GetDlgItem( SDC_BUTTON1 );
		if( hFocus == NULL || ( ::GetWindowLongPtrW( hFocus, GWL_STYLE ) & WS_VISIBLE ) == 0 ||
				::IsWindowEnabled( hFocus ) == FALSE )
			hFocus = GetDlgItem( SDC_BUTTON2 );
		if( hFocus != NULL )
			::SetFocus( hFocus );
	}
	if( s_fWizardHostReused != FALSE )
	{
		::SendMessageW( hHost, WM_SETREDRAW, TRUE, 0 );
		::InvalidateRect( hHost, NULL, TRUE );
		::RedrawWindow( hHost, NULL, NULL,
				RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW );
	}

	MSG msg;
	for( ;; )
	{
		BOOL bRet = ::GetMessageW( &msg, NULL, 0, 0 );
		if( bRet <= 0 )
		{
			m_nWizardPageResult = 0;
			break;
		}
		if( msg.message == SFX_WIZARD_PAGE_END_MSG && msg.hwnd == s_hwndWizardHost )
		{
			m_nWizardPageResult = (INT_PTR)msg.wParam;
			break;
		}
		if( !::IsDialogMessageW( s_hwndWizardHost, &msg ) )
		{
			::TranslateMessage( &msg );
			::DispatchMessageW( &msg );
		}
	}
	HWND hHostBeforeCleanup = s_hwndWizardHost;
	if( hHostBeforeCleanup != NULL )
		WizardCleanupPage();
	if( hwndParent != NULL && ::IsWindow( hwndParent ) != FALSE )
		::EnableWindow( hwndParent, TRUE );
	return m_nWizardPageResult;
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
	// Wizard wizard: one window stays open for the whole wizard, pages are
	// repainted inside it (the host is created once and reused).
	if( m_uDlgResourceId == 0 && m_fWizardWizardPage != FALSE && m_fAllowWizardUi != FALSE &&
			UIStyle == UISTYLE_WIZARD )
		return ShowWizardPersistent( hwndParent );
#ifdef _SFX_CLASSIC
	// Classic wizard pages are separate top-level windows. Keep the previous
	// page visible until the next one has been created and painted, then
	// destroy it: this removes the desktop flash between pages.
	if( m_uDlgResourceId != 0 )
		return ShowClassicModal( hRsrcModule, lpDlgTemplate, hwndParent );
#endif
	return DialogBoxIndirectParam( hRsrcModule, lpDlgTemplate, hwndParent, SfxDialogProc, (LPARAM)this );
}

#ifdef _SFX_CLASSIC
INT_PTR CSfxDialog::ShowClassicModal( HMODULE hInst, LPCDLGTEMPLATE lpTemplate, HWND hwndParent )
{
	m_fClassicModal = TRUE;
	m_fClassicModalDone = FALSE;
	m_nClassicModalResult = 0;
	HWND hwnd = ::CreateDialogIndirectParamW( hInst, lpTemplate, hwndParent,
			SfxDialogProc, (LPARAM)this );
	if( hwnd == NULL )
	{
		m_fClassicModal = FALSE;
		return 0;
	}
	::ShowWindow( hwnd, SW_SHOW );
	::RedrawWindow( hwnd, NULL, NULL,
			RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_FRAME );
	if( s_hwndClassicParked != NULL && s_hwndClassicParked != hwnd &&
			::IsWindow( s_hwndClassicParked ) != FALSE )
		::DestroyWindow( s_hwndClassicParked );
	s_hwndClassicParked = NULL;
	if( ::GetForegroundWindow() != hwnd )
		::SetForegroundWindow( hwnd );
	if( ::GetFocus() == NULL || ::IsChild( hwnd, ::GetFocus() ) == FALSE )
	{
		HWND hFirst = ::GetNextDlgTabItem( hwnd, NULL, FALSE );
		if( hFirst != NULL )
			::SetFocus( hFirst );
		else
			::SetFocus( hwnd );
	}
	MSG msg;
	while( m_fClassicModalDone == FALSE )
	{
		int nRet = ::GetMessageW( &msg, NULL, 0, 0 );
		if( nRet <= 0 )
		{
			if( nRet == 0 )
				::PostQuitMessage( (int)msg.wParam );
			break;
		}
		if( m_fClassicModalDone != FALSE )
			break;
		if( ::IsDialogMessageW( hwnd, &msg ) == FALSE )
		{
			::TranslateMessage( &msg );
			::DispatchMessageW( &msg );
		}
	}
	m_fClassicModal = FALSE;
	// The parked window outlives this dialog object, so clean up hooks/fonts and
	// detach the object pointer while the object is still valid.
	DialogProc( WM_DESTROY, 0, 0 );
	if( hwnd != NULL && ::IsWindow( hwnd ) != FALSE )
		::SetWindowLongPtrW( hwnd, GWLP_USERDATA, 0 );
	s_hwndClassicParked = hwnd;
	return m_nClassicModalResult;
}
#endif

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
	if( m_fWizardUi != FALSE && ::IsWindow( GetHwnd() ) != FALSE )
	{
		RECT rc;
		::GetClientRect( GetHwnd(), &rc );
		rc.bottom = WizardHeaderH();
		::InvalidateRect( GetHwnd(), &rc, FALSE );
	}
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


static void SfxExtractUpdateUacShield( HWND hwndDlg )
{
	if( hwndDlg == NULL || ::IsWindow( hwndDlg ) == FALSE )
		return;
	HWND hBtn = ::GetDlgItem( hwndDlg, SDC_BUTTON1 );
	if( hBtn == NULL )
		return;
	BOOL fShield = ( g_fInstallMachine != false ) ? TRUE : FALSE;
	BOOL fHas = ( ::GetPropW( hBtn, L"SfxUacShield" ) != NULL ) ? TRUE : FALSE;
	if( fShield != fHas )
	{
		if( fShield != FALSE )
			::SetPropW( hBtn, L"SfxUacShield", (HANDLE)1 );
		else
			::RemovePropW( hBtn, L"SfxUacShield" );
		::InvalidateRect( hBtn, NULL, TRUE );
	}
}
static BOOL SfxExtractScopeVisible()
{
	if( g_fInstallScopeEnabled == false )
		return FALSE;
	LPCWSTR lpwszShow = GetTextConfigValue( CFG_SHOWINSTALLSCOPE );
	return ( lpwszShow != NULL && lpwszShow[0] == L'1' ) ? TRUE : FALSE;
}

static UInt64 SfxArchiveRequiredBytes()
{
	static BOOL s_fKnown = FALSE;
	static UInt64 s_nBytes = 0;
	if( s_fKnown != FALSE )
		return s_nBytes;
	s_fKnown = TRUE;
	UInt32 nCount = gSfxArchive.GetItemsCount();
	for( UInt32 i = 0; i < nCount; i++ )
	{
		NWindows::NCOM::CPropVariant prop;
		if( gSfxArchive.GetProperty( i, kpidIsDir, &prop ) == S_OK && prop.vt == VT_BOOL &&
				prop.boolVal != VARIANT_FALSE )
			continue;
		prop.Clear();
		if( gSfxArchive.GetProperty( i, kpidSize, &prop ) != S_OK )
			continue;
		if( prop.vt == VT_UI8 )
			s_nBytes += prop.uhVal.QuadPart;
		else if( prop.vt == VT_UI4 )
			s_nBytes += prop.ulVal;
	}
	return s_nBytes;
}

static void SfxFormatDiskSize( UInt64 nBytes, CSfxStringU & strOut )
{
	WCHAR szBuf[32];
	strOut.Empty();
	if( nBytes >= (UInt64)1024 * 1024 * 1024 )
	{
		UInt64 q = nBytes * 100 / ( (UInt64)1024 * 1024 * 1024 );
		wsprintfW( szBuf, L"%u", (unsigned)( q / 100 ) );
		strOut += szBuf;
		strOut += L'.';
		if( ( q % 100 ) < 10 )
			strOut += L'0';
		wsprintfW( szBuf, L"%u", (unsigned)( q % 100 ) );
		strOut += szBuf;
		strOut += L' ';
		strOut += GetLanguageString( STR_UNIT_GB );
	}
	else if( nBytes >= (UInt64)1024 * 1024 )
	{
		UInt64 q = nBytes * 10 / ( (UInt64)1024 * 1024 );
		wsprintfW( szBuf, L"%u", (unsigned)( q / 10 ) );
		strOut += szBuf;
		strOut += L'.';
		wsprintfW( szBuf, L"%u", (unsigned)( q % 10 ) );
		strOut += szBuf;
		strOut += L' ';
		strOut += GetLanguageString( STR_UNIT_MB );
	}
	else if( nBytes >= 1024 )
	{
		wsprintfW( szBuf, L"%u", (unsigned)( nBytes / 1024 ) );
		strOut += szBuf;
		strOut += L' ';
		strOut += GetLanguageString( STR_UNIT_KB );
	}
	else
	{
		wsprintfW( szBuf, L"%u", (unsigned)nBytes );
		strOut += szBuf;
		strOut += L' ';
		strOut += GetLanguageString( STR_UNIT_B );
	}
}

static BOOL SfxDiskFreeBytes( LPCWSTR lpwszPath, UInt64 & nFree )
{
	nFree = 0;
	if( lpwszPath == NULL )
		return FALSE;
	CSfxStringU strPath = lpwszPath;
	strPath.Trim();
	while( strPath.Len() > 0 && ( strPath[ strPath.Len() - 1 ] == L'"' || strPath[ strPath.Len() - 1 ] == L' ' ) )
		strPath.ReleaseBuffer( strPath.Len() - 1 );
	if( strPath.IsEmpty() != false )
		return FALSE;
	int nColon = -1;
	for( int i = 0; i < strPath.Len(); i++ )
	{
		if( strPath[i] == L':' )
		{
			nColon = i;
			break;
		}
	}
	CSfxStringU strRoot;
	if( nColon >= 1 )
	{
		strRoot = strPath.Left( nColon + 1 );
		strRoot += L'\\';
	}
	else if( strPath.Len() >= 2 && strPath[0] == L'\\' && strPath[1] == L'\\' )
		strRoot = strPath;
	else
		return FALSE;
	ULARGE_INTEGER uiFree;
	uiFree.QuadPart = 0;
	if( ::GetDiskFreeSpaceExW( (LPCWSTR)strRoot, &uiFree, NULL, NULL ) == FALSE )
		return FALSE;
	nFree = uiFree.QuadPart;
	return TRUE;
}

static void SfxExtractUpdateDiskLabels( HWND hwndDlg )
{
	if( hwndDlg == NULL || ::IsWindow( hwndDlg ) == FALSE )
		return;
	CSfxStringU strSize;
	CSfxStringU strText = GetLanguageString( STR_DISK_REQUIRED );
	strText += L' ';
	SfxFormatDiskSize( SfxArchiveRequiredBytes(), strSize );
	strText += strSize;
	::SetDlgItemTextW( hwndDlg, SDC_DISKREQUIRED, (LPCWSTR)strText );

	WCHAR wszPath[1024];
	wszPath[0] = L'\0';
	::GetDlgItemTextW( hwndDlg, SDC_EXTRACTPATHEDIT, wszPath, 1024 );
	CSfxStringU strPath = wszPath;
	ReplaceVariables( strPath );
	strText = GetLanguageString( STR_DISK_AVAILABLE );
	strText += L' ';
	UInt64 nFree = 0;
	if( SfxDiskFreeBytes( (LPCWSTR)strPath, nFree ) != FALSE )
	{
		SfxFormatDiskSize( nFree, strSize );
		strText += strSize;
	}
	else
		strText += L"-";
	::SetDlgItemTextW( hwndDlg, SDC_DISKFREE, (LPCWSTR)strText );
}

/*--------------------------------------------------------------------------*/
// CSfxDialog_ExtractPath
/*--------------------------------------------------------------------------*/
static CSfxStringU SfxCurrentUserName()
{
	WCHAR szUser[256];
	DWORD dwSize = 256;
	szUser[0] = L'\0';
	if( ::GetUserNameW( szUser, &dwSize ) != FALSE && szUser[0] != L'\0' )
		return CSfxStringU( szUser );
	WCHAR szEnv[256];
	DWORD nEnv = ::GetEnvironmentVariableW( L"USERNAME", szEnv, 256 );
	if( nEnv > 0 && nEnv < 256 )
		return CSfxStringU( szEnv );
	return CSfxStringU();
}

// "Only for me (current user)": the bracketed part is replaced with the real
// account name taken from the system, e.g. "Only for me (CryptoNick)".
static CSfxStringU SfxScopeUserLabel()
{
	CSfxStringU strLabel = GetLanguageString( STR_INSTALLSCOPE_USER );
	CSfxStringU strUser = SfxCurrentUserName();
	if( strUser.IsEmpty() != false )
		return strLabel;
	int nOpen = -1, nClose = -1;
	for( int i = 0; i < (int)strLabel.Len(); i++ )
	{
		if( strLabel[i] == L'(' && nOpen < 0 )
			nOpen = i;
		else if( strLabel[i] == L')' )
			nClose = i;
	}
	if( nOpen >= 0 && nClose > nOpen )
	{
		CSfxStringU strResult = strLabel.Left( (unsigned)( nOpen + 1 ) );
		strResult += strUser;
		strResult += strLabel.Mid( (unsigned)nClose, strLabel.Len() - (unsigned)nClose );
		return strResult;
	}
	return strLabel;
}
BOOL CSfxDialog_ExtractPath::OnInitDialog()
{
	BOOL	retValue;
	RECT	rc;
	GetDlgItemRect( SDC_EXTRACTPATHEDIT, &rc );
	m_nBrowseButtonSize = rc.bottom-rc.top+2;
	ShowControl( SDC_EXTRACTPATHEDIT, TRUE );
	ShowControl( SDC_EXTRACTPATHBROWSE, TRUE );
	
	HWND hBrowse = GetDlgItem( SDC_EXTRACTPATHBROWSE );
	HICON hIcon = (HICON)::GetPropW( hBrowse, SFX_BROWSE_ICON_PROP );
	if( hIcon == NULL )
	{
		TCHAR		szPath[MAX_PATH+1];
		SHFILEINFO	shfi = { 0 };
		GetSystemDirectory( szPath, MAX_PATH );
		SHGetFileInfo( szPath, 0, &shfi, sizeof(shfi), SHGFI_ICON|SHGFI_SMALLICON|SHGFI_OPENICON );
		hIcon = shfi.hIcon;
		if( hIcon != NULL )
			::SetPropW( hBrowse, SFX_BROWSE_ICON_PROP, (HANDLE)hIcon );
	}
	m_hBrowseIcon = hIcon;

	if( m_fWizardPersistentPage != FALSE )
	{
		if( s_pfnWizardBrowseOldProc == NULL )
		{
			s_pfnWizardBrowseOldProc = (WNDPROC)::SetWindowLongPtrW( hBrowse, GWLP_WNDPROC, (LONG_PTR)ButtonIconProc );
			::SetPropW( hBrowse, L"SfxBrowseOldProc", (HANDLE)s_pfnWizardBrowseOldProc );
		}
		m_pfnOldButtonProc = s_pfnWizardBrowseOldProc;
	}
	else
	{
		m_pfnOldButtonProc = (WNDPROC)::SetWindowLongPtr( hBrowse, GWLP_WNDPROC, (LONG_PTR)ButtonIconProc );
		::SetPropW( hBrowse, L"SfxBrowseOldProc", (HANDLE)m_pfnOldButtonProc );
	}
	retValue = CSfxDialog::OnInitDialog();
	if( m_fWizardUi != FALSE && m_fWizardDirectoryPage != FALSE )
	{
		if( SfxExtractScopeVisible() != FALSE )
		{
			HWND hUser = WizardEnsureControl( SDC_INSTALLSCOPE_USER, L"BUTTON",
					WS_TABSTOP | WS_GROUP | BS_OWNERDRAW );
			if( hUser != NULL )
			{
				::SetWindowTextW( hUser, (LPCWSTR)SfxScopeUserLabel() );
				::ShowWindow( hUser, SW_SHOW );
				::EnableWindow( hUser, TRUE );
				::SetPropW( hUser, L"SfxRadioChecked",
						( g_fInstallMachine == false ) ? (HANDLE)1 : NULL );
			}
			HWND hAll = WizardEnsureControl( SDC_INSTALLSCOPE_ALL, L"BUTTON",
					WS_TABSTOP | BS_OWNERDRAW );
			if( hAll != NULL )
			{
				::SetWindowTextW( hAll, GetLanguageString( STR_INSTALLSCOPE_ALL ) );
				::ShowWindow( hAll, SW_SHOW );
				::EnableWindow( hAll, TRUE );
				::SetPropW( hAll, L"SfxRadioChecked",
						( g_fInstallMachine != false ) ? (HANDLE)1 : NULL );
			}
		}
		HWND hReq = WizardEnsureControl( SDC_DISKREQUIRED, L"STATIC", SS_LEFT | SS_NOPREFIX );
		if( hReq != NULL )
			::ShowWindow( hReq, SW_SHOW );
		HWND hFree = WizardEnsureControl( SDC_DISKFREE, L"STATIC", SS_LEFT | SS_NOPREFIX );
		if( hFree != NULL )
			::ShowWindow( hFree, SW_SHOW );
	}
	if( m_fWizardUi != FALSE && m_fWizardDirectoryPage != FALSE )
		SfxExtractUpdateUacShield( GetHwnd() );
	SetPathText();
	if( m_fWizardUi != FALSE && m_fWizardDirectoryPage != FALSE )
	{
		CalculateDialogSize();
		ResizeAndPosition();
		SetDialogPos();
	}
	return retValue;
}

void CSfxDialog_ExtractPath::CalculateDialogSize()
{
	CSfxDialog::CalculateDialogSize();

	RECT	rc;

	if( m_fWizardUi != FALSE )
	{
		if( m_fWizardFixedPage != FALSE )
			return;
		if( m_dlgSize.cx < (ExtractPathWidth-::GetSystemMetrics(SM_CXDLGFRAME)) )
			m_dlgSize.cx = ExtractPathWidth-::GetSystemMetrics(SM_CXDLGFRAME);
		m_dlgSize.cy += WizardScale( 26 ) + WizardScale( 18 );
		if( m_fWizardDirectoryPage != FALSE )
		{
			m_dlgSize.cy += 2 * WizardScale( 18 ) + WizardScale( 2 ) + WizardScale( 8 ) +
					WizardScale( 14 ) + WizardScale( 12 );
			if( SfxExtractScopeVisible() != FALSE )
				m_dlgSize.cy += 2 * WizardScale( 22 ) + WizardScale( 2 ) + WizardScale( 10 );
		}
		return;
	}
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

	if( m_fWizardUi != FALSE )
	{
		GetClientRect( &rc2 );
		int nEditH = WizardScale( 26 );
		int nBrowseW = WizardScale( 28 );
		int nGap = WizardScale( 6 );
		int nFooterTop = rc2.bottom - WizardFooterH();
		int nEditX = WizardPadX();
		int nEditW = rc2.right - 2 * WizardPadX() - nGap - nBrowseW;
		m_rcGroup.left = m_rcGroup.top = m_rcGroup.right = m_rcGroup.bottom = 0;
		if( m_fWizardDirectoryPage != FALSE )
		{
			int nFramePad = WizardScale( 12 );
			int nFrameTopPad = WizardScale( 14 );
			int nFrameBottomPad = WizardScale( 12 );
			int nFrameLeft = WizardPadX();
			int nFrameRight = rc2.right - WizardPadX();
			nEditX = nFrameLeft + nFramePad;
			nEditW = nFrameRight - nFramePad - nEditX - nGap - nBrowseW;
			if( nEditW < WizardScale( 80 ) ) nEditW = WizardScale( 80 );
			int nInfoH = WizardScale( 18 );
			int nInfoGap = WizardScale( 2 );
			int nInfoY2 = nFooterTop - WizardPadBottom() - nInfoH;
			int nInfoY1 = nInfoY2 - nInfoH - nInfoGap;
			int nEditY = nInfoY1 - WizardScale( 8 ) - nFrameBottomPad - nEditH;
			int nScopeH = WizardScale( 22 );
			BOOL fScope = SfxExtractScopeVisible();
			int nMinEditY = WizardHeaderH() + WizardPadTop() + nFrameTopPad;
			if( fScope != FALSE )
				nMinEditY += 2 * nScopeH + WizardScale( 2 ) + WizardScale( 10 );
			if( nEditY < nMinEditY )
				nEditY = nMinEditY;
			SetDlgItemPos( SDC_EXTRACTPATHEDIT, nEditX, nEditY, nEditW, nEditH, 0 );
			SetDlgItemPos( SDC_EXTRACTPATHBROWSE, nEditX + nEditW + nGap, nEditY, nBrowseW, nEditH, 0 );
			m_nBrowseButtonSize = nBrowseW;
			m_rcGroup.left = nFrameLeft;
			m_rcGroup.top = nEditY - nFrameTopPad;
			m_rcGroup.right = nFrameRight;
			m_rcGroup.bottom = nEditY + nEditH + nFrameBottomPad;
			int nInfoX = nFrameLeft;
			int nInfoW = nFrameRight - nFrameLeft;
			SetDlgItemPos( SDC_DISKREQUIRED, nInfoX, nInfoY1, nInfoW, nInfoH, 0 );
			SetDlgItemPos( SDC_DISKFREE, nInfoX, nInfoY2, nInfoW, nInfoH, 0 );
			if( fScope != FALSE )
			{
				int nAllY = m_rcGroup.top - WizardScale( 10 ) - nScopeH;
				int nUserY = nAllY - nScopeH - WizardScale( 2 );
				SetDlgItemPos( SDC_INSTALLSCOPE_USER, nInfoX, nUserY, nInfoW, nScopeH, 0 );
				SetDlgItemPos( SDC_INSTALLSCOPE_ALL, nInfoX, nAllY, nInfoW, nScopeH, 0 );
			}
		}
		else
		{
			int nEditY = nFooterTop - WizardPadBottom() - nEditH;
			SetDlgItemPos( SDC_EXTRACTPATHEDIT, nEditX, nEditY, nEditW, nEditH, 0 );
			SetDlgItemPos( SDC_EXTRACTPATHBROWSE, nEditX + nEditW + nGap, nEditY, nBrowseW, nEditH, 0 );
			m_nBrowseButtonSize = nBrowseW;
		}
		return;
	}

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

void CSfxDialog_ExtractPath::WizardPaintExtra( HDC hdc )
{
	if( hdc == NULL || m_fWizardUi == FALSE || m_fWizardDirectoryPage == FALSE )
		return;
	if( m_rcGroup.right <= m_rcGroup.left || m_rcGroup.bottom <= m_rcGroup.top )
		return;

	COLORREF crBorder = SfxThemeIsDark() ? RGB( 0x4D, 0x4D, 0x4D ) : RGB( 0xD0, 0xD0, 0xD0 );
	HPEN hPen = ::CreatePen( PS_SOLID, 1, crBorder );
	if( hPen != NULL )
	{
		HGDIOBJ hOldPen = ::SelectObject( hdc, hPen );
		HGDIOBJ hOldBrush = ::SelectObject( hdc, ::GetStockObject( HOLLOW_BRUSH ) );
		int nRadius = WizardScale( 6 );
		::RoundRect( hdc, m_rcGroup.left, m_rcGroup.top, m_rcGroup.right, m_rcGroup.bottom,
				nRadius, nRadius );
		::SelectObject( hdc, hOldBrush );
		::SelectObject( hdc, hOldPen );
		::DeleteObject( hPen );
	}

	WCHAR szTitle[256];
	szTitle[0] = L'\0';
	::GetWindowTextW( GetHwnd(), szTitle, 256 );
	if( szTitle[0] == L'\0' )
		return;
	HGDIOBJ hOldFont = ::SelectObject( hdc, m_hFont );
	SIZE sz = { 0, 0 };
	::GetTextExtentPoint32W( hdc, szTitle, lstrlenW( szTitle ), &sz );
	int nCapX = m_rcGroup.left + WizardScale( 12 );
	RECT rcCap;
	rcCap.left = nCapX - WizardScale( 2 );
	rcCap.right = nCapX + sz.cx + WizardScale( 2 );
	rcCap.top = m_rcGroup.top - sz.cy / 2 - 1;
	rcCap.bottom = m_rcGroup.top - sz.cy / 2 + sz.cy + 1;
	::FillRect( hdc, &rcCap, SfxThemeBgBrush() );
	::SetBkMode( hdc, TRANSPARENT );
	::SetTextColor( hdc, SfxThemeText() );
	RECT rt;
	rt.left = nCapX;
	rt.top = m_rcGroup.top - sz.cy / 2;
	rt.right = nCapX + sz.cx + WizardScale( 4 );
	rt.bottom = rt.top + sz.cy;
	::DrawTextW( hdc, szTitle, -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX );
	::SelectObject( hdc, hOldFont );
}
INT_PTR CALLBACK CSfxDialog_ExtractPath::ButtonIconProc( HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam )
{
	WNDPROC pOldProc = (WNDPROC)::GetPropW( hwnd, L"SfxBrowseOldProc" );
	INT_PTR Result = 0;
	if( pOldProc != NULL )
		Result = ::CallWindowProc( pOldProc, hwnd, message, wParam, lParam );
	else
		Result = DefWindowProc( hwnd, message, wParam, lParam );
	
	HDC		hDC;
	RECT	rc;
	int		nIconCx = ::GetSystemMetrics( SM_CXSMICON );
	int		nIconCy = ::GetSystemMetrics( SM_CYSMICON );
	HICON	hIcon = (HICON)::GetPropW( hwnd, SFX_BROWSE_ICON_PROP );
	switch( message )
	{
	case WM_PAINT:
		// in dark mode the owner-drawn button paints its icon itself
		if( hIcon != NULL && ( ::GetWindowLongPtrW( hwnd, GWL_STYLE ) & BS_TYPEMASK ) != BS_OWNERDRAW )
		{
			hDC = ::GetWindowDC( hwnd );
			::GetWindowRect( hwnd, &rc );
			::DrawIconEx( hDC, (rc.right-rc.left-nIconCx)/2,(rc.bottom-rc.top-nIconCy)/2, hIcon, nIconCx, nIconCy, 0, NULL, DI_MASK|DI_IMAGE );
			::ReleaseDC( hwnd, hDC );
		}
		break;
	case WM_DESTROY:
		if( pOldProc != NULL )
			::SetWindowLongPtrW( hwnd, GWLP_WNDPROC, (LONG_PTR)pOldProc );
		break;
	}

	return Result;
}

void CSfxDialog_ExtractPath::SetPathText()
{
	// the wizard reuses one window: the password page may have replaced the
	// shared edit control with a masked one, so clear the password character
	SendDlgItemMessage( SDC_EXTRACTPATHEDIT, EM_SETPASSWORDCHAR, 0, 0 );
	::SetFocus( GetDlgItem(SDC_EXTRACTPATHEDIT) );
	if( m_fWizardUi != FALSE && m_fWizardDirectoryPage != FALSE &&
			extractPath.IsEmpty() != false && SfxExtractScopeVisible() != FALSE )
		extractPath = SfxInstallDefaultDir( g_fInstallMachine != false );
	SetDlgItemText( SDC_EXTRACTPATHEDIT, extractPath );
	SendDlgItemMessage( SDC_EXTRACTPATHEDIT, EM_SETSEL, extractPath.Len(), extractPath.Len() );
	if( m_fWizardUi != FALSE && m_fWizardDirectoryPage != FALSE )
		SfxExtractUpdateDiskLabels( GetHwnd() );
}

void CSfxDialog_ExtractPath::OnCommand( int nControlID )
{
	if( nControlID == SDC_EXTRACTPATHBROWSE )
	{
		BrowseExtractPath();
	}
	else if( ( nControlID == SDC_INSTALLSCOPE_USER || nControlID == SDC_INSTALLSCOPE_ALL ) &&
			m_fWizardUi != FALSE && m_fWizardDirectoryPage != FALSE &&
			SfxExtractScopeVisible() != FALSE )
	{
		HWND hUser = GetDlgItem( SDC_INSTALLSCOPE_USER );
		HWND hAll = GetDlgItem( SDC_INSTALLSCOPE_ALL );
		BOOL fMachine = ( nControlID == SDC_INSTALLSCOPE_ALL ) ? TRUE : FALSE;
		g_fInstallMachine = ( fMachine != FALSE ) ? true : false;
		if( hUser != NULL )
		{
			::SetPropW( hUser, L"SfxRadioChecked", ( fMachine == FALSE ) ? (HANDLE)1 : NULL );
			::InvalidateRect( hUser, NULL, FALSE );
		}
		if( hAll != NULL )
		{
			::SetPropW( hAll, L"SfxRadioChecked", ( fMachine != FALSE ) ? (HANDLE)1 : NULL );
			::InvalidateRect( hAll, NULL, FALSE );
		}
		CSfxStringU strPath = SfxInstallDefaultDir( g_fInstallMachine );
		extractPath = strPath;
		SetDlgItemText( SDC_EXTRACTPATHEDIT, strPath );
		SendDlgItemMessage( SDC_EXTRACTPATHEDIT, EM_SETSEL, strPath.Len(), strPath.Len() );
		SfxExtractUpdateDiskLabels( GetHwnd() );
		SfxExtractUpdateUacShield( GetHwnd() );
	}
	else if( nControlID == SDC_EXTRACTPATHEDIT )
	{
		if( m_fWizardUi != FALSE && m_fWizardDirectoryPage != FALSE )
			SfxExtractUpdateDiskLabels( GetHwnd() );
	}
	else if( nControlID == SDC_BUTTON1 )
	{
		if( m_fWizardUi != FALSE && m_fWizardDirectoryPage != FALSE && SfxExtractScopeVisible() != FALSE )
		{
			HWND hAll = GetDlgItem( SDC_INSTALLSCOPE_ALL );
			if( hAll != NULL )
				g_fInstallMachine = ( ::GetPropW( hAll, L"SfxRadioChecked" ) != NULL ) ? true : false;
		}
		extractPath = GetDlgItemText(SDC_EXTRACTPATHEDIT);
	}
	CSfxDialog::OnCommand( nControlID );
}

// Modern folder picker (IFileOpenDialog with FOS_PICKFOLDERS): it follows the
// Windows theme and looks native on Windows 11. Returns FALSE when the dialog
// cannot be created/shown, so the caller can fall back to SHBrowseForFolder.
#ifndef _SFX_CLASSIC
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
			BOOL fOwnShell = FALSE;
			if( hShell == NULL )
			{
				hShell = ::LoadLibraryW( L"shell32.dll" );
				fOwnShell = TRUE;
			}
			SfxSHCreateItemFromParsingNameProc pfnCreate = (SfxSHCreateItemFromParsingNameProc)
				::GetProcAddress( hShell, "SHCreateItemFromParsingName" );
			if( pfnCreate != NULL )
			{
				IShellItem * pFolder = NULL;
				if( SUCCEEDED( pfnCreate( lpwszInitial, NULL, IID_PPV_ARGS( &pFolder ) ) ) && pFolder != NULL )
				{
					pDlg->SetFolder( pFolder );
					pDlg->SetDefaultFolder( pFolder );
					pFolder->Release();
				}
			}
			if( fOwnShell != FALSE && hShell != NULL )
				::FreeLibrary( hShell );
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
#endif // !_SFX_CLASSIC

static int CALLBACK SfxBrowseFolderCallback( HWND hwnd, UINT uMsg, LPARAM lParam, LPARAM lpData )
{
	if( uMsg == BFFM_INITIALIZED && lpData != 0 )
		::SendMessageW( hwnd, BFFM_SETSELECTIONW, TRUE, lpData );
	return 0;
}

void CSfxDialog_ExtractPath::BrowseExtractPath()
{
	CSfxStringU strInitial = GetDlgItemText( SDC_EXTRACTPATHEDIT );
	strInitial.Trim();
	while( strInitial.Len() > 0 && ( strInitial[0] == L'"' || strInitial[ strInitial.Len() - 1 ] == L'"' ) )
	{
		if( strInitial[0] == L'"' )
			strInitial = strInitial.Mid( 1, strInitial.Len() - 1 );
		else
			strInitial.ReleaseBuffer( strInitial.Len() - 1 );
	}
	ReplaceVariables( strInitial );

	// the folder picker opens at the path typed in the edit; when the folder
	// does not exist yet, start from the nearest existing parent
	CSfxStringU strStartDir = strInitial;
	while( strStartDir.IsEmpty() == false )
	{
		DWORD dwAttr = ::GetFileAttributesW( (LPCWSTR)strStartDir );
		if( dwAttr != INVALID_FILE_ATTRIBUTES && ( dwAttr & FILE_ATTRIBUTE_DIRECTORY ) != 0 )
			break;
		int nSlash = -1;
		for( int i = (int)strStartDir.Len() - 1; i >= 0; i-- )
		{
			if( strStartDir[i] == L'\\' || strStartDir[i] == L'/' )
			{
				nSlash = i;
				break;
			}
		}
		if( nSlash < 0 )
		{
			strStartDir.Empty();
			break;
		}
		if( nSlash == 0 )
		{
			strStartDir = L"\\";
			break;
		}
		strStartDir = strStartDir.Left( (unsigned)nSlash );
		if( strStartDir.Len() == 2 && strStartDir[1] == L':' )
			strStartDir += L'\\';
	}

	CSfxStringU strPath;
	BOOL fHandled = FALSE;
#ifndef _SFX_CLASSIC
	if( UIStyle != UISTYLE_CLASSIC )
		fHandled = SfxPickFolderModern( GetHwnd(), lpwszExtractPathTitle, (LPCWSTR)strStartDir, strPath );
#else
	UNREFERENCED_PARAMETER( strStartDir );
#endif
	if( fHandled == FALSE )
	{
		BROWSEINFO	bi;
		TCHAR		szPath[MAX_PATH+1];

		memset( &bi, 0, sizeof(bi) );
		bi.hwndOwner = GetHwnd();
		bi.lpszTitle = lpwszExtractPathTitle;
		bi.ulFlags = BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
		bi.lpfn = SfxBrowseFolderCallback;
		bi.lParam = ( strStartDir.IsEmpty() == false ) ? (LPARAM)(LPCWSTR)strStartDir : 0;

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
	if( m_fWizardUi != FALSE )
	{
		int nBodyW = WizardMinWidth() - 2 * WizardPadX();
		WizardMeasureText( (LPCWSTR)ustrExtractPathText, &m_rcExtractPathText, m_hFont, nBodyW );
		if( m_fWizardFixedPage == FALSE )
			m_dlgSize.cy += m_rcExtractPathText.bottom + WizardScale( 8 );
		return;
	}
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
	if( m_fWizardUi != FALSE )
	{
		RECT rcClient;
		GetClientRect( &rcClient );
		int nLabelY = rc.top - WizardScale( 8 ) - m_rcExtractPathText.bottom;
		SetDlgItemPos( SDC_TEXT2, WizardPadX(), nLabelY,
				rcClient.right - 2 * WizardPadX(), m_rcExtractPathText.bottom + 1, 0 );
		SetPathText();
		return;
	}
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
	if( m_fWizardUi != FALSE && lpwszRun != NULL && lpwszRun[0] != L'\0' && hwndRun == NULL )
		hwndRun = WizardEnsureControl( SDC_RUNONFINISH, L"BUTTON", WS_TABSTOP | BS_AUTOCHECKBOX );
#ifdef _SFX_CLASSIC
	if( lpwszRun == NULL || lpwszRun[0] == L'\0' ) lpwszRun = NULL;
#endif
	if( lpwszRun != NULL && lpwszRun[0] != L'\0' )
	{
		LPCWSTR lpwszLabel = GetTextConfigValue( CFG_RUNONFINISHTEXT );
		if( lpwszLabel == NULL || lpwszLabel[0] == L'\0' )
			lpwszLabel = GetLanguageString( STR_RUN_ON_FINISH );
		LPCWSTR lpwszChecked = GetTextConfigValue( CFG_RUNONFINISHCHECKED );
		BOOL fChecked = ( lpwszChecked != NULL && lpwszChecked[0] == L'1' ) ? TRUE : FALSE;
		m_fRunOnFinish = TRUE;
		SetDlgItemText( SDC_RUNONFINISH, lpwszLabel );
		if( hwndRun != NULL )
		{
			::ShowWindow( hwndRun, SW_SHOW );
			::SendMessageW( hwndRun, BM_SETCHECK, fChecked != FALSE ? BST_CHECKED : BST_UNCHECKED, 0 );
		}
	}
	else
	{
		if( hwndRun != NULL )
			::ShowWindow( hwndRun, SW_HIDE );
	}
	// ReadMe= : optional "open readme" check box
	LPCWSTR lpwszReadMe = GetTextConfigValue( CFG_README );
	HWND hwndReadMe = GetDlgItem( SDC_README );
	if( m_fWizardUi != FALSE && lpwszReadMe != NULL && lpwszReadMe[0] != L'\0' && hwndReadMe == NULL )
		hwndReadMe = WizardEnsureControl( SDC_README, L"BUTTON", WS_TABSTOP | BS_AUTOCHECKBOX );
#ifdef _SFX_CLASSIC
	if( lpwszReadMe == NULL || lpwszReadMe[0] == L'\0' || hwndReadMe == NULL ) lpwszReadMe = NULL;
#endif
	if( lpwszReadMe != NULL && lpwszReadMe[0] != L'\0' && hwndReadMe != NULL )
	{
		LPCWSTR lpwszLabel = GetTextConfigValue( CFG_READMETEXT );
		if( lpwszLabel == NULL || lpwszLabel[0] == L'\0' )
			lpwszLabel = GetLanguageString( STR_README );
		LPCWSTR lpwszChecked = GetTextConfigValue( CFG_READMECHECKED );
		BOOL fChecked = ( lpwszChecked != NULL && lpwszChecked[0] == L'1' ) ? TRUE : FALSE;
		m_fReadMe = TRUE;
		SetDlgItemText( SDC_README, lpwszLabel );
		::ShowWindow( hwndReadMe, SW_SHOW );
		::SendMessageW( hwndReadMe, BM_SETCHECK, fChecked != FALSE ? BST_CHECKED : BST_UNCHECKED, 0 );
	}
	else if( hwndReadMe != NULL )
		::ShowWindow( hwndReadMe, SW_HIDE );
	// Reboot=1 : optional "restart the computer" check box
	LPCWSTR lpwszReboot = GetTextConfigValue( CFG_REBOOT );
	BOOL fRebootCfg = ( lpwszReboot != NULL && lpwszReboot[0] == L'1' ) ? TRUE : FALSE;
	HWND hwndReboot = GetDlgItem( SDC_REBOOT );
	if( m_fWizardUi != FALSE && fRebootCfg != FALSE && hwndReboot == NULL )
		hwndReboot = WizardEnsureControl( SDC_REBOOT, L"BUTTON", WS_TABSTOP | BS_AUTOCHECKBOX );
#ifdef _SFX_CLASSIC
	if( hwndReboot == NULL ) fRebootCfg = FALSE;
#endif
	if( fRebootCfg != FALSE && hwndReboot != NULL )
	{
		LPCWSTR lpwszLabel = GetTextConfigValue( CFG_REBOOTTEXT );
		if( lpwszLabel == NULL || lpwszLabel[0] == L'\0' )
			lpwszLabel = GetLanguageString( STR_REBOOT_NOW );
		m_fReboot = TRUE;
		SetDlgItemText( SDC_REBOOT, lpwszLabel );
		::ShowWindow( hwndReboot, SW_SHOW );
		::SendMessageW( hwndReboot, BM_SETCHECK, BST_UNCHECKED, 0 );
	}
	else if( hwndReboot != NULL )
		::ShowWindow( hwndReboot, SW_HIDE );
	// HomePageUrl= : optional "visit the author's website" check box,
	// unchecked by default; VisitSiteChecked=1 makes it checked by default
	LPCWSTR lpwszUrl = GetTextConfigValue( CFG_HOMEPAGEURL );
	BOOL fVisitCfg = ( lpwszUrl != NULL && lpwszUrl[0] != L'\0' ) ? TRUE : FALSE;
	HWND hwndVisit = GetDlgItem( SDC_VISITSITE );
	if( m_fWizardUi != FALSE && fVisitCfg != FALSE && hwndVisit == NULL )
		hwndVisit = WizardEnsureControl( SDC_VISITSITE, L"BUTTON", WS_TABSTOP | BS_AUTOCHECKBOX );
#ifdef _SFX_CLASSIC
	if( hwndVisit == NULL ) fVisitCfg = FALSE;
#endif
	if( fVisitCfg != FALSE && hwndVisit != NULL )
	{
		LPCWSTR lpwszLabel = GetTextConfigValue( CFG_VISITSITETEXT );
		if( lpwszLabel == NULL || lpwszLabel[0] == L'\0' )
			lpwszLabel = GetLanguageString( STR_VISIT_SITE );
		LPCWSTR lpwszChecked = GetTextConfigValue( CFG_VISITSITECHECKED );
		BOOL fChecked = ( lpwszChecked != NULL && lpwszChecked[0] == L'1' ) ? TRUE : FALSE;
		LPCWSTR lpwszRequired = GetTextConfigValue( CFG_VISITSITEREQUIRED );
		BOOL fRequired = ( lpwszRequired != NULL && lpwszRequired[0] == L'1' ) ? TRUE : FALSE;
		m_fVisitSite = TRUE;
		m_fVisitSiteRequired = fRequired;
		if( fRequired != FALSE )
			fChecked = TRUE;
		SetDlgItemText( SDC_VISITSITE, lpwszLabel );
		::ShowWindow( hwndVisit, SW_SHOW );
		::SendMessageW( hwndVisit, BM_SETCHECK, fChecked != FALSE ? BST_CHECKED : BST_UNCHECKED, 0 );
		::EnableWindow( hwndVisit, fRequired != FALSE ? FALSE : TRUE );
	}
	else if( hwndVisit != NULL )
		::ShowWindow( hwndVisit, SW_HIDE );
	if( m_fWizardUi != FALSE )
	{
		SetDlgItemText( SDC_BUTTON1, GetLanguageString( STR_BUTTON_FINISH ) );
		CalculateDialogSize();
		ResizeAndPosition();
		SetDialogPos();
		::InvalidateRect( GetHwnd(), NULL, FALSE );
	}
	if( FinishMessage > 1 )
		SetButtonTimer( FinishMessage );
	MessageBeep( MB_ICONASTERISK );
	return FALSE;
}

void CSfxDialog_FinishMessage::UpdateRunOnFinishState()
{
	// read it while controls still exist: on WM_DESTROY the children are gone
	if( m_fRunOnFinish != FALSE )
		m_fRunOnFinishChecked =
			( SendDlgItemMessage( SDC_RUNONFINISH, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
	if( m_fReadMe != FALSE )
		m_fReadMeChecked =
			( SendDlgItemMessage( SDC_README, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
	if( m_fReboot != FALSE )
		m_fRebootChecked =
			( SendDlgItemMessage( SDC_REBOOT, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
	if( m_fVisitSite != FALSE )
	{
		if( m_fVisitSiteRequired != FALSE )
			m_fVisitSiteChecked = TRUE;
		else
			m_fVisitSiteChecked =
				( SendDlgItemMessage( SDC_VISITSITE, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
	}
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

	m_fClassicEdit = ( m_uDlgResourceId == 0 && UIStyle == UISTYLE_CLASSIC ) ? TRUE : FALSE;

	CSfxDialog::OnInitDialog();

	lpwszAccept = GetTextConfigValue( CFG_LICENSEACCEPTTEXT );
	if( lpwszAccept == NULL || lpwszAccept[ 0 ] == L'\0' )
		lpwszAccept = GetLanguageString( STR_LICENSE_ACCEPT );
#ifdef _SFX_CLASSIC
	{
		SetDlgItemText( SDC_LICENSEACCEPT, lpwszAccept );
		lpwszRequired = GetTextConfigValue( CFG_LICENSEREQUIRED );
		m_fRequired = ( lpwszRequired != NULL && lpwszRequired[ 0 ] == L'0' ) ? FALSE : TRUE;
		if( m_fRequired != FALSE )
		{
			SetButtonText( SDC_BUTTON1, GetLanguageString( STR_LICENSE_ACCEPT_BUTTON ) );
			::EnableWindow( GetDlgItem( SDC_BUTTON1 ), FALSE );
		}
		hwndText = GetDlgItem( SDC_TEXT );
		if( hwndText != NULL )
		{
			HWND hEdit = NULL;
			WCHAR szClass[16];
			szClass[ 0 ] = L'\0';
			::GetClassNameW( hwndText, szClass, 16 );
			if( lstrcmpiW( szClass, L"Edit" ) != 0 )
			{
				RECT rc;
				GetDlgItemRect( SDC_TEXT, &rc );
				CSfxStringU strLicense = GetDlgItemText( SDC_TEXT );
				CSfxStringU strLicenseEdit;
				for( LPCWSTR p = (LPCWSTR)strLicense; *p != L'\0'; p++ )
				{
					if( *p == L'\n' && ( p == (LPCWSTR)strLicense || p[-1] != L'\r' ) )
						strLicenseEdit += L"\r\n";
					else
						strLicenseEdit += *p;
				}
				HFONT hFont = m_hFont != NULL ? m_hFont : (HFONT)SendMessage( WM_GETFONT, 0, 0 );
				::DestroyWindow( hwndText );
				hEdit = ::CreateWindowExW( 0, L"EDIT", (LPCWSTR)strLicenseEdit,
						WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE |
						ES_READONLY | ES_AUTOVSCROLL | ES_LEFT,
						rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
						GetHwnd(), (HMENU)(INT_PTR)SDC_TEXT,
						::GetModuleHandleW( NULL ), NULL );
				if( hEdit != NULL && hFont != NULL )
					::SendMessageW( hEdit, WM_SETFONT, (WPARAM)hFont, TRUE );
			}
			else
				hEdit = hwndText;
			if( hEdit != NULL )
			{
				LONG_PTR style = ::GetWindowLongPtrW( hEdit, GWL_STYLE );
				::SetWindowLongPtrW( hEdit, GWL_STYLE, style | WS_VSCROLL | ES_AUTOVSCROLL |
						ES_MULTILINE | ES_READONLY | ES_LEFT );
			}
		}
		return FALSE;
	}
#endif
	if( m_fClassicEdit != FALSE )
	{
		HWND hwndStatic = GetDlgItem( SDC_TEXT );
		if( hwndStatic != NULL )
		{
			HWND hEdit = NULL;
			RECT rc;
			GetDlgItemRect( SDC_TEXT, &rc );
			CSfxStringU strLicense = GetDlgItemText( SDC_TEXT );
			CSfxStringU strLicenseEdit;
			for( LPCWSTR p = (LPCWSTR)strLicense; *p != L'\0'; p++ )
			{
				if( *p == L'\n' && ( p == (LPCWSTR)strLicense || p[-1] != L'\r' ) )
					strLicenseEdit += L"\r\n";
				else
					strLicenseEdit += *p;
			}
			HFONT hFont = m_hFont != NULL ? m_hFont : (HFONT)SendMessage( WM_GETFONT, 0, 0 );
			::DestroyWindow( hwndStatic );
			hEdit = ::CreateWindowExW( 0, L"EDIT", (LPCWSTR)strLicenseEdit,
					WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE |
					ES_READONLY | ES_AUTOVSCROLL | ES_LEFT,
					rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
					GetHwnd(), (HMENU)(INT_PTR)SDC_TEXT,
					::GetModuleHandleW( NULL ), NULL );
			if( hEdit != NULL )
			{
				SfxThemeApplyToWindow( hEdit );
				if( hFont != NULL )
					::SendMessageW( hEdit, WM_SETFONT, (WPARAM)hFont, TRUE );
			}
		}
		HWND hChk = WizardEnsureControl( SDC_LICENSEACCEPT, L"BUTTON", WS_TABSTOP | BS_AUTOCHECKBOX );
		if( hChk != NULL )
			SetDlgItemText( SDC_LICENSEACCEPT, lpwszAccept );
		lpwszRequired = GetTextConfigValue( CFG_LICENSEREQUIRED );
		m_fRequired = ( lpwszRequired != NULL && lpwszRequired[ 0 ] == L'0' ) ? FALSE : TRUE;
		if( m_fRequired != FALSE )
		{
			SetDlgItemText( SDC_BUTTON1, GetLanguageString( STR_LICENSE_ACCEPT_BUTTON ) );
			::EnableWindow( GetDlgItem( SDC_BUTTON1 ), FALSE );
		}
		CalculateDialogSize();
		ResizeAndPosition();
		SetDialogPos();
		if( GetDlgItem( SDC_BUTTON1 ) != NULL )
			::InvalidateRect( GetDlgItem( SDC_BUTTON1 ), NULL, TRUE );
		::InvalidateRect( GetHwnd(), NULL, FALSE );
		return FALSE;
	}
	if( m_fWizardUi != FALSE )
	{
		HWND hIcon = GetDlgItem( SDC_ICON );
		if( hIcon != NULL )
			::ShowWindow( hIcon, SW_HIDE );
		HWND hChk = WizardEnsureControl( SDC_LICENSEACCEPT, L"BUTTON", WS_TABSTOP | BS_AUTOCHECKBOX );
		if( hChk != NULL )
			::ShowWindow( hChk, SW_SHOW );
		SetDlgItemText( SDC_LICENSEACCEPT, lpwszAccept );
		ShowControl( SDC_TEXT, FALSE );
		HWND hEdit = WizardEnsureControl( SDC_LICENSEEDIT, L"EDIT",
				WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, WS_EX_CLIENTEDGE );
		if( hEdit != NULL )
		{
			HFONT hFont = m_hFont != NULL ? m_hFont : (HFONT)SendMessage( WM_GETFONT, 0, 0 );
			if( hFont != NULL )
				::SendMessageW( hEdit, WM_SETFONT, (WPARAM)hFont, TRUE );
			::SetWindowTextW( hEdit, m_lpwszText );
			HWND hRich = SfxWizardApplyRichText( hEdit, m_lpwszText, hFont );
			if( hRich != NULL )
				hEdit = hRich;
			::ShowWindow( hEdit, SW_SHOW );
		}
	}
	else
	{
		SetDlgItemText( SDC_LICENSEACCEPT, lpwszAccept );
	}

	lpwszRequired = GetTextConfigValue( CFG_LICENSEREQUIRED );
	m_fRequired = ( lpwszRequired != NULL && lpwszRequired[ 0 ] == L'0' ) ? FALSE : TRUE;

	if( m_fWizardUi == FALSE )
		ShowControl( SDC_BACK, FALSE );
	if( m_fWizardUi != FALSE )
		SetDlgItemText( SDC_BUTTON1, GetLanguageString( STR_LICENSE_ACCEPT_BUTTON ) );
	if( m_fRequired != FALSE )
	{
		if( m_fWizardUi == FALSE )
			SetButtonText( SDC_BUTTON1, GetLanguageString( STR_LICENSE_ACCEPT_BUTTON ) );
		::EnableWindow( GetDlgItem( SDC_BUTTON1 ), FALSE );
	}

	// a real license text is longer than the dialog: let it scroll
	hwndText = GetDlgItem( SDC_TEXT );
	if( hwndText != NULL && m_fWizardUi == FALSE )
	{
		LONG_PTR style = ::GetWindowLongPtrW( hwndText, GWL_STYLE );
		::SetWindowLongPtrW( hwndText, GWL_STYLE, style | WS_VSCROLL );
	}
	if( m_fWizardUi != FALSE )
	{
		CalculateDialogSize();
		ResizeAndPosition();
		SetDialogPos();
		if( GetDlgItem( SDC_BUTTON1 ) != NULL )
			::InvalidateRect( GetDlgItem( SDC_BUTTON1 ), NULL, TRUE );
		::InvalidateRect( GetHwnd(), NULL, FALSE );
	}
	return FALSE;
}

void CSfxDialog_License::CalculateDialogSize()
{
	if( m_fWizardUi == FALSE )
	{
		CSfxDialog::CalculateDialogSize();
		if( m_fClassicEdit != FALSE )
		{
			int nMinTextH = WizardScale( 120 );
			int nMaxTextH = WizardScale( 260 );
			RECT rcWork;
			if( ::SystemParametersInfo( SPI_GETWORKAREA, 0, &rcWork, 0 ) != FALSE )
			{
				int nFit = ( rcWork.bottom - rcWork.top ) - WizardScale( 220 );
				if( nFit < nMaxTextH )
					nMaxTextH = nFit;
			}
			if( nMaxTextH < nMinTextH )
				nMaxTextH = nMinTextH;
			int nTextH = (int)m_rcText.bottom;
			if( nTextH > nMaxTextH ) nTextH = nMaxTextH;
			if( nTextH < nMinTextH ) nTextH = nMinTextH;
			m_dlgSize.cy += nTextH - m_rcText.bottom;
			m_rcText.bottom = nTextH;
			m_dlgSize.cy += WizardScale( 10 ) + WizardScale( 22 );
		}
		return;
	}
	int nBodyW = WizardMinWidth() - 2 * WizardPadX();
	RECT rcText;
	::ZeroMemory( &rcText, sizeof( rcText ) );
	WizardMeasureText( m_lpwszText, &rcText, m_hFont, nBodyW );
	int nTextH = rcText.bottom;
	if( m_fWizardFixedPage != FALSE )
	{
		int nBodyH = WizardPageHeight() - WizardHeaderH() - WizardFooterH();
		nTextH = nBodyH - WizardPadTop() - WizardScale( 10 ) - WizardScale( 22 ) - WizardPadBottom();
		if( nTextH < WizardScale( 80 ) ) nTextH = WizardScale( 80 );
	}
	else
	{
		int nMinTextH = WizardScale( 150 );
		int nMaxTextH = WizardScale( 230 );
		if( nTextH < nMinTextH ) nTextH = nMinTextH;
		if( nTextH > nMaxTextH ) nTextH = nMaxTextH;
	}
	m_rcText = rcText;
	m_rcText.right = nBodyW;
	m_rcText.bottom = nTextH;
	int nBodyH = WizardPadTop() + nTextH + WizardScale( 10 ) + WizardScale( 22 ) + WizardPadBottom();
	if( nBodyH < WizardMinBodyH() ) nBodyH = WizardMinBodyH();
	WizardFinishSize( nBodyH );
}

void CSfxDialog_License::ResizeAndPosition()
{
	CSfxDialog::ResizeAndPosition();
	if( m_fWizardUi == FALSE )
	{
		if( m_fClassicEdit != FALSE )
		{
			HWND hChk = GetDlgItem( SDC_LICENSEACCEPT );
			if( hChk != NULL )
			{
				RECT rcClient;
				RECT rcEdit;
				GetClientRect( &rcClient );
				GetDlgItemRect( SDC_TEXT, &rcEdit );
				int nX = rcEdit.left;
				int nW = rcClient.right - SDM_BORDER_RIGHT - nX;
				if( nW < WizardScale( 80 ) ) nW = WizardScale( 80 );
				SetDlgItemPos( SDC_LICENSEACCEPT, nX, rcEdit.bottom + WizardScale( 10 ), nW, WizardScale( 22 ), 0 );
			}
		}
		return;
	}
	RECT rcClient;
	GetClientRect( &rcClient );
	int nPadX = WizardPadX();
	int nBodyW = rcClient.right - 2 * nPadX;
	int nTop = WizardHeaderH() + WizardPadTop();
	int nTextH = m_rcText.bottom;
	SetDlgItemPos( SDC_LICENSEEDIT, nPadX, nTop, nBodyW, nTextH, 0 );
	int nChkY = nTop + nTextH + WizardScale( 10 );
	SetDlgItemPos( SDC_LICENSEACCEPT, nPadX, nChkY, nBodyW, WizardScale( 22 ), 0 );
	SfxWizardSyncScrollBars( GetHwnd() );
}

void CSfxDialog_License::OnCommand( int nControlID )
{
	if( nControlID == SDC_LICENSEACCEPT )
	{
		if( m_fRequired != FALSE )
		{
			BOOL fChecked = ( SendDlgItemMessage( SDC_LICENSEACCEPT, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
			::EnableWindow( GetDlgItem( SDC_BUTTON1 ), fChecked );
			if( m_fWizardUi != FALSE && GetDlgItem( SDC_BUTTON1 ) != NULL )
				::InvalidateRect( GetDlgItem( SDC_BUTTON1 ), NULL, TRUE );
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
static int SfxContentsFindOrAdd( int parent, LPCWSTR p, int len, BOOL fDir )
{
	CSfxStringU name;
	LPWSTR buf = name.GetBuffer( len + 1 );
	if( buf != NULL )
	{
		for( int i = 0; i < len; i++ )
			buf[ i ] = p[ i ];
		buf[ len ] = L'\0';
	}
	name.ReleaseBuffer();
	for( int child = s_contentsTree[ parent ].m_firstChild; child >= 0;
			child = s_contentsTree[ child ].m_nextSibling )
	{
		if( lstrcmpiW( (LPCWSTR)s_contentsTree[ child ].m_name, (LPCWSTR)name ) == 0 )
		{
			if( fDir != FALSE )
				s_contentsTree[ child ].m_fDir = TRUE;
			return child;
		}
	}
	SfxContentsNode node;
	node.m_name = name;
	node.m_parent = parent;
	node.m_fDir = fDir;
	int index = (int)s_contentsTree.Add( node );
	SfxContentsNode & par = s_contentsTree[ parent ];
	if( par.m_lastChild >= 0 )
		s_contentsTree[ par.m_lastChild ].m_nextSibling = index;
	else
		par.m_firstChild = index;
	par.m_lastChild = index;
	return index;
}

static void SfxContentsAddPath( LPCWSTR path, BOOL fDir )
{
	int parent = 0;
	LPCWSTR p = path;
	while( *p != L'\0' )
	{
		while( *p == L'\\' || *p == L'/' )
			p++;
		if( *p == L'\0' )
			break;
		LPCWSTR start = p;
		while( *p != L'\0' && *p != L'\\' && *p != L'/' )
			p++;
		int len = (int)( p - start );
		BOOL fCompDir = ( *p != L'\0' ) ? TRUE : fDir;
		parent = SfxContentsFindOrAdd( parent, start, len, fCompDir );
	}
}

static void SfxContentsCollect( int node )
{
	for( int child = s_contentsTree[ node ].m_firstChild; child >= 0;
			child = s_contentsTree[ child ].m_nextSibling )
	{
		s_contentsVisible.Add( (unsigned)child );
		if( s_contentsTree[ child ].m_fDir != FALSE &&
				s_contentsTree[ child ].m_fExpanded != FALSE )
			SfxContentsCollect( child );
	}
}

static void SfxContentsRefreshList( HWND hList )
{
	if( hList == NULL )
		return;
	s_contentsVisible.Clear();
	if( s_contentsTree.Size() > 0 )
		SfxContentsCollect( 0 );
	::SendMessageW( hList, WM_SETREDRAW, FALSE, 0 );
	::SendMessageW( hList, LB_RESETCONTENT, 0, 0 );
	for( int i = 0; i < (int)s_contentsVisible.Size(); i++ )
	{
		int node = s_contentsVisible[ i ];
		LRESULT pos = ::SendMessageW( hList, LB_ADDSTRING, 0, (LPARAM)L"" );
		if( pos >= 0 )
			::SendMessageW( hList, LB_SETITEMDATA, (WPARAM)pos, (LPARAM)( node + 1 ) );
	}
	::SendMessageW( hList, WM_SETREDRAW, TRUE, 0 );
	::InvalidateRect( hList, NULL, TRUE );
}

static void SfxContentsToggle( HWND hList, int node )
{
	if( node <= 0 || node >= (int)s_contentsTree.Size() )
		return;
	if( s_contentsTree[ node ].m_fDir == FALSE || s_contentsTree[ node ].m_firstChild < 0 )
		return;
	s_contentsTree[ node ].m_fExpanded =
			( s_contentsTree[ node ].m_fExpanded == FALSE ) ? TRUE : FALSE;
	SfxContentsRefreshList( hList );
	for( int i = 0; i < (int)s_contentsVisible.Size(); i++ )
	{
		if( s_contentsVisible[ i ] == node )
		{
			::SendMessageW( hList, LB_SETCURSEL, (WPARAM)i, 0 );
			break;
		}
	}
	::SetFocus( hList );
}

static int SfxContentsNodeAtPoint( HWND hList, int x, int y, BOOL * pfArrow )
{
	LRESULT lr = ::SendMessageW( hList, LB_ITEMFROMPOINT, 0, MAKELPARAM( x, y ) );
	if( HIWORD( lr ) != 0 )
		return -1;
	int idx = (int)LOWORD( lr );
	LRESULT data = ::SendMessageW( hList, LB_GETITEMDATA, (WPARAM)idx, 0 );
	if( data <= 0 )
		return -1;
	int node = (int)data - 1;
	if( pfArrow != NULL )
	{
		int ax = 4 + SfxContentsDepth( node ) * 16;
		*pfArrow = ( x >= ax && x <= ax + 22 ) ? TRUE : FALSE;
	}
	return node;
}

static LRESULT CALLBACK SfxContentsListProc( HWND hwnd, UINT msg, WPARAM wp, LPARAM lp )
{
	if( msg == WM_LBUTTONDOWN )
	{
		int x = (short)LOWORD( lp );
		int y = (short)HIWORD( lp );
		BOOL fArrow = FALSE;
		int node = SfxContentsNodeAtPoint( hwnd, x, y, &fArrow );
		if( node > 0 && s_contentsTree[ node ].m_fDir != FALSE &&
				s_contentsTree[ node ].m_firstChild >= 0 && fArrow != FALSE )
		{
			SfxContentsToggle( hwnd, node );
			return 0;
		}
	}
	else if( msg == WM_LBUTTONDBLCLK )
	{
		int node = SfxContentsNodeAtPoint( hwnd, (short)LOWORD( lp ), (short)HIWORD( lp ), NULL );
		if( node > 0 && s_contentsTree[ node ].m_fDir != FALSE )
		{
			SfxContentsToggle( hwnd, node );
			return 0;
		}
	}
	else if( msg == WM_KEYDOWN && ( wp == VK_RETURN || wp == VK_SPACE ) )
	{
		int sel = (int)::SendMessageW( hwnd, LB_GETCURSEL, 0, 0 );
		if( sel >= 0 )
		{
			LRESULT data = ::SendMessageW( hwnd, LB_GETITEMDATA, (WPARAM)sel, 0 );
			if( data > 0 )
			{
				SfxContentsToggle( hwnd, (int)data - 1 );
				return 0;
			}
		}
	}
	if( s_pfnContentsOldProc != NULL )
		return ::CallWindowProcW( s_pfnContentsOldProc, hwnd, msg, wp, lp );
	return ::DefWindowProcW( hwnd, msg, wp, lp );
}

static void SfxFillContentsList( HWND hwndList )
{
	BOOL fTree = ( ::GetWindowLongPtrW( hwndList, GWL_STYLE ) & LBS_OWNERDRAWFIXED ) != 0 ? TRUE : FALSE;
	if( fTree != FALSE )
	{
		s_contentsTree.Clear();
		SfxContentsNode root;
		root.m_fDir = TRUE;
		s_contentsTree.Add( root );
	}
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
#ifdef _SFX_USE_EXTRACT_MASK
		if( SfxComponentsPathSelected( (LPCWSTR)line ) == false )
			continue;
#endif // _SFX_USE_EXTRACT_MASK
		if( fTree != FALSE )
		{
			SfxContentsAddPath( (LPCWSTR)line, fDir );
			continue;
		}
		if( fDir != FALSE )
		{
			CSfxStringU dir = L"[";
			dir += line;
			dir += L"]";
			line = dir;
		}
		::SendMessageW( hwndList, LB_ADDSTRING, 0, (LPARAM)(LPCWSTR)line );
	}
	if( fTree != FALSE )
		SfxContentsRefreshList( hwndList );
}

BOOL CSfxDialog_Contents::OnInitDialog()
{
	LPCWSTR lpwszText;
	HWND hwndList;

	CSfxDialog::OnInitDialog();

	lpwszText = GetTextConfigValue( CFG_CONTENTSTEXT );
	if( lpwszText == NULL || lpwszText[ 0 ] == L'\0' )
		lpwszText = GetLanguageString( STR_CONTENTS_TEXT );
	SetDlgItemText( SDC_TEXT, lpwszText );
	if( m_fWizardUi != FALSE && m_uDlgResourceId == 0 )
		SfxWizardApplyRichText( GetDlgItem( SDC_TEXT ), lpwszText, m_hFont );

	hwndList = GetDlgItem( SDC_CONTENTSLIST );
	if( m_fWizardUi != FALSE )
	{
		HWND hIcon = GetDlgItem( SDC_ICON );
		if( hIcon != NULL )
			::ShowWindow( hIcon, SW_HIDE );
		if( hwndList == NULL )
			hwndList = WizardEnsureControl( SDC_CONTENTSLIST, L"LISTBOX",
					WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY |
					LBS_OWNERDRAWFIXED | LBS_HASSTRINGS, WS_EX_CLIENTEDGE );
		if( hwndList != NULL )
		{
			::SendMessageW( hwndList, LB_SETITEMHEIGHT, 0,
					(LPARAM)SfxListBoxItemHeight( GetHwnd(), m_hFont, WizardScale( 6 ) ) );
			::ShowWindow( hwndList, SW_SHOW );
		}
	}
	if( hwndList != NULL )
	{
		if( ( ::GetWindowLongPtrW( hwndList, GWL_STYLE ) & LBS_OWNERDRAWFIXED ) != 0 )
			::SendMessageW( hwndList, LB_SETITEMHEIGHT, 0,
					(LPARAM)SfxListBoxItemHeight( GetHwnd(), m_hFont, WizardScale( 6 ) ) );
		WNDPROC pOld = (WNDPROC)::GetWindowLongPtrW( hwndList, GWLP_WNDPROC );
		if( pOld != SfxContentsListProc )
		{
			s_pfnContentsOldProc = pOld;
			::SetWindowLongPtrW( hwndList, GWLP_WNDPROC, (LONG_PTR)SfxContentsListProc );
		}
		SfxFillContentsList( hwndList );
	}
	if( m_fWizardUi != FALSE )
	{
		WizardSetNextButtonText();
		CalculateDialogSize();
		ResizeAndPosition();
		SetDialogPos();
		::InvalidateRect( GetHwnd(), NULL, FALSE );
	}
	return FALSE;
}

void CSfxDialog_Contents::CalculateDialogSize()
{
	if( m_fWizardUi == FALSE )
	{
		CSfxDialog::CalculateDialogSize();
		return;
	}
	int nBodyW = WizardMinWidth() - 2 * WizardPadX();
	RECT rcText;
	::ZeroMemory( &rcText, sizeof( rcText ) );
	CSfxStringU strText = GetDlgItemText( SDC_TEXT );
	WizardMeasureText( (LPCWSTR)strText, &rcText, m_hFont, nBodyW );
	m_rcText = rcText;
	m_rcText.right = nBodyW;
	int nListH = WizardScale( 200 );
	if( m_fWizardFixedPage != FALSE )
	{
		nListH = WizardPageHeight() - WizardHeaderH() - WizardFooterH() - WizardPadTop() -
				m_rcText.bottom - WizardScale( 8 ) - WizardPadBottom();
		if( nListH < WizardScale( 80 ) ) nListH = WizardScale( 80 );
	}
	int nBodyH = WizardPadTop() + m_rcText.bottom + WizardScale( 8 ) + nListH + WizardPadBottom();
	if( nBodyH < WizardMinBodyH() ) nBodyH = WizardMinBodyH();
	WizardFinishSize( nBodyH );
}

void CSfxDialog_Contents::ResizeAndPosition()
{
	CSfxDialog::ResizeAndPosition();
	if( m_fWizardUi == FALSE )
		return;
	RECT rcClient;
	GetClientRect( &rcClient );
	int nPadX = WizardPadX();
	int nBodyW = rcClient.right - 2 * nPadX;
	int nTop = WizardHeaderH() + WizardPadTop();
	int nTextH = m_rcText.bottom;
	SetDlgItemPos( SDC_TEXT, nPadX, nTop, nBodyW, nTextH + 1, 0 );
	int nListH = WizardScale( 200 );
	if( m_fWizardFixedPage != FALSE )
	{
		nListH = WizardPageHeight() - WizardHeaderH() - WizardFooterH() - WizardPadTop() -
				m_rcText.bottom - WizardScale( 8 ) - WizardPadBottom();
		if( nListH < WizardScale( 80 ) ) nListH = WizardScale( 80 );
	}
	int nListY = nTop + nTextH + WizardScale( 8 );
	SetDlgItemPos( SDC_CONTENTSLIST, nPadX, nListY, nBodyW, nListH, 0 );
	SfxWizardSyncScrollBars( GetHwnd() );
}

BOOL SfxContentsDialog()
{
	CSfxDialog_Contents dlg;
	LPCWSTR lpwszTitle = GetTextConfigValue( CFG_CONTENTSTITLE );
	if( lpwszTitle == NULL || lpwszTitle[ 0 ] == L'\0' )
		lpwszTitle = GetLanguageString( STR_CONTENTS_TITLE );
	return dlg.Show( SD_OKCANCEL|SD_ICONINFORMATION, lpwszTitle, L"" );
}

#ifdef _SFX_CLASSIC
/*--------------------------------------------------------------------------*/
// Classic (7zSFXTools) build: the Wizard-style wizard pages are not used.
/*--------------------------------------------------------------------------*/
BOOL SfxComponentsDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText )
{
	UNREFERENCED_PARAMETER( lpwszTitle );
	UNREFERENCED_PARAMETER( lpwszText );
	return TRUE;
}

BOOL SfxStartMenuDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText )
{
	UNREFERENCED_PARAMETER( lpwszTitle );
	UNREFERENCED_PARAMETER( lpwszText );
	return TRUE;
}
BOOL SfxInstallScopeDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText )
{
	UNREFERENCED_PARAMETER( lpwszTitle );
	UNREFERENCED_PARAMETER( lpwszText );
	return TRUE;
}

BOOL SfxConfirmDialog( LPCWSTR lpwszText )
{
	CSfxDialog_Confirm dlg;
	LPCWSTR lpwszCaption = lpwszTitle != NULL ? lpwszTitle : GetLanguageString( STR_TITLE );
	return ( dlg.Show( SD_YESNO | SD_ICONQUESTION, lpwszCaption, lpwszText ) != FALSE ) ? TRUE : FALSE;
}
#else
/*--------------------------------------------------------------------------*/
// CSfxDialog_Components: optional components based on ExtractMask
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_Components::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	if( m_fWizardUi != FALSE )
	{
		HWND hIcon = GetDlgItem( SDC_ICON );
		if( hIcon != NULL )
			::ShowWindow( hIcon, SW_HIDE );
	}
	m_nCount = (int)gSfxComponents.Size();
	if( m_nCount > SDC_COMPONENT_MAX )
		m_nCount = SDC_COMPONENT_MAX;
	for( int i = 0; i < m_nCount; i++ )
	{
		int nID = SDC_COMPONENT_BASE + i;
		HWND hChk = WizardEnsureControl( nID, L"BUTTON", WS_TABSTOP | BS_AUTOCHECKBOX );
		if( hChk != NULL )
		{
			::ShowWindow( hChk, SW_SHOW );
			::SetWindowTextW( hChk, (LPCWSTR)gSfxComponents[i].Label );
			::SendMessageW( hChk, BM_SETCHECK,
					gSfxComponents[i].Checked != FALSE ? BST_CHECKED : BST_UNCHECKED, 0 );
		}
	}
	UpdateComponentStates();
	CalculateDialogSize();
	ResizeAndPosition();
	SetDialogPos();
	::InvalidateRect( GetHwnd(), NULL, FALSE );
	return FALSE;
}

void CSfxDialog_Components::SaveSelection()
{
	for( int i = 0; i < m_nCount && i < (int)gSfxComponents.Size(); i++ )
	{
		HWND hChk = GetDlgItem( SDC_COMPONENT_BASE + i );
		if( hChk == NULL )
			continue;
		if( gSfxComponents[i].Disabled != FALSE || ::IsWindowEnabled( hChk ) == FALSE )
		{
			gSfxComponents[i].Checked = FALSE;
			continue;
		}
		gSfxComponents[i].Checked =
			( ::SendMessageW( hChk, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
		gSfxComponents[i].PrevChecked = gSfxComponents[i].Checked;
	}
}

void CSfxDialog_Components::UpdateComponentStates()
{
	SfxComponentsRefreshDependencies();
	for( int i = 0; i < m_nCount && i < (int)gSfxComponents.Size(); i++ )
	{
		HWND hChk = GetDlgItem( SDC_COMPONENT_BASE + i );
		if( hChk == NULL )
			continue;
		BOOL fDisabled = gSfxComponents[i].Disabled != FALSE ? TRUE : FALSE;
		::EnableWindow( hChk, fDisabled != FALSE ? FALSE : TRUE );
		::SendMessageW( hChk, BM_SETCHECK,
				( gSfxComponents[i].Checked != FALSE && fDisabled == FALSE ) ? BST_CHECKED : BST_UNCHECKED, 0 );
	}
}

void CSfxDialog_Components::OnCommand( int nControlID )
{
	if( nControlID >= SDC_COMPONENT_BASE && nControlID < SDC_COMPONENT_BASE + SDC_COMPONENT_MAX )
	{
		SaveSelection();
		UpdateComponentStates();
		return;
	}
	CSfxDialog::OnCommand( nControlID );
}

void CSfxDialog_Components::OnOK()
{
	SaveSelection();
	CSfxDialog::OnOK();
}

void CSfxDialog_Components::CalculateDialogSize()
{
	if( m_fWizardUi == FALSE )
	{
		CSfxDialog::CalculateDialogSize();
		m_dlgSize.cy += m_nCount * 22 + 10;
		return;
	}
	int nBodyW = WizardMinWidth() - 2 * WizardPadX();
	RECT rcText;
	::ZeroMemory( &rcText, sizeof( rcText ) );
	WizardMeasureText( m_lpwszText, &rcText, m_hFont, nBodyW );
	m_rcText = rcText;
	m_rcText.right = nBodyW;
	int nListH = WizardScale( 200 );
	if( m_fWizardFixedPage != FALSE )
	{
		nListH = WizardPageHeight() - WizardHeaderH() - WizardFooterH() - WizardPadTop() -
				m_rcText.bottom - WizardScale( 8 ) - WizardPadBottom();
		if( nListH < WizardScale( 80 ) ) nListH = WizardScale( 80 );
	}
	int nBodyH = WizardPadTop() + m_rcText.bottom + WizardScale( 8 ) + nListH + WizardPadBottom();
	if( nBodyH < WizardMinBodyH() ) nBodyH = WizardMinBodyH();
	WizardFinishSize( nBodyH );
}

void CSfxDialog_Components::ResizeAndPosition()
{
	CSfxDialog::ResizeAndPosition();
	RECT rcClient;
	GetClientRect( &rcClient );
	if( m_fWizardUi == FALSE )
	{
		int nPadX = SDM_BORDER_LEFT;
		int nTop = SDM_BORDER_TOP;
		SetDlgItemPos( SDC_TEXT, nPadX, nTop, rcClient.right - 2 * nPadX, m_rcText.bottom + 1, 0 );
		int nY = nTop + m_rcText.bottom + 10;
		for( int i = 0; i < m_nCount; i++ )
		{
			SetDlgItemPos( SDC_COMPONENT_BASE + i, nPadX, nY, rcClient.right - 2 * nPadX, 20, 0 );
			nY += 22;
		}
		return;
	}
	int nPadX = WizardPadX();
	int nBodyW = rcClient.right - 2 * nPadX;
	int nTop = WizardHeaderH() + WizardPadTop();
	int nTextH = m_rcText.bottom;
	SetDlgItemPos( SDC_TEXT, nPadX, nTop, nBodyW, nTextH + 1, 0 );
	int nListY = nTop + nTextH + WizardScale( 8 );
	int nFooterTop = rcClient.bottom - WizardFooterH();
	int nAvail = nFooterTop - WizardPadBottom() - nListY;
	int nRowH = WizardScale( 22 );
	int nCount = m_nCount > 0 ? m_nCount : 1;
	if( nAvail > 0 )
	{
		nRowH = nAvail / nCount;
		if( nRowH > WizardScale( 26 ) ) nRowH = WizardScale( 26 );
		if( nRowH < WizardScale( 16 ) ) nRowH = WizardScale( 16 );
	}
	int nY = nListY;
	for( int i = 0; i < m_nCount; i++ )
	{
		SetDlgItemPos( SDC_COMPONENT_BASE + i, nPadX, nY, nBodyW, nRowH, 0 );
		nY += nRowH;
	}
}

BOOL SfxComponentsDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText )
{
	CSfxDialog_Components dlg;
	return dlg.Show( SD_OKCANCEL, lpwszTitle, lpwszText );
}


/*--------------------------------------------------------------------------*/
// CSfxDialog_StartMenu: Start Menu folder selection
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_StartMenu::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	if( m_fWizardUi != FALSE )
	{
		HWND hIcon = GetDlgItem( SDC_ICON );
		if( hIcon != NULL )
			::ShowWindow( hIcon, SW_HIDE );
	}
	HWND hEdit = WizardEnsureControl( SDC_STARTMENUEDIT, L"EDIT",
			WS_TABSTOP | ES_LEFT | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE );
	if( hEdit != NULL )
	{
		::SendMessageW( hEdit, EM_SETPASSWORDCHAR, 0, 0 );
		::ShowWindow( hEdit, SW_SHOW );
		::SetWindowTextW( hEdit, (LPCWSTR)strStartMenuFolder );
		::EnableWindow( hEdit, TRUE );
	}
	// "Create a Start Menu folder" checkbox: the folder name edit is editable
	// only while it is checked
	{
		HWND hChkFolder = WizardEnsureControl( SDC_STARTMENUFOLDERCHECK, L"BUTTON",
				WS_TABSTOP | BS_AUTOCHECKBOX );
		if( hChkFolder != NULL )
		{
			LPCWSTR lpwszLabel = GetTextConfigValue( CFG_STARTMENUFOLDERCHECKTEXT );
			if( lpwszLabel == NULL || lpwszLabel[0] == L'\0' )
				lpwszLabel = GetLanguageString( STR_STARTMENU_CREATE );
			::SetWindowTextW( hChkFolder, lpwszLabel );
			::SendMessageW( hChkFolder, BM_SETCHECK,
					g_fStartMenuFolderChecked != false ? BST_CHECKED : BST_UNCHECKED, 0 );
			::EnableWindow( hChkFolder, TRUE );
			::ShowWindow( hChkFolder, SW_SHOW );
			if( hEdit != NULL )
				::EnableWindow( hEdit, g_fStartMenuFolderChecked != false ? TRUE : FALSE );
		}
	}
	// desktop shortcut checkbox (only when DesktopShortcut=... is configured)
	BOOL fDesktop = FALSE;
	if( GetTextConfigValue( CFG_DESKTOPSHORTCUT ) != NULL &&
			GetTextConfigValue( CFG_DESKTOPSHORTCUT )[0] != L'\0' )
		fDesktop = TRUE;
	if( fDesktop != FALSE )
	{
		HWND hChk = WizardEnsureControl( SDC_DESKTOPSHORTCUT, L"BUTTON",
				WS_TABSTOP | BS_AUTOCHECKBOX );
		if( hChk != NULL )
		{
			LPCWSTR lpwszLabel = GetTextConfigValue( CFG_DESKTOPSHORTCUTTEXT );
			if( lpwszLabel == NULL || lpwszLabel[0] == L'\0' )
				lpwszLabel = GetLanguageString( STR_DESKTOP_SHORTCUT );
			::ShowWindow( hChk, SW_SHOW );
			::SetWindowTextW( hChk, lpwszLabel );
			::SendMessageW( hChk, BM_SETCHECK,
					g_fDesktopShortcutChecked != FALSE ? BST_CHECKED : BST_UNCHECKED, 0 );
			::EnableWindow( hChk, TRUE );
		}
	}
	CalculateDialogSize();
	ResizeAndPosition();
	SetDialogPos();
	if( hEdit != NULL )
		::SetFocus( hEdit );
	::InvalidateRect( GetHwnd(), NULL, FALSE );
	return FALSE;
}

void CSfxDialog_StartMenu::OnCommand( int nControlID )
{
	if( nControlID == SDC_STARTMENUFOLDERCHECK )
	{
		HWND hChk = GetDlgItem( SDC_STARTMENUFOLDERCHECK );
		HWND hEdit = GetDlgItem( SDC_STARTMENUEDIT );
		if( hChk != NULL && hEdit != NULL )
		{
			BOOL fChecked = ( ::SendMessageW( hChk, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
			::EnableWindow( hEdit, fChecked );
		}
		return;
	}
	CSfxDialog::OnCommand( nControlID );
}

void CSfxDialog_StartMenu::OnOK()
{
	HWND hEdit = GetDlgItem( SDC_STARTMENUEDIT );
	if( hEdit != NULL )
	{
		CSfxStringU str = GetDlgItemText( SDC_STARTMENUEDIT );
		str.Trim();
		CSfxStringU clean;
		for( int i = 0; i < (int)str.Len(); i++ )
		{
			WCHAR c = str[i];
			if( c == L'/' ) c = L'\\';
			if( c == L':' || c == L'*' || c == L'?' || c == L'"' ||
					c == L'<' || c == L'>' || c == L'|' )
				c = L' ';
			clean += c;
		}
		clean.Trim();
		while( clean.Len() > 0 && clean[clean.Len()-1] == L'\\' )
			clean.ReleaseBuffer( clean.Len()-1 );
		while( clean.Len() > 0 && clean[0] == L'\\' )
			clean.Delete( 0, 1 );
		// never allow "." or ".." path components
		CSfxStringU safe;
		CSfxStringU part;
		for( int i = 0; i <= (int)clean.Len(); i++ )
		{
			WCHAR c = ( i < (int)clean.Len() ) ? clean[i] : L'\\';
			if( c == L'\\' )
			{
				part.Trim();
				bool fDotPart = ( part.Len() == 1 && part[0] == L'.' ) ||
						( part.Len() == 2 && part[0] == L'.' && part[1] == L'.' );
				if( part.IsEmpty() == false && fDotPart == false )
				{
					if( safe.IsEmpty() == false ) safe += L'\\';
					safe += part;
				}
				part.Empty();
			}
			else
				part += c;
		}
		strStartMenuFolder = safe;
	}
	HWND hChk = GetDlgItem( SDC_DESKTOPSHORTCUT );
	if( hChk != NULL )
		g_fDesktopShortcutChecked =
			( ::SendMessageW( hChk, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? TRUE : FALSE;
	HWND hChkFolder = GetDlgItem( SDC_STARTMENUFOLDERCHECK );
	if( hChkFolder != NULL )
		g_fStartMenuFolderChecked =
			( ::SendMessageW( hChkFolder, BM_GETCHECK, 0, 0 ) == BST_CHECKED ) ? true : false;
	CSfxDialog::OnOK();
}

void CSfxDialog_StartMenu::CalculateDialogSize()
{
	CSfxDialog::CalculateDialogSize();
	if( m_fWizardUi == FALSE )
		m_dlgSize.cy += 30 + 12 + 18 + 4;
}

void CSfxDialog_StartMenu::ResizeAndPosition()
{
	CSfxDialog::ResizeAndPosition();
	RECT rcClient;
	GetClientRect( &rcClient );
	HWND hEdit = GetDlgItem( SDC_STARTMENUEDIT );
	if( hEdit == NULL )
		return;
	int nBorderW = rcClient.right - SDM_BORDER_LEFT - SDM_BORDER_RIGHT;
	if( m_fWizardUi == FALSE )
	{
		RECT rcBtn;
		GetDlgItemRect( SDC_BUTTON1, &rcBtn );
		int nH = 18;
		int nEditY = rcBtn.top - 12 - nH;
		int nChkH = 18;
		int nFolderChkY = nEditY - 4 - nChkH;
		int nDeskChkY = nFolderChkY - 2 - nChkH;
		HWND hChk = GetDlgItem( SDC_DESKTOPSHORTCUT );
		if( hChk != NULL )
			SetDlgItemPos( SDC_DESKTOPSHORTCUT, SDM_BORDER_LEFT, nDeskChkY, nBorderW, nChkH, 0 );
		if( GetDlgItem( SDC_STARTMENUFOLDERCHECK ) != NULL )
			SetDlgItemPos( SDC_STARTMENUFOLDERCHECK, SDM_BORDER_LEFT, nFolderChkY, nBorderW, nChkH, 0 );
		SetDlgItemPos( SDC_STARTMENUEDIT, SDM_BORDER_LEFT, nEditY, nBorderW, nH, 0 );
		::SendMessageW( hEdit, EM_SETSEL, 0, 0 );
		return;
	}
	int nEditH = WizardScale( 26 );
	int nFooterTop = rcClient.bottom - WizardFooterH();
	int nEditY = nFooterTop - WizardPadBottom() - nEditH;
	int nEditX = WizardPadX();
	int nEditW = rcClient.right - 2 * WizardPadX();
	if( nEditW < WizardScale( 80 ) ) nEditW = WizardScale( 80 );
	int nChkH = WizardScale( 20 );
	int nFolderChkY = nEditY - WizardScale( 4 ) - nChkH;
	int nDeskChkY = nFolderChkY - WizardScale( 2 ) - nChkH;
	HWND hChk = GetDlgItem( SDC_DESKTOPSHORTCUT );
	if( hChk != NULL )
		SetDlgItemPos( SDC_DESKTOPSHORTCUT, nEditX, nDeskChkY, nEditW, nChkH, 0 );
	if( GetDlgItem( SDC_STARTMENUFOLDERCHECK ) != NULL )
		SetDlgItemPos( SDC_STARTMENUFOLDERCHECK, nEditX, nFolderChkY, nEditW, nChkH, 0 );
	SetDlgItemPos( SDC_STARTMENUEDIT, nEditX, nEditY, nEditW, nEditH, 0 );
	::SendMessageW( hEdit, EM_SETSEL, 0, 0 );
}

BOOL SfxStartMenuDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText )
{
	CSfxDialog_StartMenu dlg;
	return dlg.Show( SD_OKCANCEL, lpwszTitle, lpwszText );
}
/*--------------------------------------------------------------------------*/
// CSfxDialog_InstallScope: per-user / all-users installation scope
/*--------------------------------------------------------------------------*/
BOOL CSfxDialog_InstallScope::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	if( m_fWizardUi != FALSE )
	{
		HWND hIcon = GetDlgItem( SDC_ICON );
		if( hIcon != NULL )
			::ShowWindow( hIcon, SW_HIDE );
	}
	BOOL fElevated = SfxEnvIsElevated();
	HWND hUser = WizardEnsureControl( SDC_INSTALLSCOPE_USER, L"BUTTON",
			WS_TABSTOP | WS_GROUP | BS_OWNERDRAW );
	if( hUser != NULL )
	{
		::SetWindowTextW( hUser, (LPCWSTR)SfxScopeUserLabel() );
		::ShowWindow( hUser, SW_SHOW );
		::EnableWindow( hUser, TRUE );
		::SetPropW( hUser, L"SfxRadioChecked",
				( g_fInstallMachine == false ) ? (HANDLE)1 : NULL );
	}
	HWND hAll = WizardEnsureControl( SDC_INSTALLSCOPE_ALL, L"BUTTON",
			WS_TABSTOP | BS_OWNERDRAW );
	if( hAll != NULL )
	{
		::SetWindowTextW( hAll, GetLanguageString( STR_INSTALLSCOPE_ALL ) );
		::ShowWindow( hAll, SW_SHOW );
		::EnableWindow( hAll, fElevated );
		::SetPropW( hAll, L"SfxRadioChecked",
				( g_fInstallMachine != false && fElevated != FALSE ) ? (HANDLE)1 : NULL );
	}
	CalculateDialogSize();
	ResizeAndPosition();
	SetDialogPos();
	::InvalidateRect( GetHwnd(), NULL, FALSE );
	return FALSE;
}

void CSfxDialog_InstallScope::OnOK()
{
	HWND hAll = GetDlgItem( SDC_INSTALLSCOPE_ALL );
	HWND hUser = GetDlgItem( SDC_INSTALLSCOPE_USER );
	if( hAll != NULL && ::IsWindowEnabled( hAll ) != FALSE )
		g_fInstallMachine = ( ::GetPropW( hAll, L"SfxRadioChecked" ) != NULL ) ? true : false;
	else if( hUser != NULL )
		g_fInstallMachine = false;
	CSfxDialog::OnOK();
}

void CSfxDialog_InstallScope::OnCommand( int nControlID )
{
	if( nControlID == SDC_INSTALLSCOPE_USER || nControlID == SDC_INSTALLSCOPE_ALL )
	{
		HWND hUser = GetDlgItem( SDC_INSTALLSCOPE_USER );
		HWND hAll = GetDlgItem( SDC_INSTALLSCOPE_ALL );
		if( nControlID == SDC_INSTALLSCOPE_ALL &&
				( hAll == NULL || ::IsWindowEnabled( hAll ) == FALSE ) )
			return;
		if( hUser != NULL )
		{
			::SetPropW( hUser, L"SfxRadioChecked",
					( nControlID == SDC_INSTALLSCOPE_USER ) ? (HANDLE)1 : NULL );
			::InvalidateRect( hUser, NULL, FALSE );
		}
		if( hAll != NULL )
		{
			::SetPropW( hAll, L"SfxRadioChecked",
					( nControlID == SDC_INSTALLSCOPE_ALL ) ? (HANDLE)1 : NULL );
			::InvalidateRect( hAll, NULL, FALSE );
		}
		return;
	}
	CSfxDialog::OnCommand( nControlID );
}
void CSfxDialog_InstallScope::CalculateDialogSize()
{
	CSfxDialog::CalculateDialogSize();
}

void CSfxDialog_InstallScope::ResizeAndPosition()
{
	CSfxDialog::ResizeAndPosition();
	RECT rcClient;
	GetClientRect( &rcClient );
	int nH = WizardScale( 20 );
	int nFooterTop = rcClient.bottom - WizardFooterH();
	int nBottom = nFooterTop - WizardPadBottom();
	int nY = nBottom - 2 * nH - WizardScale( 6 );
	if( nY < WizardHeaderH() + WizardPadTop() )
		nY = WizardHeaderH() + WizardPadTop();
	HWND hUser = GetDlgItem( SDC_INSTALLSCOPE_USER );
	HWND hAll = GetDlgItem( SDC_INSTALLSCOPE_ALL );
	if( hUser != NULL )
		SetDlgItemPos( SDC_INSTALLSCOPE_USER, WizardPadX(), nY, rcClient.right - 2 * WizardPadX(), nH, 0 );
	if( hAll != NULL )
		SetDlgItemPos( SDC_INSTALLSCOPE_ALL, WizardPadX(), nY + nH + WizardScale( 6 ), rcClient.right - 2 * WizardPadX(), nH, 0 );
}

BOOL SfxInstallScopeDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText )
{
	CSfxDialog_InstallScope dlg;
	return dlg.Show( SD_OKCANCEL, lpwszTitle, lpwszText );
}

BOOL SfxConfirmDialog( LPCWSTR lpwszText )
{
	CSfxDialog_Confirm dlg;
	LPCWSTR lpwszCaption = lpwszTitle != NULL ? lpwszTitle : GetLanguageString( STR_TITLE );
	return ( dlg.Show( SD_YESNO | SD_ICONQUESTION, lpwszCaption, lpwszText ) != FALSE ) ? TRUE : FALSE;
}
#endif // !_SFX_CLASSIC

/*--------------------------------------------------------------------------*/
// CSfxDialog_Language: installer UI language selection
/*--------------------------------------------------------------------------*/
static DWORD SfxParseLanguageId( LPCWSTR lpwszText )
{
	while( *lpwszText == L' ' || *lpwszText == L'\t' )
		lpwszText++;
	DWORD dwValue = 0;
	if( lpwszText[0] == L'0' && ( lpwszText[1] == L'x' || lpwszText[1] == L'X' ) )
	{
		lpwszText += 2;
		while( *lpwszText != L'\0' )
		{
			int nDigit = -1;
			if( *lpwszText >= L'0' && *lpwszText <= L'9' ) nDigit = *lpwszText - L'0';
			else if( *lpwszText >= L'a' && *lpwszText <= L'f' ) nDigit = *lpwszText - L'a' + 10;
			else if( *lpwszText >= L'A' && *lpwszText <= L'F' ) nDigit = *lpwszText - L'A' + 10;
			if( nDigit < 0 )
				break;
			dwValue = ( dwValue << 4 ) | (DWORD)nDigit;
			lpwszText++;
		}
	}
	else
	{
		while( *lpwszText >= L'0' && *lpwszText <= L'9' )
		{
			dwValue = dwValue * 10 + (DWORD)( *lpwszText - L'0' );
			lpwszText++;
		}
	}
	return dwValue;
}

BOOL CSfxDialog_Language::OnInitDialog()
{
	CSfxDialog::OnInitDialog();
	if( m_fWizardUi != FALSE )
	{
		HWND hIcon = GetDlgItem( SDC_ICON );
		if( hIcon != NULL )
			::ShowWindow( hIcon, SW_HIDE );
	}
	HWND hwndList = GetDlgItem( SDC_CONTENTSLIST );
	if( hwndList == NULL )
		hwndList = WizardEnsureControl( SDC_CONTENTSLIST, L"LISTBOX",
				WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY |
				LBS_OWNERDRAWFIXED | LBS_HASSTRINGS, WS_EX_CLIENTEDGE );
	if( hwndList != NULL )
	{
		if( m_uDlgResourceId == 0 )
			::SendMessageW( hwndList, LB_SETITEMHEIGHT, 0,
					(LPARAM)SfxListBoxItemHeight( GetHwnd(), m_hFont, WizardScale( 6 ) ) );
		::ShowWindow( hwndList, SW_SHOW );
	}
	m_nCount = 0;
	m_dwSelected = 0;
	LPCWSTR lpwszList = GetTextConfigValue( CFG_LANGUAGELIST );
	if( lpwszList == NULL || lpwszList[0] == L'\0' )
		lpwszList = L"1033:English;1049:Русский";
	int nSelected = -1;
	DWORD dwCurrent = idSfxLang != 0 ? (DWORD)idSfxLang : (DWORD)GetUILanguage();
	CSfxStringU strItem;
	for( int nGuard = 0; nGuard < 4096; nGuard++ )
	{
		WCHAR c = *lpwszList;
		if( c == L';' || c == L'\0' )
		{
			strItem.Trim();
			if( strItem.IsEmpty() == false && m_nCount < 32 )
			{
				int nColon = strItem.Find( L':' );
				CSfxStringU strID = nColon >= 0 ? strItem.Left( nColon ) : strItem;
				CSfxStringU strName = nColon >= 0 ? strItem.Mid( nColon + 1, strItem.Len() - nColon - 1 ) : CSfxStringU();
				strName.Trim();
				DWORD dwID = SfxParseLanguageId( (LPCWSTR)strID );
				if( dwID > 0 && dwID <= 0xffff )
				{
					if( strName.IsEmpty() != false )
					{
						WCHAR wszBuf[16];
						wsprintfW( wszBuf, L"%u", (unsigned)dwID );
						strName = wszBuf;
					}
					m_LangIds[m_nCount] = dwID;
					if( hwndList != NULL )
						::SendMessageW( hwndList, LB_ADDSTRING, 0, (LPARAM)(LPCWSTR)strName );
					if( dwID == dwCurrent && nSelected < 0 )
						nSelected = m_nCount;
					m_nCount++;
				}
			}
			strItem.Empty();
			if( c == L'\0' )
				break;
		}
		else
			strItem += c;
		lpwszList++;
	}
	if( m_nCount == 0 )
	{
		m_LangIds[0] = 1033;
		if( hwndList != NULL )
			::SendMessageW( hwndList, LB_ADDSTRING, 0, (LPARAM)L"English" );
		m_nCount = 1;
		nSelected = 0;
	}
	if( nSelected < 0 )
		nSelected = 0;
	if( hwndList != NULL && nSelected < m_nCount )
	{
		::SendMessageW( hwndList, LB_SETCURSEL, nSelected, 0 );
		m_dwSelected = m_LangIds[nSelected];
	}
	if( m_uDlgResourceId != 0 )
	{
		HWND hBack = GetDlgItem( SDC_BACK );
		if( hBack != NULL )
			::ShowWindow( hBack, SW_HIDE );
		SetButtonText( SDC_BUTTON1, GetLanguageString( STR_BUTTON_NEXT ) );
		if( hwndList != NULL )
			::SetFocus( hwndList );
		::InvalidateRect( GetHwnd(), NULL, FALSE );
		return FALSE;
	}
	CalculateDialogSize();
	ResizeAndPosition();
	SetDialogPos();
	::InvalidateRect( GetHwnd(), NULL, FALSE );
	return FALSE;
}

void CSfxDialog_Language::OnOK()
{
	int nSel = (int)SendDlgItemMessage( SDC_CONTENTSLIST, LB_GETCURSEL, 0, 0 );
	if( nSel >= 0 && nSel < m_nCount )
		m_dwSelected = m_LangIds[nSel];
	CSfxDialog::OnOK();
}

void CSfxDialog_Language::CalculateDialogSize()
{
	if( m_uDlgResourceId != 0 )
		return;
	if( m_fWizardUi == FALSE )
	{
		CSfxDialog::CalculateDialogSize();
		m_dlgSize.cy += 150;
		return;
	}
	int nBodyW = WizardMinWidth() - 2 * WizardPadX();
	RECT rcText;
	::ZeroMemory( &rcText, sizeof( rcText ) );
	WizardMeasureText( m_lpwszText, &rcText, m_hFont, nBodyW );
	m_rcText = rcText;
	m_rcText.right = nBodyW;
	int nListH = WizardScale( 200 );
	if( m_fWizardFixedPage != FALSE )
	{
		nListH = WizardPageHeight() - WizardHeaderH() - WizardFooterH() - WizardPadTop() -
				m_rcText.bottom - WizardScale( 8 ) - WizardPadBottom();
		if( nListH < WizardScale( 80 ) ) nListH = WizardScale( 80 );
	}
	int nBodyH = WizardPadTop() + m_rcText.bottom + WizardScale( 8 ) + nListH + WizardPadBottom();
	if( nBodyH < WizardMinBodyH() ) nBodyH = WizardMinBodyH();
	WizardFinishSize( nBodyH );
}

void CSfxDialog_Language::ResizeAndPosition()
{
	if( m_uDlgResourceId != 0 )
		return;
	CSfxDialog::ResizeAndPosition();
	RECT rcClient;
	GetClientRect( &rcClient );
	if( m_fWizardUi == FALSE )
	{
		int nPadX = SDM_BORDER_LEFT;
		int nTop = SDM_BORDER_TOP;
		SetDlgItemPos( SDC_TEXT, nPadX, nTop, rcClient.right - 2 * nPadX, m_rcText.bottom + 1, 0 );
		SetDlgItemPos( SDC_CONTENTSLIST, nPadX, nTop + m_rcText.bottom + 8,
				rcClient.right - 2 * nPadX, 150, 0 );
		return;
	}
	int nPadX = WizardPadX();
	int nBodyW = rcClient.right - 2 * nPadX;
	int nTop = WizardHeaderH() + WizardPadTop();
	int nTextH = m_rcText.bottom;
	SetDlgItemPos( SDC_TEXT, nPadX, nTop, nBodyW, nTextH + 1, 0 );
	int nListY = nTop + nTextH + WizardScale( 8 );
	int nListH = rcClient.bottom - WizardFooterH() - WizardPadBottom() - nListY;
	if( nListH < WizardScale( 80 ) ) nListH = WizardScale( 80 );
	SetDlgItemPos( SDC_CONTENTSLIST, nPadX, nListY, nBodyW, nListH, 0 );
	SfxWizardSyncScrollBars( GetHwnd() );
}

BOOL SfxLanguageDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText )
{
	CSfxDialog_Language dlg;
	BOOL fRet = dlg.Show( SD_OKCANCEL, lpwszTitle, lpwszText );
	if( fRet != FALSE )
	{
		extern DWORD g_dwSfxSelectedLanguage;
		g_dwSfxSelectedLanguage = dlg.GetSelectedLanguage();
	}
	return fRet;
}
/*--------------------------------------------------------------------------*/
// CSfxDialog_Extract
/*--------------------------------------------------------------------------*/
HWND hwndExtractDlg = NULL;
CSfxDialog_Extract * pwndExtractDialog = NULL;

void SfxExtractDialogEndPage()
{
	if( hwndExtractDlg != NULL && pwndExtractDialog != NULL &&
			::IsWindow( hwndExtractDlg ) != FALSE &&
			::IsBadReadPtr( pwndExtractDialog, sizeof(CSfxDialog_Extract) ) == FALSE )
		pwndExtractDialog->SfxEndPage( 0 );
	else if( hwndExtractDlg != NULL )
		::EndDialog( hwndExtractDlg, 0 );
}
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

	if( m_fWizardUi != FALSE && m_fWizardFixedPage != FALSE )
	{
		if( (GUIFlags&GUIFLAGS_PERCENT_TEXT) != 0 )
			CalculateTextRect( PERCENTS_100, &m_rcPercentText, m_hFont, DT_LEFT|DT_NOPREFIX|DT_SINGLELINE );
		return;
	}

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
	if( m_fWizardUi != FALSE )
	{
		GetClientRect( &rc );
		int nFooterTop = rc.bottom - WizardFooterH();
		nBottom = nFooterTop - WizardPadBottom();
		int nClientWidth = rc.right - 2 * WizardPadX();
		if( (GUIFlags&GUIFLAGS_PERCENT_TEXT) != 0 )
		{
			nBottom -= m_rcPercentText.bottom;
			SetDlgItemPos( SDC_TEXT2, WizardPadX(), nBottom, nClientWidth, m_rcPercentText.bottom + 1, 0 );
			nBottom -= WizardScale( 6 );
		}
		GetDlgItemRect( SDC_PROGRESS, &rc );
		int nProgH = rc.bottom - rc.top;
		nBottom -= nProgH;
		SetDlgItemPos( SDC_PROGRESS, WizardPadX(), nBottom, nClientWidth, nProgH, 0 );
		return;
	}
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
	{
		EndDialog( FALSE );
		return;
	}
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
void CSfxDialog_Password::PositionPasswordText()
{
	if( m_fWizardUi == FALSE )
		return;
	HWND hText = GetDlgItem( SDC_TEXT );
	HWND hEdit = GetDlgItem( SDC_PASSWORDEDIT );
	if( hText == NULL || hEdit == NULL )
		return;
	RECT rcText;
	GetDlgItemRect( SDC_TEXT, &rcText );
	RECT rcEdit;
	GetDlgItemRect( SDC_PASSWORDEDIT, &rcEdit );
	int nTextX = rcText.left;
	int nTextW = rcText.right - rcText.left;
	if( nTextW <= 0 )
		return;
	int nPageTop = WizardHeaderH() + WizardPadTop();
	int nGap = WizardScale( 8 );
	int nBottom = rcEdit.top - nGap;
	int nAvail = nBottom - nPageTop;
	if( nAvail < WizardScale( 16 ) )
	{
		nAvail = WizardScale( 16 );
		nBottom = nPageTop + nAvail;
	}
	// Plain text stays bottom-anchored above the password field. RTF fills the
	// whole body area from the top down instead: RichEdit renders it itself and
	// we do not need to guess a height from font sizes or RTF markup.
	if( SfxWizardTextIsRtf( (LPCWSTR)m_strPasswordPrompt ) != FALSE )
	{
		SetDlgItemPos( SDC_TEXT, nTextX, nPageTop, nTextW, nAvail, 0 );
		return;
	}
	CSfxStringU strText = GetDlgItemText( SDC_TEXT );
	int nTextH = WizardMeasureText( (LPCWSTR)strText, NULL, m_hFont, nTextW );
	if( nTextH < WizardScale( 16 ) )
		nTextH = WizardScale( 16 );
	else
		nTextH += 1;
	if( nTextH > nAvail )
		nTextH = nAvail;
	int nTextY = nBottom - nTextH;
	if( nTextY < nPageTop )
		nTextY = nPageTop;
	SetDlgItemPos( SDC_TEXT, nTextX, nTextY, nTextW, nTextH, 0 );
}
void CSfxDialog_Password::InitPasswordReveal()
{
	HWND hEdit = GetDlgItem( SDC_PASSWORDEDIT );
	if( hEdit == NULL )
		return;
	m_fPasswordShown = FALSE;
	m_wchPasswordChar = 0;
	HWND hEye = WizardEnsureControl( SDC_PASSWORDREVEAL, L"BUTTON", BS_OWNERDRAW | WS_CLIPSIBLINGS );
	if( hEye == NULL )
		return;
	if( ::GetPropW( hEye, L"SfxRevealOldProc" ) == NULL )
	{
		WNDPROC pOld = (WNDPROC)::SetWindowLongPtrW( hEye, GWLP_WNDPROC, (LONG_PTR)SfxPasswordRevealProc );
		if( pOld != NULL )
			::SetPropW( hEye, L"SfxRevealOldProc", (HANDLE)pOld );
	}
	::RemovePropW( hEye, L"SfxPasswordShown" );
	::RemovePropW( hEye, L"SfxRevealHot" );
	::EnableWindow( hEye, TRUE );
	::ShowWindow( hEye, SW_SHOW );
	PositionPasswordReveal();
}

void CSfxDialog_Password::PositionPasswordReveal()
{
	HWND hEdit = GetDlgItem( SDC_PASSWORDEDIT );
	HWND hEye = GetDlgItem( SDC_PASSWORDREVEAL );
	if( hEdit == NULL || hEye == NULL )
		return;
	RECT rcEdit;
	GetDlgItemRect( SDC_PASSWORDEDIT, &rcEdit );
	int nEditH = rcEdit.bottom - rcEdit.top;
	int nEditW = rcEdit.right - rcEdit.left;
	if( nEditH <= 0 || nEditW <= 0 )
		return;
	int nInset = WizardScale( 2 );
	int nRightGap = WizardScale( 4 );
	int nBtnH = nEditH - 2 * nInset;
	if( nBtnH < WizardScale( 12 ) )
		nBtnH = WizardScale( 12 );
	int nBtnW = nBtnH;
	if( nBtnW > nEditW / 2 )
		nBtnW = nEditW / 2;
	int nX = rcEdit.right - nInset - nRightGap - nBtnW;
	int nY = rcEdit.top + ( nEditH - nBtnH ) / 2;
	::SetWindowPos( hEye, HWND_TOP, nX, nY, nBtnW, nBtnH, SWP_NOACTIVATE );
	int nRightMargin = nBtnW + nRightGap + WizardScale( 4 );
	::SendMessageW( hEdit, EM_SETMARGINS, EC_RIGHTMARGIN, MAKELONG( 0, nRightMargin ) );
}

void CSfxDialog_Password::TogglePasswordReveal()
{
	HWND hEdit = GetDlgItem( SDC_PASSWORDEDIT );
	if( hEdit == NULL )
		return;
	HWND hEye = GetDlgItem( SDC_PASSWORDREVEAL );
	DWORD dwSel = (DWORD)::SendMessageW( hEdit, EM_GETSEL, 0, 0 );
	if( m_fPasswordShown == FALSE )
	{
		if( m_wchPasswordChar == 0 )
		{
			WCHAR wch = (WCHAR)::SendMessageW( hEdit, EM_GETPASSWORDCHAR, 0, 0 );
			m_wchPasswordChar = ( wch != 0 ) ? wch : (WCHAR)0x25CF;
		}
		::SendMessageW( hEdit, EM_SETPASSWORDCHAR, 0, 0 );
		m_fPasswordShown = TRUE;
	}
	else
	{
		WCHAR wch = ( m_wchPasswordChar != 0 ) ? m_wchPasswordChar : (WCHAR)0x25CF;
		::SendMessageW( hEdit, EM_SETPASSWORDCHAR, (WPARAM)wch, 0 );
		m_fPasswordShown = FALSE;
	}
	::SendMessageW( hEdit, EM_SETSEL, LOWORD( dwSel ), HIWORD( dwSel ) );
	::SetFocus( hEdit );
	if( hEye != NULL )
	{
		if( m_fPasswordShown != FALSE )
			::SetPropW( hEye, L"SfxPasswordShown", (HANDLE)1 );
		else
			::RemovePropW( hEye, L"SfxPasswordShown" );
		::InvalidateRect( hEye, NULL, TRUE );
	}
	::InvalidateRect( hEdit, NULL, TRUE );
}

void CSfxDialog_Password::ResizeAndPosition()
{
	CSfxDialog_ExtractPath::ResizeAndPosition();
	PositionPasswordText();
	PositionPasswordReveal();
}

BOOL CSfxDialog_Password::OnInitDialog()
{
	m_strPasswordPrompt = ( m_lpwszText != NULL ) ? m_lpwszText : L"";
#ifdef _SFX_CLASSIC
	CSfxDialog::OnInitDialog();

	RECT rcClient;
	GetClientRect( &rcClient );
	int nPadX = WizardScale( 20 );
	int nWidth = rcClient.right - 2 * nPadX;
	if( nWidth < 80 )
		nWidth = 80;

	RECT rcText;
	GetDlgItemRect( SDC_TEXT, &rcText );
	int nTextHMin = WizardScale( 16 );
	int nTextTop = rcText.top;

	RECT rcBtn;
	GetDlgItemRect( SDC_BUTTON1, &rcBtn );
	if( rcBtn.bottom <= rcBtn.top )
	{
		rcBtn.top = rcClient.bottom - WizardScale( 34 );
		rcBtn.bottom = rcClient.bottom - WizardScale( 11 );
	}
	int nEditH = WizardScale( 26 );
	int nEditY = rcBtn.top - WizardScale( 27 ) - nEditH;
	int nMinY = nTextTop + nTextHMin + WizardScale( 8 );
	if( nEditY < nMinY )
		nEditY = nMinY;

	// The prompt can grow from the top of the page down to the password field.
	int nTextH = nEditY - WizardScale( 8 ) - nTextTop;
	if( nTextH < nTextHMin )
		nTextH = nTextHMin;
	SetDlgItemPos( SDC_TEXT, nPadX, nTextTop, nWidth, nTextH, 0 );

	HWND hOldEdit = GetDlgItem( SDC_PASSWORDEDIT );
	if( hOldEdit != NULL )
		::DestroyWindow( hOldEdit );
	HWND hEdit = ::CreateWindowExW( WS_EX_CLIENTEDGE, L"EDIT", L"",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | ES_PASSWORD | ES_LEFT | ES_AUTOHSCROLL,
			nPadX, nEditY, nWidth, nEditH, GetHwnd(), (HMENU)(INT_PTR)SDC_PASSWORDEDIT,
			::GetModuleHandleW( NULL ), NULL );
	if( hEdit != NULL )
	{
		HFONT hFont = m_hFont != NULL ? m_hFont : (HFONT)SendMessage( WM_GETFONT, 0, 0 );
		if( hFont != NULL )
			::SendMessageW( hEdit, WM_SETFONT, (WPARAM)hFont, TRUE );
		::SetFocus( hEdit );
	}
	InitPasswordReveal();
	return FALSE;
#else
	CSfxDialog_ExtractPath::OnInitDialog();
	// Password pages use IDD_PASSWORD (m_uDlgResourceId != 0), so the generic
	// Wizard RTF pass in CSfxDialog::OnInitDialog() is skipped; convert the
	// prompt explicitly. PositionPasswordText() runs after this and measures the
	// plain text returned by GetDlgItemText() on the resulting RichEdit.
	SfxWizardApplyRichText( GetDlgItem( SDC_TEXT ), m_lpwszText, m_hFont );

	RECT	rc1;
	RECT	rc2;

	ShowControl( SDC_EXTRACTPATHBROWSE, FALSE );
	GetDlgItemRect( SDC_EXTRACTPATHBROWSE, &rc2 );
	GetDlgItemRect( SDC_PASSWORDEDIT, &rc1 );
	::DestroyWindow( GetDlgItem(SDC_PASSWORDEDIT) );
	::CreateWindowExA( WS_EX_CLIENTEDGE,
						WC_EDITA, "",
						WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_CLIPSIBLINGS|ES_PASSWORD|ES_LEFT|ES_AUTOHSCROLL,
						rc1.left,rc1.top, rc2.right-rc1.left, rc1.bottom-rc1.top,
						GetHwnd(), (HMENU)SDC_PASSWORDEDIT, NULL, NULL );
	SendDlgItemMessage( SDC_PASSWORDEDIT, WM_SETFONT, SendMessage(WM_GETFONT,0,0), 1 );
	// Wizard password page: the prompt sits just above the password field and
	// grows upward when the text is longer.
	SetFocus( GetDlgItem(SDC_PASSWORDEDIT) );
	PositionPasswordText();
	InitPasswordReveal();
	return 0;
#endif
}

void CSfxDialog_Password::OnCommand( int nControlID )
{
	if( nControlID == SDC_PASSWORDREVEAL )
	{
		TogglePasswordReveal();
		return;
	}
	if( nControlID == SDC_BUTTON1 )
	{
		m_strPassword = GetDlgItemText(SDC_PASSWORDEDIT);
		CSfxDialog::OnCommand( nControlID );
		return;
	}
	if( nControlID == IDOK )
	{
		m_strPassword = GetDlgItemText(SDC_PASSWORDEDIT);
		OnOK();
		return;
	}
	CSfxDialog::OnCommand( nControlID );
}

void CSfxDialog_Password::OnOK()
{
	// A validator set by the wizard checks the password while this very
	// window stays open, so a wrong password only updates the prompt text
	// and never opens a second password window.
	CSfxArchive::CPassword::ValidateProc pfnValidate = CSfxArchive::CPassword::GetValidateProc();
	if( pfnValidate != NULL && pfnValidate( (LPCWSTR)m_strPassword ) == FALSE )
	{
		LPCWSTR lpwszWrong = GetTextConfigValue( CFG_PASSWORD_WRONG_TEXT );
		if( lpwszWrong == NULL || lpwszWrong[0] == L'\0' )
			lpwszWrong = GetLanguageString( STR_PASSWORD_WRONG );
		m_strPasswordPrompt = lpwszWrong;
		HWND hText = GetDlgItem( SDC_TEXT );
		if( SfxWizardTextIsRtf( lpwszWrong ) != FALSE )
			SfxWizardApplyRichText( hText, lpwszWrong, m_hFont );
		else
			SetDlgItemText( SDC_TEXT, lpwszWrong );
		PositionPasswordText();
		SetDlgItemText( SDC_PASSWORDEDIT, L"" );
		m_strPassword.Empty();
		SetFocus( GetDlgItem( SDC_PASSWORDEDIT ) );
		return;
	}
	CSfxDialog::OnOK();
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

#define SFX_CFG_SCROLL_CLASS	L"SfxConfigScrollBar"

struct SfxConfigScrollState
{
	HWND	hwnd;
	HWND	edit;
	int		orient;
	BOOL	dragging;
	int		dragOffset;
};

static ATOM s_atomConfigScroll = 0;

static void SfxConfigScrollMetrics( SfxConfigScrollState * st, RECT * prc,
		int * pThumbStart, int * pThumbLen, int * pTrackStart, int * pTrackLen, int * pMaxPos )
{
	::GetClientRect( st->hwnd, prc );
	int margin = 2;
	int total = ( st->orient == SB_VERT ) ? ( prc->bottom - prc->top ) : ( prc->right - prc->left );
	int trackLen = total - 2 * margin;
	if( trackLen < 1 ) trackLen = 1;
	SCROLLINFO si;
	::ZeroMemory( &si, sizeof( si ) );
	si.cbSize = sizeof( si );
	si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
	if( ::GetScrollInfo( st->edit, st->orient, &si ) == FALSE )
	{
		si.nMin = 0;
		si.nMax = 0;
		si.nPage = 1;
		si.nPos = 0;
	}
	int maxPos = si.nMax - (int)si.nPage + 1;
	if( maxPos < si.nMin ) maxPos = si.nMin;
	int range = si.nMax - si.nMin + 1;
	int len = trackLen;
	if( range > 0 && si.nPage > 0 && (int)si.nPage < range )
	{
		len = (int)( (LONGLONG)trackLen * (int)si.nPage / range );
		int minLen = 22;
		if( len < minLen ) len = minLen;
		if( len > trackLen ) len = trackLen;
	}
	int start = 0;
	if( maxPos > si.nMin && trackLen > len )
	{
		start = (int)( (LONGLONG)( trackLen - len ) * ( si.nPos - si.nMin ) / ( maxPos - si.nMin ) );
		if( start < 0 ) start = 0;
		if( start > trackLen - len ) start = trackLen - len;
	}
	if( pThumbStart ) *pThumbStart = margin + start;
	if( pThumbLen ) *pThumbLen = len;
	if( pTrackStart ) *pTrackStart = margin;
	if( pTrackLen ) *pTrackLen = trackLen;
	if( pMaxPos ) *pMaxPos = maxPos;
}

static void SfxConfigScrollNotify( SfxConfigScrollState * st, int cmd, int pos )
{
	WPARAM wp = (WPARAM)(WORD)cmd;
	if( cmd == SB_THUMBTRACK || cmd == SB_THUMBPOSITION )
		wp |= ( (WPARAM)(WORD)pos << 16 );
	if( st->orient == SB_VERT )
		::SendMessageW( st->edit, WM_VSCROLL, wp, 0 );
	else
		::SendMessageW( st->edit, WM_HSCROLL, wp, 0 );
	if( ::IsWindow( st->hwnd ) )
		::InvalidateRect( st->hwnd, NULL, FALSE );
}

static int SfxConfigScrollPosAt( SfxConfigScrollState * st, int coord, int dragOffset )
{
	RECT rc;
	int start, len, tstart, tlen, maxPos;
	SfxConfigScrollMetrics( st, &rc, &start, &len, &tstart, &tlen, &maxPos );
	int avail = tlen - len;
	if( avail <= 0 || maxPos <= 0 )
		return 0;
	int off = coord - dragOffset - tstart;
	if( off < 0 ) off = 0;
	if( off > avail ) off = avail;
	return (int)( (LONGLONG)off * maxPos / avail );
}

static void SfxConfigScrollPaint( SfxConfigScrollState * st )
{
	PAINTSTRUCT ps;
	HDC hdc = ::BeginPaint( st->hwnd, &ps );
	if( hdc == NULL )
		return;
	RECT rc;
	::GetClientRect( st->hwnd, &rc );
	HBRUSH hTrack = ::CreateSolidBrush( RGB( 0x24, 0x24, 0x24 ) );
	::FillRect( hdc, &rc, hTrack );
	::DeleteObject( hTrack );
	int start, len, tstart, tlen, maxPos;
	SfxConfigScrollMetrics( st, &rc, &start, &len, &tstart, &tlen, &maxPos );
	COLORREF clr = st->dragging ? RGB( 0x8A, 0x8A, 0x8A ) : RGB( 0x54, 0x54, 0x54 );
	RECT tr;
	if( st->orient == SB_VERT )
	{
		int w = rc.right - rc.left;
		int pad = ( w >= 14 ) ? 4 : 2;
		tr.left = pad;
		tr.right = w - pad;
		tr.top = start;
		tr.bottom = start + len;
	}
	else
	{
		int h = rc.bottom - rc.top;
		int pad = ( h >= 14 ) ? 4 : 2;
		tr.top = pad;
		tr.bottom = h - pad;
		tr.left = start;
		tr.right = start + len;
	}
	if( tr.right > tr.left && tr.bottom > tr.top )
	{
		HBRUSH hThumb = ::CreateSolidBrush( clr );
		HPEN hPen = ::CreatePen( PS_SOLID, 1, clr );
		HGDIOBJ hOldBrush = ::SelectObject( hdc, hThumb );
		HGDIOBJ hOldPen = ::SelectObject( hdc, hPen );
		int radius = ( st->orient == SB_VERT ) ? ( tr.right - tr.left ) : ( tr.bottom - tr.top );
		if( radius > 8 ) radius = 8;
		::RoundRect( hdc, tr.left, tr.top, tr.right, tr.bottom, radius, radius );
		::SelectObject( hdc, hOldBrush );
		::SelectObject( hdc, hOldPen );
		::DeleteObject( hThumb );
		::DeleteObject( hPen );
	}
	::EndPaint( st->hwnd, &ps );
}

static LRESULT CALLBACK SfxConfigScrollProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	SfxConfigScrollState * st = (SfxConfigScrollState *)::GetWindowLongPtrW( hwnd, GWLP_USERDATA );
	if( uMsg == WM_NCCREATE )
	{
		CREATESTRUCTW * cs = (CREATESTRUCTW *)lParam;
		st = (SfxConfigScrollState *)cs->lpCreateParams;
		::SetWindowLongPtrW( hwnd, GWLP_USERDATA, (LONG_PTR)st );
		if( st != NULL )
			st->hwnd = hwnd;
		return TRUE;
	}
	if( st == NULL )
		return ::DefWindowProcW( hwnd, uMsg, wParam, lParam );
	switch( uMsg )
	{
	case WM_ERASEBKGND:
		return 1;
	case WM_PAINT:
		SfxConfigScrollPaint( st );
		return 0;
	case WM_LBUTTONDOWN:
		{
			int x = (short)LOWORD( lParam );
			int y = (short)HIWORD( lParam );
			RECT rc;
			int start, len, tstart, tlen, maxPos;
			SfxConfigScrollMetrics( st, &rc, &start, &len, &tstart, &tlen, &maxPos );
			int coord = ( st->orient == SB_VERT ) ? y : x;
			if( maxPos <= 0 )
				return 0;
			if( coord >= start && coord < start + len )
			{
				st->dragging = TRUE;
				st->dragOffset = coord - start;
				::SetCapture( hwnd );
				::InvalidateRect( hwnd, NULL, FALSE );
			}
			else
				SfxConfigScrollNotify( st, ( coord < start ) ? SB_PAGEUP : SB_PAGEDOWN, 0 );
		}
		return 0;
	case WM_MOUSEMOVE:
		if( st->dragging )
		{
			int x = (short)LOWORD( lParam );
			int y = (short)HIWORD( lParam );
			int coord = ( st->orient == SB_VERT ) ? y : x;
			int pos = SfxConfigScrollPosAt( st, coord, st->dragOffset );
			SfxConfigScrollNotify( st, SB_THUMBTRACK, pos );
		}
		return 0;
	case WM_LBUTTONUP:
		if( st->dragging )
		{
			int x = (short)LOWORD( lParam );
			int y = (short)HIWORD( lParam );
			int coord = ( st->orient == SB_VERT ) ? y : x;
			int pos = SfxConfigScrollPosAt( st, coord, st->dragOffset );
			st->dragging = FALSE;
			::ReleaseCapture();
			SfxConfigScrollNotify( st, SB_THUMBPOSITION, pos );
			SfxConfigScrollNotify( st, SB_ENDSCROLL, 0 );
		}
		return 0;
	case WM_CAPTURECHANGED:
		if( st->dragging )
		{
			st->dragging = FALSE;
			::InvalidateRect( hwnd, NULL, FALSE );
		}
		return 0;
	case WM_MOUSEWHEEL:
		if( st->edit != NULL && ::IsWindow( st->edit ) != FALSE )
		{
			::SendMessageW( st->edit, WM_MOUSEWHEEL, wParam, lParam );
			::InvalidateRect( hwnd, NULL, FALSE );
		}
		return 0;
	case WM_NCDESTROY:
		if( ::GetCapture() == hwnd )
			::ReleaseCapture();
		::SetWindowLongPtrW( hwnd, GWLP_USERDATA, 0 );
		delete st;
		return ::DefWindowProcW( hwnd, uMsg, wParam, lParam );
	}
	return ::DefWindowProcW( hwnd, uMsg, wParam, lParam );
}

static BOOL SfxConfigScrollRegister()
{
	if( s_atomConfigScroll != 0 )
		return TRUE;
	WNDCLASSEXW wc;
	::ZeroMemory( &wc, sizeof( wc ) );
	wc.cbSize = sizeof( wc );
	wc.lpfnWndProc = SfxConfigScrollProc;
	wc.hInstance = ::GetModuleHandleW( NULL );
	wc.hCursor = ::LoadCursor( NULL, IDC_ARROW );
	wc.lpszClassName = SFX_CFG_SCROLL_CLASS;
	s_atomConfigScroll = ::RegisterClassExW( &wc );
	return s_atomConfigScroll != 0;
}

static HWND SfxConfigScrollCreate( HWND parent, HWND edit, int orient )
{
	if( SfxConfigScrollRegister() == FALSE )
		return NULL;
	SfxConfigScrollState * st = new SfxConfigScrollState;
	if( st == NULL )
		return NULL;
	::ZeroMemory( st, sizeof( *st ) );
	st->edit = edit;
	st->orient = orient;
	HWND h = ::CreateWindowExW( 0, SFX_CFG_SCROLL_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
			0, 0, 10, 10, parent, NULL, ::GetModuleHandleW( NULL ), st );
	if( h == NULL )
		delete st;
	return h;
}

/*--------------------------------------------------------------------------*/
// Dark overlay scrollbars for the remaining edit/list controls in dark mode.
// The native scrollbar style stays on the control (it reserves the right/bottom
// band and provides the real scroll range); owner-drawn bars of the same class
// as the -sfxconfig window are drawn over that native band.
/*--------------------------------------------------------------------------*/
#define SFX_DARK_SCROLL_PROP	L"SfxDarkScrollSet"

struct SfxDarkScrollSet
{
	HWND	target;
	HWND	parent;
	HWND	v;
	HWND	h;
	WNDPROC	oldProc;
	int		left;
	int		top;
	int		right;
	int		bottom;
	int		barV;
	int		barH;
	BOOL	hadV;
	BOOL	hadH;
};

static BOOL SfxCtrlHasTextOverflow( HWND hCtrl );
static void SfxDarkScrollSetNeedV( SfxDarkScrollSet * set, BOOL fNeed );

static void SfxDarkScrollPlace( SfxDarkScrollSet * set )
{
	if( set == NULL || set->target == NULL || set->parent == NULL ||
			::IsWindow( set->target ) == FALSE || ::IsWindow( set->parent ) == FALSE )
		return;
	RECT wr;
	::GetWindowRect( set->target, &wr );
	POINT pts[ 2 ] = { { wr.left, wr.top }, { wr.right, wr.bottom } };
	::MapWindowPoints( NULL, set->parent, pts, 2 );
	int winW = wr.right - wr.left;
	int winH = wr.bottom - wr.top;
	if( winW <= 0 || winH <= 0 )
		return;
	if( set->v != NULL && ::IsWindow( set->v ) != FALSE && set->hadV != FALSE )
	{
		int vw = set->barV;
		int vh = winH - set->top - set->bottom - ( set->hadH != FALSE ? set->barH : 0 );
		if( vw > 0 && vh > 1 )
			::SetWindowPos( set->v, HWND_TOP, pts[ 0 ].x + winW - set->right - vw,
					pts[ 0 ].y + set->top, vw, vh, SWP_NOACTIVATE );
	}
	if( set->h != NULL && ::IsWindow( set->h ) != FALSE && set->hadH != FALSE )
	{
		int hh = set->barH;
		int hw = winW - set->left - set->right - ( set->hadV != FALSE ? set->barV : 0 );
		if( hh > 0 && hw > 1 )
			::SetWindowPos( set->h, HWND_TOP, pts[ 0 ].x + set->left,
					pts[ 0 ].y + winH - set->bottom - hh, hw, hh, SWP_NOACTIVATE );
	}
}

static void SfxDarkScrollInvalidate( SfxDarkScrollSet * set )
{
	if( set == NULL )
		return;
	if( set->v != NULL && ::IsWindow( set->v ) != FALSE )
		::InvalidateRect( set->v, NULL, FALSE );
	if( set->h != NULL && ::IsWindow( set->h ) != FALSE )
		::InvalidateRect( set->h, NULL, FALSE );
}

// The wizard host may still be hidden while the next page is being laid out.
// Use the control's own WS_VISIBLE style instead of IsWindowVisible() so a
// scrollbar needed by a long license text is kept when the page is shown.
static BOOL SfxCtrlShownByStyle( HWND hCtrl )
{
	if( hCtrl == NULL || ::IsWindow( hCtrl ) == FALSE )
		return FALSE;
	return ( ( ::GetWindowLongPtrW( hCtrl, GWL_STYLE ) & WS_VISIBLE ) != 0 ) ? TRUE : FALSE;
}

static LRESULT CALLBACK SfxDarkScrollTargetProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	SfxDarkScrollSet * set = (SfxDarkScrollSet *)::GetPropW( hwnd, SFX_DARK_SCROLL_PROP );
	if( uMsg == WM_NCDESTROY )
	{
		LRESULT lr = ( set != NULL && set->oldProc != NULL ) ?
				::CallWindowProcW( set->oldProc, hwnd, uMsg, wParam, lParam ) :
				::DefWindowProcW( hwnd, uMsg, wParam, lParam );
		if( set != NULL )
		{
			::RemovePropW( hwnd, SFX_DARK_SCROLL_PROP );
			if( set->v != NULL && ::IsWindow( set->v ) != FALSE )
				::DestroyWindow( set->v );
			if( set->h != NULL && ::IsWindow( set->h ) != FALSE )
				::DestroyWindow( set->h );
			delete set;
		}
		return lr;
	}
	LRESULT lr = ( set != NULL && set->oldProc != NULL ) ?
			::CallWindowProcW( set->oldProc, hwnd, uMsg, wParam, lParam ) :
			::DefWindowProcW( hwnd, uMsg, wParam, lParam );
	if( set != NULL )
	{
		switch( uMsg )
		{
		case WM_WINDOWPOSCHANGED:
		case WM_SIZE:
		case WM_MOVE:
			SfxDarkScrollSetNeedV( set, ( SfxCtrlShownByStyle( hwnd ) != FALSE &&
					SfxCtrlHasTextOverflow( hwnd ) != FALSE ) ? TRUE : FALSE );
			break;
		case WM_SHOWWINDOW:
			SfxDarkScrollSetNeedV( set, ( wParam != 0 &&
					SfxCtrlHasTextOverflow( hwnd ) != FALSE ) ? TRUE : FALSE );
			break;
		case WM_VSCROLL:
		case WM_HSCROLL:
		case WM_MOUSEWHEEL:
		case WM_KEYDOWN:
		case WM_KEYUP:
		case WM_CHAR:
		case WM_LBUTTONDOWN:
		case WM_LBUTTONUP:
		case WM_LBUTTONDBLCLK:
		case WM_SETTEXT:
		case LB_SETTOPINDEX:
		case LB_SETCURSEL:
		case LB_ADDSTRING:
		case LB_INSERTSTRING:
		case LB_DELETESTRING:
		case LB_RESETCONTENT:
		case EM_SETSEL:
		case EM_SCROLL:
		case EM_SCROLLCARET:
			SfxDarkScrollInvalidate( set );
			break;
		}
	}
	return lr;
}

static BOOL SfxDarkScrollClassSupported( HWND target )
{
	char szClass[64];
	szClass[0] = '\0';
	if( ::GetClassNameA( target, szClass, 64 ) == 0 )
		return FALSE;
	if( lstrcmpiA( szClass, "Edit" ) == 0 || lstrcmpiA( szClass, "ListBox" ) == 0 )
		return TRUE;
	CharLowerBuffA( szClass, lstrlenA( szClass ) );
	return ( strstr( szClass, "richedit" ) != NULL ) ? TRUE : FALSE;
}

static void SfxDarkScrollAttach( HWND target )
{
	if( target == NULL || ::IsWindow( target ) == FALSE )
		return;
	if( SfxThemeIsDark() == FALSE )
		return;
	if( ::GetDlgCtrlID( target ) == SDC_CONFIGVIEWEDIT )
		return;
	if( ::GetPropW( target, SFX_DARK_SCROLL_PROP ) != NULL )
		return;
	if( SfxDarkScrollClassSupported( target ) == FALSE )
		return;
	// Prefer the native Windows scrollbar: with DarkMode_Explorer it is already
	// dark in dark theme and follows the system theme in light mode. The old
	// owner-drawn overlay was invisible until hovered, then widened and covered
	// the edit's right border.
	static BOOL s_fNativeScrollbar = TRUE;
	if( s_fNativeScrollbar != FALSE )
	{
		SfxThemeApplyToWindow( target );
		return;
	}
	LONG_PTR lStyle = ::GetWindowLongPtrW( target, GWL_STYLE );
	BOOL hadV = ( lStyle & WS_VSCROLL ) != 0 ? TRUE : FALSE;
	BOOL hadH = ( lStyle & WS_HSCROLL ) != 0 ? TRUE : FALSE;
	if( hadV == FALSE && hadH == FALSE )
		return;
	HWND parent = ::GetParent( target );
	if( parent == NULL )
		return;
	RECT wr, cr;
	::GetWindowRect( target, &wr );
	::GetClientRect( target, &cr );
	POINT tl = { cr.left, cr.top };
	POINT br = { cr.right, cr.bottom };
	::ClientToScreen( target, &tl );
	::ClientToScreen( target, &br );
	int barV = ::GetSystemMetrics( SM_CXVSCROLL );
	int barH = ::GetSystemMetrics( SM_CYHSCROLL );
	if( barV < 1 ) barV = 17;
	if( barH < 1 ) barH = 17;
	int left = tl.x - wr.left;
	int top = tl.y - wr.top;
	int right = ( wr.right - br.x ) - ( hadV != FALSE ? barV : 0 );
	int bottom = ( wr.bottom - br.y ) - ( hadH != FALSE ? barH : 0 );
	if( left < 0 ) left = 0;
	if( top < 0 ) top = 0;
	if( right < 0 ) right = 0;
	if( bottom < 0 ) bottom = 0;
	// Keep WS_VSCROLL/WS_HSCROLL on the target: the native scrollbar band is
	// the layout placeholder that keeps wrapped text away from the overlay,
	// and the edit/list control exposes a valid scroll range only while that
	// style is present. The owner-drawn bar covers the light native band.
	SfxDarkScrollSet * set = new SfxDarkScrollSet;
	if( set == NULL )
		return;
	::ZeroMemory( set, sizeof( *set ) );
	set->target = target;
	set->parent = parent;
	set->left = left;
	set->top = top;
	set->right = right;
	set->bottom = bottom;
	set->barV = barV;
	set->barH = barH;
	set->hadV = hadV;
	set->hadH = hadH;
	if( hadV != FALSE )
		set->v = SfxConfigScrollCreate( parent, target, SB_VERT );
	if( hadH != FALSE )
		set->h = SfxConfigScrollCreate( parent, target, SB_HORZ );
	if( set->v == NULL && set->h == NULL )
	{
		delete set;
		return;
	}
	::SetPropW( target, SFX_DARK_SCROLL_PROP, (HANDLE)set );
	set->oldProc = (WNDPROC)::SetWindowLongPtrW( target, GWLP_WNDPROC, (LONG_PTR)SfxDarkScrollTargetProc );
	SfxDarkScrollPlace( set );
}

static void SfxDarkScrollRefresh( HWND hwndDlg )
{
	if( hwndDlg == NULL || ::IsWindow( hwndDlg ) == FALSE || SfxThemeIsDark() == FALSE )
		return;
	HWND child = ::GetWindow( hwndDlg, GW_CHILD );
	while( child != NULL )
	{
		HWND next = ::GetWindow( child, GW_HWNDNEXT );
		LONG_PTR style = ::GetWindowLongPtrW( child, GWL_STYLE );
		if( ( style & ( WS_VSCROLL | WS_HSCROLL ) ) != 0 )
			SfxDarkScrollAttach( child );
		child = next;
	}
}

static BOOL SfxCtrlHasTextOverflow( HWND hCtrl )
{
	char szClass[64];
	szClass[0] = '\0';
	if( ::GetClassNameA( hCtrl, szClass, 64 ) == 0 )
		return FALSE;
	RECT rcClient;
	if( ::GetClientRect( hCtrl, &rcClient ) == FALSE )
		return FALSE;
	int nClientH = rcClient.bottom - rcClient.top;
	if( nClientH <= 0 )
		return FALSE;
	if( lstrcmpiA( szClass, "ListBox" ) == 0 )
	{
		int nCount = (int)::SendMessageW( hCtrl, LB_GETCOUNT, 0, 0 );
		if( nCount <= 0 )
			return FALSE;
		int nItemH = (int)::SendMessageW( hCtrl, LB_GETITEMHEIGHT, 0, 0 );
		if( nItemH <= 0 )
			return FALSE;
		return ( (LONGLONG)nCount * (LONGLONG)nItemH > (LONGLONG)nClientH + 1 ) ? TRUE : FALSE;
	}
	char szLower[64];
	lstrcpynA( szLower, szClass, 64 );
	CharLowerBuffA( szLower, lstrlenA( szLower ) );
	if( lstrcmpiA( szClass, "Edit" ) != 0 && strstr( szLower, "richedit" ) == NULL )
		return FALSE;
	if( lstrcmpiA( szClass, "Edit" ) == 0 )
	{
		LONG_PTR lStyle = ::GetWindowLongPtrW( hCtrl, GWL_STYLE );
		if( ( lStyle & ES_MULTILINE ) == 0 )
			return FALSE;
	}
	int nLines = (int)::SendMessageW( hCtrl, EM_GETLINECOUNT, 0, 0 );
	if( nLines <= 0 )
		return FALSE;
	int nLineH = 0;
	HDC hdc = ::GetDC( hCtrl );
	if( hdc != NULL )
	{
		HFONT hFont = (HFONT)::SendMessageW( hCtrl, WM_GETFONT, 0, 0 );
		HGDIOBJ hOld = ( hFont != NULL ) ? ::SelectObject( hdc, hFont ) : NULL;
		TEXTMETRICW tm;
		if( ::GetTextMetricsW( hdc, &tm ) != FALSE )
			nLineH = (int)tm.tmHeight + (int)tm.tmExternalLeading;
		if( hOld != NULL )
			::SelectObject( hdc, hOld );
		::ReleaseDC( hCtrl, hdc );
	}
	if( nLineH <= 0 )
		nLineH = 16;
	return ( (LONGLONG)nLines * (LONGLONG)nLineH > (LONGLONG)nClientH + nLineH / 2 ) ? TRUE : FALSE;
}

static void SfxDarkScrollSetNeedV( SfxDarkScrollSet * set, BOOL fNeed )
{
	if( set == NULL || set->hadV == FALSE || set->v == NULL || ::IsWindow( set->v ) == FALSE )
		return;
	::ShowWindow( set->v, fNeed != FALSE ? SW_SHOW : SW_HIDE );
	SfxDarkScrollPlace( set );
}

static void SfxWizardSyncScrollBars( HWND hwndDlg )
{
	if( hwndDlg == NULL || ::IsWindow( hwndDlg ) == FALSE )
		return;
	if( SfxThemeIsDark() != FALSE )
		SfxDarkScrollRefresh( hwndDlg );
	HWND child = ::GetWindow( hwndDlg, GW_CHILD );
	while( child != NULL )
	{
		HWND next = ::GetWindow( child, GW_HWNDNEXT );
		if( SfxDarkScrollClassSupported( child ) != FALSE )
		{
			SfxDarkScrollSet * set = (SfxDarkScrollSet *)::GetPropW( child, SFX_DARK_SCROLL_PROP );
			LONG_PTR style = ::GetWindowLongPtrW( child, GWL_STYLE );
			BOOL fHadV = ( ( set != NULL && set->hadV != FALSE ) || ( style & WS_VSCROLL ) != 0 ) ? TRUE : FALSE;
			if( fHadV != FALSE )
			{
				BOOL fNeed = ( SfxCtrlShownByStyle( child ) != FALSE &&
						SfxCtrlHasTextOverflow( child ) != FALSE ) ? TRUE : FALSE;
				if( set != NULL )
					SfxDarkScrollSetNeedV( set, fNeed );
				else
					::ShowScrollBar( child, SB_VERT, fNeed );
			}
		}
		child = next;
	}
}

LRESULT CALLBACK CSfxDialog_ConfigView::EditSubclassProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	CSfxDialog_ConfigView * pThis = (CSfxDialog_ConfigView *)::GetWindowLongPtrW( hwnd, GWLP_USERDATA );
	WNDPROC oldProc = ( pThis != NULL ) ? pThis->m_pOldEditProc : NULL;
	LRESULT lr = ( oldProc != NULL ) ? ::CallWindowProcW( oldProc, hwnd, uMsg, wParam, lParam )
									 : ::DefWindowProcW( hwnd, uMsg, wParam, lParam );
	if( pThis != NULL )
	{
		switch( uMsg )
		{
		case WM_VSCROLL:
		case WM_HSCROLL:
		case WM_MOUSEWHEEL:
		case WM_KEYDOWN:
		case WM_CHAR:
		case WM_LBUTTONDOWN:
		case WM_LBUTTONUP:
		case WM_SETTEXT:
		case WM_SIZE:
			if( pThis->m_hScrollV != NULL )
				::InvalidateRect( pThis->m_hScrollV, NULL, FALSE );
			if( pThis->m_hScrollH != NULL )
				::InvalidateRect( pThis->m_hScrollH, NULL, FALSE );
			break;
		}
	}
	return lr;
}

/*--------------------------------------------------------------------------*/
// CSfxDialog_ConfigView: resizable read-only window with the SFX configuration (-sfxconfig)
/*--------------------------------------------------------------------------*/
static int s_nCfgResizeEdge = 0;
static BOOL s_fCfgMoving = FALSE;
static POINT s_ptCfgDragStart = { 0, 0 };
static RECT s_rcCfgDragStart = { 0, 0, 0, 0 };

static BOOL SfxCfgIsResizeHit( int ht )
{
	return ( ht == HTLEFT || ht == HTRIGHT || ht == HTTOP || ht == HTTOPLEFT ||
			ht == HTTOPRIGHT || ht == HTBOTTOM || ht == HTBOTTOMLEFT || ht == HTBOTTOMRIGHT ) ? TRUE : FALSE;
}

INT_PTR CSfxDialog_ConfigView::ShowConfig( LPCWSTR lpwszCaption, const CSfxStringU &strText )
{
	m_strCaption = ( lpwszCaption != NULL ) ? lpwszCaption : L"";
	ReplaceVariablesEx( m_strCaption );
	m_strText.Empty();
	for( int i = 0; i < (int)strText.Len(); i++ )
	{
		WCHAR c = strText[i];
		if( c == L'\r' )
		{
			m_strText += L'\r';
			if( i + 1 < (int)strText.Len() && strText[i+1] == L'\n' )
			{
				m_strText += L'\n';
				i++;
			}
			else
				m_strText += L'\n';
		}
		else if( c == L'\n' )
			m_strText += L"\r\n";
		else
			m_strText += c;
	}
	m_uType = SD_OK;
	m_lpwszCaption = m_strCaption;
	m_lpwszText = L"";
	return ShowImpl( NULL );
}

BOOL CSfxDialog_ConfigView::OnInitDialog()
{
	s_nCfgResizeEdge = 0;
	s_fCfgMoving = FALSE;
	LONG_PTR style = ::GetWindowLongPtrW( GetHwnd(), GWL_STYLE );
	style &= ~(LONG_PTR)DS_MODALFRAME;
	style |= WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX;
	::SetWindowLongPtrW( GetHwnd(), GWL_STYLE, style );
	CSfxDialog::OnInitDialog();
	ShowControl( SDC_ICON, FALSE );
	ShowControl( SDC_TEXT, FALSE );
	ShowControl( SDC_BUTTON1, FALSE );
	::SetWindowPos( GetHwnd(), NULL, 0, 0, 0, 0,
			SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED );

	int nDpi = m_nDpi > 0 ? m_nDpi : 96;
	LOGFONTW lf;
	::ZeroMemory( &lf, sizeof(lf) );
	if( m_hFont != NULL )
		::GetObjectW( m_hFont, sizeof(lf), &lf );
	lf.lfHeight = -::MulDiv( 13, nDpi, 96 );
	lf.lfWidth = 0;
	lf.lfWeight = FW_NORMAL;
	lf.lfItalic = FALSE;
	lf.lfUnderline = FALSE;
	lf.lfStrikeOut = FALSE;
	lf.lfCharSet = DEFAULT_CHARSET;
	lf.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
	lstrcpynW( lf.lfFaceName, L"Consolas", LF_FACESIZE );
	m_hEditFont = ::CreateFontIndirectW( &lf );

	m_hEdit = ::CreateWindowExW( WS_EX_CLIENTEDGE, L"EDIT", L"",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL |
			ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL,
			0, 0, 100, 100, GetHwnd(), (HMENU)(INT_PTR)SDC_CONFIGVIEWEDIT,
			::GetModuleHandleW( NULL ), NULL );
	if( m_hEdit != NULL )
	{
		HFONT hFont = ( m_hEditFont != NULL ) ? m_hEditFont : m_hFont;
		if( hFont != NULL )
			::SendMessageW( m_hEdit, WM_SETFONT, (WPARAM)hFont, TRUE );
		::SendMessageW( m_hEdit, EM_SETLIMITTEXT, 0, 0 );
		::SetWindowTextW( m_hEdit, (LPCWSTR)m_strText );
		::SendMessageW( m_hEdit, EM_SETSEL, 0, 0 );
		SfxThemeApplyToWindow( m_hEdit );
		if( SfxThemeIsDark() != FALSE )
		{
			m_hScrollV = SfxConfigScrollCreate( GetHwnd(), m_hEdit, SB_VERT );
			m_hScrollH = SfxConfigScrollCreate( GetHwnd(), m_hEdit, SB_HORZ );
		}
		m_pOldEditProc = (WNDPROC)::SetWindowLongPtrW( m_hEdit, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc );
		::SetWindowLongPtrW( m_hEdit, GWLP_USERDATA, (LONG_PTR)this );
	}
	LayoutControls();
	::InvalidateRect( GetHwnd(), NULL, FALSE );
	return FALSE;
}

void CSfxDialog_ConfigView::OnDestroy()
{
	if( m_hEdit != NULL && ::IsWindow( m_hEdit ) != FALSE && m_pOldEditProc != NULL )
		::SetWindowLongPtrW( m_hEdit, GWLP_WNDPROC, (LONG_PTR)m_pOldEditProc );
	m_pOldEditProc = NULL;
	if( m_hEditFont != NULL )
	{
		::DeleteObject( m_hEditFont );
		m_hEditFont = NULL;
	}
	m_hEdit = NULL;
	m_hScrollV = NULL;
	m_hScrollH = NULL;
	CSfxDialog::OnDestroy();
}

void CSfxDialog_ConfigView::CalculateDialogSize()
{
	int nDpi = m_nDpi > 0 ? m_nDpi : 96;
	RECT rcWork;
	::SystemParametersInfo( SPI_GETWORKAREA, 0, &rcWork, 0 );
	int nW = ::MulDiv( 760, nDpi, 96 );
	int nH = ::MulDiv( 520, nDpi, 96 );
	int nMaxW = ( rcWork.right - rcWork.left ) - ::MulDiv( 80, nDpi, 96 );
	int nMaxH = ( rcWork.bottom - rcWork.top ) - ::MulDiv( 80, nDpi, 96 );
	if( nMaxW > 0 && nW > nMaxW ) nW = nMaxW;
	if( nMaxH > 0 && nH > nMaxH ) nH = nMaxH;
	if( nW < 280 ) nW = 280;
	if( nH < 200 ) nH = 200;
	m_dlgSize.cx = nW;
	m_dlgSize.cy = nH;
	m_rcText.left = m_rcText.top = m_rcText.right = m_rcText.bottom = 0;
}

void CSfxDialog_ConfigView::ResizeAndPosition()
{
	CSfxDialog::ResizeAndPosition();
	LayoutControls();
}

void CSfxDialog_ConfigView::LayoutControls()
{
	if( m_hWnd == NULL || ::IsWindow( m_hWnd ) == FALSE )
		return;
	RECT rcClient;
	GetClientRect( &rcClient );
	int nDpi = m_nDpi > 0 ? m_nDpi : 96;
	int pad = ::MulDiv( 12, nDpi, 96 );
	int nBtnTop = rcClient.bottom - pad;
	HWND hBtn = GetDlgItem( SDC_BUTTON1 );
	if( hBtn != NULL && ::IsWindow( hBtn ) != FALSE && ::IsWindowVisible( hBtn ) != FALSE )
	{
		RECT rb;
		GetDlgItemRect( SDC_BUTTON1, &rb );
		int bw = rb.right - rb.left;
		int bh = rb.bottom - rb.top;
		int minW = ::MulDiv( 84, nDpi, 96 );
		int minH = ::MulDiv( 28, nDpi, 96 );
		if( bw < minW ) bw = minW;
		if( bh < minH ) bh = minH;
		int bx = rcClient.right - pad - bw;
		int by = rcClient.bottom - pad - bh;
		if( bx < pad ) bx = pad;
		if( by < pad ) by = pad;
		SetDlgItemPos( SDC_BUTTON1, bx, by, bw, bh, 0 );
		nBtnTop = by;
	}
	if( m_hEdit != NULL && ::IsWindow( m_hEdit ) != FALSE )
	{
		int ex = pad;
		int ey = pad;
		int ew = rcClient.right - 2 * pad;
		int eh = nBtnTop - pad - ey;
		if( ew < 60 ) ew = 60;
		if( eh < 40 ) eh = 40;
		::MoveWindow( m_hEdit, ex, ey, ew, eh, TRUE );
		if( SfxThemeIsDark() != FALSE && m_hScrollV != NULL && m_hScrollH != NULL )
		{
			RECT wr, cr;
			::GetWindowRect( m_hEdit, &wr );
			::GetClientRect( m_hEdit, &cr );
			POINT tl = { cr.left, cr.top };
			POINT br = { cr.right, cr.bottom };
			::ClientToScreen( m_hEdit, &tl );
			::ClientToScreen( m_hEdit, &br );
			int winW = wr.right - wr.left;
			int winH = wr.bottom - wr.top;
			int leftBorder = tl.x - wr.left;
			int topBorder = tl.y - wr.top;
			int rightBar = wr.right - br.x;
			int bottomBar = wr.bottom - br.y;
			int vw = rightBar - leftBorder;
			int vh = bottomBar - topBorder;
			POINT pts[ 2 ] = { { wr.left, wr.top }, { wr.right, wr.bottom } };
			::MapWindowPoints( NULL, GetHwnd(), pts, 2 );
			if( vw > 0 )
			{
				int hgt = winH - topBorder - bottomBar;
				if( hgt < 1 ) hgt = 1;
				::SetWindowPos( m_hScrollV, HWND_TOP, pts[ 0 ].x + winW - rightBar, pts[ 0 ].y + topBorder,
						vw, hgt, SWP_NOACTIVATE );
			}
			if( vh > 0 )
			{
				int wid = winW - leftBorder - rightBar;
				if( wid < 1 ) wid = 1;
				::SetWindowPos( m_hScrollH, HWND_TOP, pts[ 0 ].x + leftBorder, pts[ 0 ].y + winH - bottomBar,
						wid, vh, SWP_NOACTIVATE );
			}
		}
	}
}

INT_PTR CSfxDialog_ConfigView::DialogProc( UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	switch( uMsg )
	{
	case WM_NCLBUTTONDOWN:
		if( wParam == HTMAXBUTTON )
		{
			::ShowWindow( GetHwnd(), (::IsZoomed( GetHwnd() ) != FALSE) ? SW_RESTORE : SW_MAXIMIZE );
			return 0;
		}
		if( wParam == HTMINBUTTON )
		{
			::ShowWindow( GetHwnd(), SW_MINIMIZE );
			return 0;
		}
		if( wParam == HTCLOSE )
		{
			::PostMessageW( GetHwnd(), WM_CLOSE, 0, 0 );
			return 0;
		}
		if( wParam == HTCAPTION )
		{
			::GetCursorPos( &s_ptCfgDragStart );
			::GetWindowRect( GetHwnd(), &s_rcCfgDragStart );
			s_fCfgMoving = TRUE;
			s_nCfgResizeEdge = 0;
			::SetCapture( GetHwnd() );
			return 0;
		}
		if( SfxCfgIsResizeHit( (int)wParam ) != FALSE )
		{
			::GetCursorPos( &s_ptCfgDragStart );
			::GetWindowRect( GetHwnd(), &s_rcCfgDragStart );
			s_nCfgResizeEdge = (int)wParam;
			s_fCfgMoving = FALSE;
			::SetCapture( GetHwnd() );
			return 0;
		}
		return ::DefWindowProcW( GetHwnd(), uMsg, wParam, lParam );
	case WM_NCLBUTTONDBLCLK:
		if( wParam == HTCAPTION )
		{
			s_fCfgMoving = FALSE;
			s_nCfgResizeEdge = 0;
			::ReleaseCapture();
			::ShowWindow( GetHwnd(), (::IsZoomed( GetHwnd() ) != FALSE) ? SW_RESTORE : SW_MAXIMIZE );
			return 0;
		}
		return ::DefWindowProcW( GetHwnd(), uMsg, wParam, lParam );
	case WM_MOUSEMOVE:
	case WM_NCMOUSEMOVE:
		if( s_nCfgResizeEdge != 0 || s_fCfgMoving != FALSE )
		{
			POINT pt;
			::GetCursorPos( &pt );
			const int dx = pt.x - s_ptCfgDragStart.x;
			const int dy = pt.y - s_ptCfgDragStart.y;
			if( s_fCfgMoving != FALSE )
			{
				::SetWindowPos( GetHwnd(), NULL, s_rcCfgDragStart.left + dx, s_rcCfgDragStart.top + dy,
						0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE );
			}
			else
			{
				RECT r = s_rcCfgDragStart;
				int nDpi = m_nDpi > 0 ? m_nDpi : 96;
				const int minW = ::MulDiv( 380, nDpi, 96 );
				const int minH = ::MulDiv( 240, nDpi, 96 );
				const int edge = s_nCfgResizeEdge;
				if( edge == HTLEFT || edge == HTTOPLEFT || edge == HTBOTTOMLEFT )
				{
					int nl = s_rcCfgDragStart.left + dx;
					if( nl > s_rcCfgDragStart.right - minW ) nl = s_rcCfgDragStart.right - minW;
					r.left = nl;
				}
				if( edge == HTRIGHT || edge == HTTOPRIGHT || edge == HTBOTTOMRIGHT )
				{
					int nr = s_rcCfgDragStart.right + dx;
					if( nr < s_rcCfgDragStart.left + minW ) nr = s_rcCfgDragStart.left + minW;
					r.right = nr;
				}
				if( edge == HTTOP || edge == HTTOPLEFT || edge == HTTOPRIGHT )
				{
					int nt = s_rcCfgDragStart.top + dy;
					if( nt > s_rcCfgDragStart.bottom - minH ) nt = s_rcCfgDragStart.bottom - minH;
					r.top = nt;
				}
				if( edge == HTBOTTOM || edge == HTBOTTOMLEFT || edge == HTBOTTOMRIGHT )
				{
					int nb = s_rcCfgDragStart.bottom + dy;
					if( nb < s_rcCfgDragStart.top + minH ) nb = s_rcCfgDragStart.top + minH;
					r.bottom = nb;
				}
				::SetWindowPos( GetHwnd(), NULL, r.left, r.top, r.right - r.left, r.bottom - r.top,
						SWP_NOZORDER | SWP_NOACTIVATE );
			}
			return 0;
		}
		break;
	case WM_LBUTTONUP:
	case WM_NCLBUTTONUP:
		if( s_nCfgResizeEdge != 0 || s_fCfgMoving != FALSE )
		{
			s_nCfgResizeEdge = 0;
			s_fCfgMoving = FALSE;
			::ReleaseCapture();
			return 0;
		}
		break;
	case WM_CAPTURECHANGED:
		s_nCfgResizeEdge = 0;
		s_fCfgMoving = FALSE;
		break;
	case WM_NCRBUTTONDOWN:
	case WM_NCRBUTTONUP:
	case WM_NCRBUTTONDBLCLK:
	case WM_SYSCOMMAND:
		return ::DefWindowProcW( GetHwnd(), uMsg, wParam, lParam );
	case WM_SIZE:
		if( wParam != SIZE_MINIMIZED )
			LayoutControls();
		return 0;
	case WM_GETMINMAXINFO:
		{
			LPMINMAXINFO p = (LPMINMAXINFO)lParam;
			if( p != NULL )
			{
				int nDpi = m_nDpi > 0 ? m_nDpi : 96;
				p->ptMinTrackSize.x = ::MulDiv( 380, nDpi, 96 );
				p->ptMinTrackSize.y = ::MulDiv( 240, nDpi, 96 );
			}
		}
		return 0;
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
		{
			HANDLE hThread = ::CreateThread( NULL, 0, (LPTHREAD_START_ROUTINE)CSfxDialog_SfxApiPrepare::ShowThread, this, 0, NULL );
			if( hThread != NULL )
				::CloseHandle( hThread );
		}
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
