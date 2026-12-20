/*---------------------------------------------------------------------------*/
/* File:        SfxTest.cpp                                                  */
/* Created:     Sun, 25 Feb 2007 09:13:00 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Last update: Sat, 02 Apr 2016 04:54:06 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Revision:    3324                                                         */
/*---------------------------------------------------------------------------*/
/* Revision:    1197                                                         */
/* Updated:     Sun, 06 Jun 2010 09:05:47 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Add one more test for warning dialog                         */
/*---------------------------------------------------------------------------*/
/* Revision:    1122                                                         */
/* Updated:     Mon, 22 Mar 2010 11:32:53 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: New file stamp.                                              */
/*---------------------------------------------------------------------------*/
#include "stdafx.h"

#ifdef _SFX_USE_TEST

#include "7ZSfxModInt.h"
#ifdef SFX_CRYPTO
	#include "ExtractEngine.h"
#endif // SFX_CRYPTO

CSfxStringU	TSD_Flags;
DWORD		TSD_ExtractTimeout = 0;
int			nTestModeType = 0;
BOOL		TSD_AutoClose = FALSE;

static CSfxStringU	s_strTestReport;
static CSfxStringU	s_strTestReportCases;
static CSfxStringU	s_strTestReportPath;
static BOOL			s_fTestReportEnabled = FALSE;
static BOOL			s_fTestReportFirstWindow = TRUE;
static BOOL			s_fTestReportFirstCase = TRUE;

static void SfxTestReportEscape( CSfxStringU & out, LPCWSTR lpwszText )
{
	if( lpwszText == NULL )
		return;
	for( const WCHAR * p = lpwszText; *p != L'\0'; p++ )
	{
		WCHAR c = *p;
		if( c == L'\"' || c == L'\\' )
		{
			out += L'\\';
			out += c;
		}
		else if( c == L'\r' )
			out += L"\\r";
		else if( c == L'\n' )
			out += L"\\n";
		else if( c == L'\t' )
			out += L"\\t";
		else if( c >= 0x20 )
			out += c;
	}
}

void SfxTestSetReportPath( LPCWSTR lpwszPath )
{
	s_strTestReportPath = ( lpwszPath != NULL ) ? lpwszPath : L"";
	s_fTestReportEnabled = TRUE;
}

void SfxTestReportBegin( LPCWSTR lpwszMode )
{
	s_strTestReport.Empty();
	s_strTestReportCases.Empty();
	s_fTestReportFirstWindow = TRUE;
	s_fTestReportFirstCase = TRUE;
	if( s_fTestReportEnabled == FALSE )
		return;
	s_strTestReport += L"{\r\n  \"tool\": \"7zSFX\",\r\n  \"mode\": \"";
	SfxTestReportEscape( s_strTestReport, lpwszMode );
	s_strTestReport += L"\",\r\n  \"windows\": [";
}

void SfxTestReportWindow( LPCWSTR lpwszName, BOOL fShown, LPCWSTR lpwszResult )
{
	if( s_fTestReportEnabled == FALSE )
		return;
	if( s_fTestReportFirstWindow == FALSE )
		s_strTestReport += L",";
	s_fTestReportFirstWindow = FALSE;
	s_strTestReport += L"\r\n    {\"name\": \"";
	SfxTestReportEscape( s_strTestReport, lpwszName );
	s_strTestReport += L"\", \"shown\": ";
	s_strTestReport += ( fShown != FALSE ) ? L"true" : L"false";
	s_strTestReport += L", \"result\": \"";
	SfxTestReportEscape( s_strTestReport, lpwszResult );
	s_strTestReport += L"\"}";
}

void SfxTestReportCase( LPCWSTR lpwszName, BOOL fOk )
{
	if( s_fTestReportEnabled == FALSE )
		return;
	if( s_fTestReportFirstCase == FALSE )
		s_strTestReportCases += L",";
	s_fTestReportFirstCase = FALSE;
	s_strTestReportCases += L"\r\n    {\"name\": \"";
	SfxTestReportEscape( s_strTestReportCases, lpwszName );
	s_strTestReportCases += L"\", \"ok\": ";
	s_strTestReportCases += ( fOk != FALSE ) ? L"true" : L"false";
	s_strTestReportCases += L"}";
}

void SfxTestReportFinish( int nExitCode )
{
	if( s_fTestReportEnabled == FALSE )
		return;
	s_strTestReport += L"\r\n  ],\r\n  \"cases\": [";
	s_strTestReport += s_strTestReportCases;
	s_strTestReport += L"\r\n  ],\r\n  \"exitCode\": ";
	WCHAR wszNum[32];
	wsprintfW( wszNum, L"%d", nExitCode );
	s_strTestReport += wszNum;
	s_strTestReport += L"\r\n}\r\n";

	CSfxStringA utf8 = SfxUnicodeStringToMultiByte( s_strTestReport, CP_UTF8 );
	if( s_strTestReportPath.IsEmpty() != false || s_strTestReportPath == L"-" )
	{
		HANDLE hOut = ::GetStdHandle( STD_OUTPUT_HANDLE );
		if( hOut != NULL && hOut != INVALID_HANDLE_VALUE )
		{
			DWORD wrote = 0;
			::WriteFile( hOut, (LPCVOID)(LPCSTR)utf8, utf8.Len(), &wrote, NULL );
			const char crlf[2] = { '\r', '\n' };
			::WriteFile( hOut, crlf, 2, &wrote, NULL );
		}
		return;
	}
	HANDLE h = ::CreateFileW( s_strTestReportPath, GENERIC_WRITE, FILE_SHARE_READ, NULL,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return;
	const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
	DWORD wrote = 0;
	::WriteFile( h, bom, 3, &wrote, NULL );
	::WriteFile( h, (LPCVOID)(LPCSTR)utf8, utf8.Len(), &wrote, NULL );
	::CloseHandle( h );
}

static LPCWSTR ConfigValueOrLang( LPCWSTR lpwszKey, UINT nLangId )
{
	LPCWSTR lpwszValue = GetTextConfigValue( lpwszKey );
	if( lpwszValue == NULL || lpwszValue[0] == L'\0' )
		lpwszValue = GetLanguageString( nLangId );
	return lpwszValue;
}

// Visual test of the windows the project actually shows at startup,
// according to its configuration (in the same order as WinMain2).
static void TestSfxConfiguredWindows()
{
	LPCWSTR lpwszValue;

	// Language page (ShowLanguage=1)
	BOOL fShow = ( (lpwszValue = GetTextConfigValue( CFG_SHOWLANGUAGE )) != NULL && lpwszValue[0] == L'1' &&
			gSfxArchive.GetAssumeYes() == false && g_fSfxLangForced == false ) ? TRUE : FALSE;
	if( fShow != FALSE )
	{
		SfxLanguageDialog(
			ConfigValueOrLang( CFG_LANGUAGETITLE, STR_LANGUAGE_TITLE ),
			ConfigValueOrLang( CFG_LANGUAGETEXT, STR_LANGUAGE_TEXT ) );
	}
	SfxTestReportWindow( L"Language", fShow, fShow != FALSE ? L"shown" : L"skipped" );
	// BeginPrompt
	fShow = ( (lpwszValue = GetTextConfigValue( CFG_BEGINPROMPT )) != NULL && lpwszValue[0] != L'\0' &&
			gSfxArchive.GetAssumeYes() == false ) ? TRUE : FALSE;
	if( fShow != FALSE )
		SfxBeginPrompt( lpwszTitle, lpwszValue );
	SfxTestReportWindow( L"BeginPrompt", fShow, fShow != FALSE ? L"shown" : L"skipped" );
	// License
	fShow = ( (lpwszValue = GetTextConfigValue( CFG_LICENSETEXT )) != NULL && lpwszValue[0] != L'\0' &&
			gSfxArchive.GetAssumeYes() == false ) ? TRUE : FALSE;
	if( fShow != FALSE )
		SfxLicenseDialog( lpwszValue );
	SfxTestReportWindow( L"License", fShow, fShow != FALSE ? L"shown" : L"skipped" );
#ifdef SFX_CRYPTO
	// Password prompt
	fShow = ( gSfxArchive.GetAssumeYes() == false &&
			( GetTextConfigValue( CFG_PASSWORD_TITLE ) != NULL ||
			  GetTextConfigValue( CFG_PASSWORD_TEXT ) != NULL ||
			  GetTextConfigValue( CFG_PASSWORD_WRONG_TEXT ) != NULL ||
			  ( CSfxArchive::CPassword::IsDefined() == false && gSfxArchive.IsEncrypted() != false ) ) ) ? TRUE : FALSE;
	if( fShow != FALSE )
		CSfxArchive::CPassword::ShowDialog();
	SfxTestReportWindow( L"Password", fShow, fShow != FALSE ? L"shown" : L"skipped" );
#endif // SFX_CRYPTO
#ifdef _SFX_USE_EXTRACT_MASK
	SfxComponentsLoad();
#endif // _SFX_USE_EXTRACT_MASK
	// Components page (ShowComponents=1)
	fShow = ( (lpwszValue = GetTextConfigValue( CFG_SHOWCOMPONENTS )) != NULL && lpwszValue[0] == L'1' &&
			gSfxArchive.GetAssumeYes() == false ) ? TRUE : FALSE;
	if( fShow != FALSE )
	{
		SfxComponentsDialog(
			ConfigValueOrLang( CFG_COMPONENTSTITLE, STR_COMPONENTS_TITLE ),
			ConfigValueOrLang( CFG_COMPONENTSTEXT, STR_COMPONENTS_TEXT ) );
	}
	SfxTestReportWindow( L"Components", fShow, fShow != FALSE ? L"shown" : L"skipped" );
	// Contents page (ShowContents=1)
	fShow = ( (lpwszValue = GetTextConfigValue( CFG_SHOWCONTENTS )) != NULL && lpwszValue[0] == L'1' &&
			gSfxArchive.GetAssumeYes() == false ) ? TRUE : FALSE;
	if( fShow != FALSE )
		SfxContentsDialog();
	SfxTestReportWindow( L"Contents", fShow, fShow != FALSE ? L"shown" : L"skipped" );
	// Destination folder page (ExtractPath)
	fShow = ( gSfxArchive.GetAssumeYes() == false && gSfxArchive.GetAutoInstall() == false &&
			(GUIFlags&(GUIFLAGS_EXTRACT_PATH1|GUIFLAGS_EXTRACT_PATH2)) == GUIFLAGS_EXTRACT_PATH2 ) ? TRUE : FALSE;
	if( fShow != FALSE )
		SfxExtractPathDialog( lpwszExtractPathTitle, lpwszExtractPathText );
	SfxTestReportWindow( L"ExtractPath", fShow, fShow != FALSE ? L"shown" : L"skipped" );
	// Start Menu page (ShowStartMenu=1)
	fShow = ( (lpwszValue = GetTextConfigValue( CFG_SHOWSTARTMENU )) != NULL && lpwszValue[0] == L'1' &&
			gSfxArchive.GetAssumeYes() == false && gSfxArchive.GetAutoInstall() == false ) ? TRUE : FALSE;
	if( fShow != FALSE )
	{
		SfxStartMenuDialog(
			ConfigValueOrLang( CFG_STARTMENUTITLE, STR_STARTMENU_TITLE ),
			ConfigValueOrLang( CFG_STARTMENUTEXT, STR_STARTMENU_TEXT ) );
	}
	SfxTestReportWindow( L"StartMenu", fShow, fShow != FALSE ? L"shown" : L"skipped" );
	// Extraction progress window
	fShow = ( GUIMode != GUIMODE_HIDDEN ) ? TRUE : FALSE;
	if( fShow != FALSE )
		ExtractDialog();
	SfxTestReportWindow( L"Extract", fShow, fShow != FALSE ? L"shown" : L"skipped" );
	// FinishMessage
	fShow = ( (lpwszValue = GetTextConfigValue( CFG_FINISHMESSAGE )) != NULL && lpwszValue[0] != L'\0' &&
			FinishMessage != 0 ) ? TRUE : FALSE;
	if( fShow != FALSE )
	{
		if( FinishMessage < 0 )
			FinishMessage = 1;
		CSfxDialog_FinishMessage	fmDialog;
		fmDialog.Show( SD_OK|SD_ICONINFORMATION, lpwszTitle, lpwszValue );
	}
	SfxTestReportWindow( L"FinishMessage", fShow, fShow != FALSE ? L"shown" : L"skipped" );
}

int TestSfxDialogs()
{
	LPCWSTR	lpwszValue;
	LPCWSTR	lpwszFlags = TSD_Flags;
	int	nExitCode = ERRC_NONE;

	SfxTestReportBegin( L"dialogs" );
	while( *lpwszFlags != L'\0' )
	{
		int nExitBefore = nExitCode;
		switch( *lpwszFlags )
		{
		case TSD_CONFIGWINDOWS:
			TestSfxConfiguredWindows();
			break;
		case TSD_BEGINPROMPT:
		case TSD_BEGINPROMPT_FORCE:
			if( (lpwszValue = GetTextConfigValue( CFG_BEGINPROMPT )) == NULL &&
					*lpwszFlags == TSD_BEGINPROMPT_FORCE )
			{
				lpwszValue = CFG_BEGINPROMPT;
			}
			if( lpwszValue == NULL ) nExitCode = ERRC_SFXTEST;
			SfxBeginPrompt( lpwszTitle, lpwszValue );
			break;
		case TSD_CANCELPROMPT:
		case TSD_CANCELPROMPT_FORCE:
			if( (GUIFlags&GUIFLAGS_CONFIRM_CANCEL) != 0 || *lpwszFlags == TSD_CANCELPROMPT_FORCE )
			{
				CSfxDialog_CancelPrompt	cancelPrompt;
				cancelPrompt.IsCancel( NULL );
			}
			else
				nExitCode = ERRC_SFXTEST;
			break;
		case TSD_EXTRACTPATH:
		case TSD_EXTRACTPATH_FORCE:
			if( (GUIFlags&(GUIFLAGS_EXTRACT_PATH1|GUIFLAGS_EXTRACT_PATH2)) == GUIFLAGS_EXTRACT_PATH2 ||
					*lpwszFlags == TSD_EXTRACTPATH_FORCE )
			{
				SfxExtractPathDialog( lpwszExtractPathTitle, lpwszExtractPathText );
			}
			else
				nExitCode = ERRC_SFXTEST;
			break;
		case TSD_EXTRACT:
		case TSD_EXTRACT_FORCE:
			if( GUIMode != GUIMODE_HIDDEN || *lpwszFlags == TSD_EXTRACT_FORCE )
				ExtractDialog();
			else
				nExitCode = ERRC_SFXTEST;
			break;
		case TSD_ERROR:
		case TSD_ERROR_FORCE:
			if( (lpwszValue = GetTextConfigValue( CFG_ERRORTITLE )) != NULL ||
					*lpwszFlags == TSD_ERROR_FORCE )
			{
				SfxErrorDialog( FALSE, ERR_NO_SETUP_EXE );
			}
			else
				nExitCode = ERRC_SFXTEST;
			break;
		case TSD_FINISHMESSAGE:
		case TSD_FINISHMESSAGE_FORCE:
			if( (lpwszValue = GetTextConfigValue( CFG_FINISHMESSAGE)) == NULL &&
					*lpwszFlags == TSD_FINISHMESSAGE_FORCE )
			{
				lpwszValue = CFG_FINISHMESSAGE;
			}
			if( FinishMessage < 0 )
				FinishMessage = 1;
			if( FinishMessage > 0 || *lpwszFlags == TSD_FINISHMESSAGE_FORCE )
			{
				CSfxDialog_FinishMessage	fmDialog;
				fmDialog.Show( SD_OK|SD_ICONINFORMATION, lpwszTitle, lpwszValue );
			}
			else
				nExitCode = ERRC_SFXTEST;
			break;
		case TSD_HELPTEXT:
		case TSD_HELPTEXT_FORCE:
			if( (lpwszValue = GetTextConfigValue( CFG_HELP_TEXT )) == NULL &&
					*lpwszFlags == TSD_HELPTEXT_FORCE )
			{
				lpwszValue = GetLanguageString( STR_DEFAULT_HELP_TEXT );
			}
			if( lpwszValue == NULL )
				nExitCode = ERRC_SFXTEST;
			{
				CSfxDialog_HelpText	dlg;
				dlg.Show( SD_OK|SD_ICONINFORMATION, lpwszTitle, lpwszValue );
			}
			break;
#if defined(_SFX_USE_SFXAPI) || defined(_SFX_USE_COMPRESSED_CONFIG)
		case TSD_SFXAPI:
		case TSD_SFXAPI_FORCE:
			gSfxArchive.ShowPrepareDialog();
			do ::Sleep(100); while( gSfxArchive.IsPrepareDialog() != false );
			break;
#endif // defined(_SFX_USE_SFXAPI) || defined(_SFX_USE_COMPRESSED_CONFIG)
#ifdef _SFX_USE_WARNINGS
		case TSD_WARNING:
		case TSD_WARNING_FORCE:
			if( (lpwszValue = GetTextConfigValue( CFG_WARNINGTITLE)) != NULL ||
				*lpwszFlags == TSD_WARNING_FORCE )
			{
				ShowSfxWarningDialog( GetLanguageString(STR_DISK_FREE_SPACE) );
			}
			else
				nExitCode = ERRC_SFXTEST;
			break;
#endif // _SFX_USE_WARNINGS
#ifdef SFX_CRYPTO
		case TSD_PASSWORD:
		case TSD_PASSWORD_FORCE:
			CSfxArchive::CPassword::ShowDialog();
			break;
#endif // SFX_CRYPTO
		default:
			break;
		}
		if( *lpwszFlags != TSD_AUTOCLOSE )
		{
			if( *lpwszFlags == TSD_CONFIGWINDOWS )
				SfxTestReportCase( L"configured_windows", nExitCode == nExitBefore );
			else
			{
				WCHAR wszName[2] = { *lpwszFlags, L'\0' };
				SfxTestReportCase( wszName, nExitCode == nExitBefore );
			}
		}
		lpwszFlags++;
	}
	SfxTestReportFinish( nExitCode );
	return nExitCode;
}

int TestSfxDialogsToStdout()
{
	// TSD_BEGINPROMPT:
	if( GetTextConfigValue( CFG_BEGINPROMPT ) != NULL )
		WriteStdoutChar( TSD_BEGINPROMPT );
	// TSD_CANCELPROMPT:
	if( (GUIFlags&GUIFLAGS_CONFIRM_CANCEL) != 0 )
		WriteStdoutChar( TSD_CANCELPROMPT );
	// TSD_EXTRACTPATH:
	if( (GUIFlags&(GUIFLAGS_EXTRACT_PATH1|GUIFLAGS_EXTRACT_PATH2)) == GUIFLAGS_EXTRACT_PATH2 )
		WriteStdoutChar( TSD_EXTRACTPATH );
	// TSD_EXTRACT:
	if( GUIMode != GUIMODE_HIDDEN )
		WriteStdoutChar( TSD_EXTRACT );
	// TSD_ERROR:
	if( GetTextConfigValue( CFG_ERRORTITLE ) != NULL )
		WriteStdoutChar( TSD_ERROR );
	// TSD_FINISHMESSAGE:
	if( GetTextConfigValue( CFG_FINISHMESSAGE ) != NULL )
		WriteStdoutChar( TSD_FINISHMESSAGE );
	// TSD_HELPTEXT:
	if( GetTextConfigValue( CFG_HELP_TEXT ) != NULL )
		WriteStdoutChar( TSD_HELPTEXT );
#ifdef _SFX_USE_WARNINGS
	if( GetTextConfigValue( CFG_WARNINGTITLE) != NULL )
		WriteStdoutChar( TSD_WARNING );
#endif // _SFX_USE_WARNINGS
#ifdef SFX_CRYPTO
	if( GetTextConfigValue(CFG_PASSWORD_TITLE) != NULL || GetTextConfigValue(CFG_PASSWORD_TEXT) != NULL ||
			GetTextConfigValue(CFG_PASSWORD_WRONG_TEXT) != NULL )
		WriteStdoutChar( TSD_PASSWORD );
#endif // SFX_CRYPTO
	return ERRC_NONE;
}

#endif // _SFX_USE_TEST