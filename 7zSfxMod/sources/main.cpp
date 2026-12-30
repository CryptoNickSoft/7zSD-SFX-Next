/*---------------------------------------------------------------------------*/
/* File:        main.cpp                                                     */
/* Created:     Fri, 29 Jul 2005 03:23:00 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Last update: Sat, 02 Apr 2016 06:31:33 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Revision:    3901                                                         */
/*---------------------------------------------------------------------------*/
/* Revision:    1798                                                         */
/* Updated:		Wed, 30 Jun 2010 09:24:36 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Fix: extraction folder was not set as default				 */
/*				for external programs										 */
/*---------------------------------------------------------------------------*/
/* Revision:    1794                                                         */
/* Updated:     Sat, 26 Jun 2010 04:23:10 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Execution of external programs was rewritten to support		 */
/*				'wait all childs' of the executed process					 */
/*				new execution prefix 'waitall'								 */
/*---------------------------------------------------------------------------*/
/* Revision:    1774                                                         */
/* Updated:     Sun, 06 Jun 2010 08:51:48 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Add warning stuff											 */
/*				(WarningTitle, MiscFlags, -mf command line switch)			 */
/*---------------------------------------------------------------------------*/
/* Revision:    1698                                                         */
/* Updated:     Mon, 22 Mar 2010 11:26:58 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: New file stamp.                                              */
/*---------------------------------------------------------------------------*/
#include "stdafx.h"
#include "7zSfxModInt.h"
#include "ExtractEngine.h"
#include "archive.h"

void	DeleteSFX( CSfxStringU moduleName );

CSfxStringU SfxMultiByteToUnicodeString( const CSfxStringA &srcString, UINT codePage );
CSfxStringA SfxUnicodeStringToMultiByte( const CSfxStringU &srcString, UINT codePage );

const UInt64 kMaxCheckStartPosition = 1 << 21;  /* 2 MiB: larger icons/config shift the 7z signature deeper */

char kSignatureConfigStart[] = ",!@Install@!UTF-8!";
char kSignatureConfigEnd[] = ",!@InstallEnd@!";

bool gSfxForceWait = false;


LPCWSTR	lpwszErrorTitle;
#ifdef _SFX_USE_WARNINGS
	LPCWSTR		lpwszWarningTitle;
	CSfxStringU	strWarningTitle;
#endif // _SFX_USE_WARNINGS
LPCWSTR	lpwszTitle;
LPCWSTR lpwszExtractTitle;
LPCWSTR lpwszExtractPathTitle;
LPCWSTR lpwszExtractPathText;
LPCWSTR lpwszCancelPrompt;
LPCWSTR	lpwszCancelText;
LPCWSTR	lpwszExtractDialogText;
#ifdef SFX_CRYPTO
	LPCWSTR	lpwszPasswordTitle = NULL;
	LPCWSTR	lpwszPasswordText = NULL;
#endif // SFX_CRYPTO
#ifdef _SFX_USE_VOLUME_NAME_STYLE
	int nVolumeNameStyle=0;
#endif // _SFX_USE_VOLUME_NAME_STYLE

int		GUIMode = 0;
int		UIStyle = UISTYLE_CLASSIC;

bool g_fInstallMachine = false;
bool g_fInstallScopeEnabled = false;
int		GUIFlags = -1;
int		MiscFlags = 0;
int		ExtractDialogWidth = 300;
int		ExtractPathWidth = 300;
int		OverwriteMode = OVERWRITE_MODE_ALL;
int		OverwriteFlags = 0;
int		FinishMessage = -1;
#ifdef _SFX_USE_BEGINPROMPTTIMEOUT
	int		BeginPromptTimeout = 0;
#endif // _SFX_USE_BEGINPROMPTTIMEOUT
CSfxStringU	extractPath;
CSfxStringU	strExtractOnlyPrefix;
bool			fExtractOnlyList = false;
CSfxStringU	strExtractOnlyListFile;
CSfxStringU strSfxFolder;
CSfxStringU strSfxName;
CSfxStringU	strErrorTitle;
CSfxStringU	strTitle;
#ifdef _SFX_USE_PREFIX_PLATFORM
	CSfxStringU	strOSPlatform;
#endif // _SFX_USE_PREFIX_PLATFORM
#ifdef _SFX_USE_SFXAPI
	CSfxAPI	gSfxApi;
#endif // _SFX_USE_SFXAPI
CSfxArchive	gSfxArchive;

bool	fUseInstallPath;
int		nSingleInstanceMode;

CSfxStringU	strModulePathName;
CSfxStringU g_strCmdLineArchive;
CSfxStringU strLogFile;
int nRetryAttempts = 0;
unsigned long ulPayloadCRC = 0;
int nCleanMode = 0;
CSfxStringU strTempPrefix;
CSfxStringU strStartMenuFolder;
bool g_fDesktopShortcutChecked = false;
bool g_fStartMenuFolderChecked = true;
bool g_fSfxLangForced = false;
DWORD g_dwSfxSelectedLanguage = 0;
int nCheckExitCode = 0;
int nExecError = 0;
unsigned char ucPayloadSHA256[32];
int nPayloadSHA256Set = 0;
CObjectVector<CTextConfigPair> gConfig;
#ifdef _SFX_USE_EXTRACT_MASK
CObjectVector<SfxComponentItem> gSfxComponents;
#endif // _SFX_USE_EXTRACT_MASK

HMODULE	hKernel32;

CObjectVector<CTextConfigPair> Variables;
bool fUseBackward = false;

typedef struct tagENVALIAS {
	int		nFolder;
	LPCWSTR	lpwszName;
} ENVALIAS, * PENVALIAS;

#ifdef SFX_CRYPTO
/* Password validators run by CSfxDialog_Password::OnOK while the password
   window stays open: a wrong password only updates that window's prompt. */
static bool SfxArchiveOpensWithPassword( LPCWSTR lpwszPassword )
{
	CSfxArchive::CPassword::Set( lpwszPassword );
	gSfxArchive.Close();
	return gSfxArchive.Open();
}

static bool SfxValidateOpenPassword( LPCWSTR lpwszPassword )
{
	if( lpwszPassword != NULL && lpwszPassword[0] != L'\0' &&
			SfxArchiveOpensWithPassword( lpwszPassword ) != false )
		return true;
	CSfxArchive::CPassword::Clear();
	return false;
}

static bool SfxValidateDataPassword( LPCWSTR lpwszPassword )
{
	if( lpwszPassword != NULL && lpwszPassword[0] != L'\0' &&
			SfxArchiveOpensWithPassword( lpwszPassword ) != false &&
			gSfxArchive.CheckPassword() != false )
		return true;
	CSfxArchive::CPassword::Clear();
	return false;
}
#endif // SFX_CRYPTO

#ifndef CSIDL_COMMON_DOCUMENTS
	#define CSIDL_COMMON_DOCUMENTS          0x002e        // All Users\Documents
#endif

ENVALIAS EnvAliases [] = {
	{ CSIDL_COMMON_DESKTOPDIRECTORY,	L"CommonDesktop" },
	{ CSIDL_COMMON_DOCUMENTS,			L"CommonDocuments" },
	{ CSIDL_DESKTOPDIRECTORY,			L"UserDesktop" },
	{ CSIDL_PERSONAL,					L"MyDocuments" },
	{ CSIDL_PERSONAL,					L"MyDocs" }
};

void SfxInit()
{
	hKernel32 = ::LoadLibraryA("kernel32");
	InitCommonControls();
	CrcGenerateTable();

#ifdef _SFX_USE_LANG
	GetUILanguage();
#endif // _SFX_USE_LANG

	lpwszErrorTitle = GetLanguageString( STR_ERROR_TITLE );
#ifdef _SFX_USE_WARNINGS
	lpwszWarningTitle = GetLanguageString( STR_WARNING_TITLE );
#endif // _SFX_USE_WARNINGS
	lpwszTitle = GetLanguageString( STR_TITLE );
	lpwszExtractTitle = GetLanguageString( STR_EXTRACT_TITLE );
	lpwszExtractPathTitle = GetLanguageString( STR_EXTRACT_PATH_TITLE );
	lpwszExtractPathText = GetLanguageString( STR_EXTRACT_PATH_TEXT );
	lpwszCancelPrompt = GetLanguageString( STR_CANCEL_PROMPT );
	lpwszCancelText = lpwszExtractDialogText = NULL;

	WCHAR	wszPath[MAX_PATH+1];
	WCHAR	wszName[sizeof(SPECIAL_FOLDER_FORMAT)/sizeof(WCHAR)+32];
	for( int i = 0; i < 0x40; i++ )
	{
		if( SHGetSpecialFolderPath(NULL,wszPath,i,FALSE) != FALSE )
		{
			wsprintf( wszName, SPECIAL_FOLDER_FORMAT, i );
			SfxAddEnvironmentVarWithAlias( wszName, wszPath );
			for( int j = 0; j < (sizeof(EnvAliases)/sizeof(EnvAliases[0])); j++ )
			{
				if( EnvAliases[j].nFolder == i )
					SfxAddEnvironmentVar( EnvAliases[j].lpwszName, wszPath );
			}
		}
	}
}

static void SfxRefreshUiLanguage( LANGID idLang )
{
	idSfxLang = idLang;
	// remove the cached SfxStringNN variables of the previous language
	for( LANGSTRING * p = SfxLangStrings; p->id != 0; p++ )
	{
		WCHAR wszVarName[sizeof(SFX_STRING_FORMAT)/sizeof(WCHAR)+32];
		wsprintf( wszVarName, SFX_STRING_FORMAT, p->id );
		::SetEnvironmentVariableW( wszVarName, NULL );
	}
	FreeLanguageStrings();
	// compute the strings for the new language and update the variables
	for( LANGSTRING * p = SfxLangStrings; p->id != 0; p++ )
	{
		WCHAR wszVarName[sizeof(SFX_STRING_FORMAT)/sizeof(WCHAR)+32];
		wsprintf( wszVarName, SFX_STRING_FORMAT, p->id );
		LPCWSTR lpwszValue = GetLanguageString( p->id );
		::SetEnvironmentVariableW( wszVarName, lpwszValue );
		bool fFound = false;
		for( int i = 0; i < (int)Variables.Size(); i++ )
		{
			if( lstrcmpiW( (LPCWSTR)Variables[i].ID, wszVarName ) == 0 )
			{
				Variables[i].String = lpwszValue;
				fFound = true;
				break;
			}
		}
		if( fFound == false )
		{
			CTextConfigPair var;
			var.ID = wszVarName;
			var.String = lpwszValue;
			Variables.Add( var );
		}
	}
}

void ReplaceWithProcessId( CSfxStringU& str )
{
	if( str.Find( L"SfxVarPID" ) < 0 && str.Find( L"%%PID%%" ) < 0 )
		return;
	WCHAR wszPid[16];
	wsprintf( wszPid, L"%u", (unsigned)::GetCurrentProcessId() );
	str.Replace( L"%SfxVarPID%", wszPid );
	str.Replace( L"%%PID%%", wszPid );
}

void ReplaceVariables( CSfxStringU& str )
{
	ReplaceWithProcessId( str );
	ExpandEnvironmentStrings( str );
	ReplaceWithArchivePath( str, strSfxFolder );
	ReplaceWithArchiveName( str, strSfxName );
#ifdef _SFX_USE_PREFIX_PLATFORM
	ReplaceWithPlatform( str );
#endif // _SFX_USE_PREFIX_PLATFORM
	ExpandEnvironmentStrings( str );
}

void ReplaceVariablesEx( CSfxStringU& str )
{
	ExpandEnvironmentStrings( str );
	ReplaceWithExtractPath( str, extractPath );
	ReplaceVariables( str );
}

/*--------------------------------------------------------------------------*/
// ExtractOnly: a folder inside the archive is treated as the archive root.
// The name comes from the config file or from the command line (-ExtractOnly=).
/*--------------------------------------------------------------------------*/
bool SfxPathUnderExtractOnly( LPCWSTR lpwszPath )
{
	if( strExtractOnlyPrefix.IsEmpty() != false )
		return true;
	if( lpwszPath == NULL )
		return false;
	int nPrefix = strExtractOnlyPrefix.Len();
	if( lstrlen( lpwszPath ) < nPrefix )
		return false;
	return MyStrincmp( lpwszPath, (LPCWSTR)strExtractOnlyPrefix, nPrefix ) == 0;
}

static bool InitExtractOnlyPrefix()
{
	strExtractOnlyPrefix.Empty();
	LPCWSTR lpwszValue = GetTextConfigValue( CFG_EXTRACTONLY );
	if( lpwszValue == NULL )
		return true;

	WCHAR buf[512];
	int n = 0;
	LPCWSTR p = lpwszValue;
	while( *p == L' ' || *p == L'\t' ) p++;
	while( *p != L'\0' && n < 500 )
	{
		WCHAR c = *p++;
		if( c == L'/' ) c = L'\\';
		buf[n++] = c;
	}
	while( n > 0 && (buf[n-1] == L' ' || buf[n-1] == L'\t' || buf[n-1] == L'\\') ) n--;
	buf[n] = L'\0';
	if( n == 0 )
		return true;

	if( buf[0] == L'\\' || (n > 1 && buf[1] == L':') )
	{
		if( GUIMode != GUIMODE_HIDDEN )
			MessageBoxW( NULL, L"ExtractOnly: the folder name must be relative: no drive letter, no leading backslash.",
			L"7z SFX", MB_ICONERROR | MB_OK );
		return false;
	}
	for( p = buf; *p != L'\0'; )
	{
		LPCWSTR q = p;
		while( *q != L'\0' && *q != L'\\' ) q++;
		int len = (int)(q - p);
		if( len == 0 || (len == 1 && p[0] == L'.') || (len == 2 && p[0] == L'.' && p[1] == L'.') )
		{
			if( GUIMode != GUIMODE_HIDDEN )
				MessageBoxW( NULL, L"ExtractOnly: the folder name contains an empty, '.' or '..' component.",
				L"7z SFX", MB_ICONERROR | MB_OK );
			return false;
		}
		if( *q == L'\0' ) break;
		p = q + 1;
	}

	buf[n] = L'\\';
	buf[n+1] = L'\0';
	strExtractOnlyPrefix = buf;
	return true;
}

/*--------------------------------------------------------------------------*/
// ExtractOnlyList: print the folders of the container (dialog or file).
// Returns 0 - not requested, 1 - done, -1 - error.
/*--------------------------------------------------------------------------*/
static int DoExtractOnlyList()
{
	LPCWSTR lpwszCfg = GetTextConfigValue( CFG_EXTRACTONLYLIST );
	if( lpwszCfg != NULL && lpwszCfg[0] != L'\0' )
	{
		fExtractOnlyList = true;
		strExtractOnlyListFile = lpwszCfg;
	}
	if( fExtractOnlyList == false )
		return 0;

	struct SFX_FOLDER_INFO { CSfxStringU name; bool hasConfig; };
	SFX_FOLDER_INFO folders[64];
	int nFolders = 0;

	UInt32 num = gSfxArchive.GetItemsCount();
	for( UInt32 i = 0; i < num; i++ )
	{
		NWindows::NCOM::CPropVariant prop;
		if( gSfxArchive.GetProperty( i, kpidPath, &prop ) != S_OK || prop.vt != VT_BSTR )
			continue;
		CSfxStringU path = prop.bstrVal;
		int pos = path.Find( L"\\" );
		if( pos <= 0 || pos > 250 )
			continue;
		WCHAR name[260];
		lstrcpynW( name, (LPCWSTR)path, pos + 1 );
		bool hasConfig = (path.Find( L".sfx.config" ) >= 0);
		int j;
		for( j = 0; j < nFolders; j++ )
			if( lstrcmpiW( (LPCWSTR)folders[j].name, name ) == 0 )
				break;
		if( j < nFolders )
		{
			if( hasConfig != false )
				folders[j].hasConfig = true;
		}
		else if( nFolders < 64 )
		{
			folders[nFolders].name = name;
			folders[nFolders].hasConfig = hasConfig;
			nFolders++;
		}
	}

	CSfxStringU text;
	if( nFolders == 0 )
		text = L"No folders found in the archive.";
	for( int i = 0; i < nFolders; i++ )
	{
		text += folders[i].name;
		if( folders[i].hasConfig != false )
			text += L"  [config]";
		text += L"\r\n";
	}
	SfxLogAppend( L"[extractonlylist]" );
	SfxLogAppend( text );

	if( strExtractOnlyListFile.IsEmpty() == false )
	{
		CSfxStringA utf8 = SfxUnicodeStringToMultiByte( text, CP_UTF8 );
		HANDLE hFile = ::CreateFileW( (LPCWSTR)strExtractOnlyListFile, GENERIC_WRITE, 0, NULL,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
		if( hFile == INVALID_HANDLE_VALUE )
		{
			if( GUIMode != GUIMODE_HIDDEN )
				MessageBoxW( NULL, L"ExtractOnlyList: cannot write the list file.", L"7z SFX", MB_ICONERROR | MB_OK );
			return -1;
		}
		DWORD written = 0;
		::WriteFile( hFile, (LPCSTR)utf8, (DWORD)utf8.Len(), &written, NULL );
		::CloseHandle( hFile );
	}
	else
	{
		MessageBoxW( NULL, text, L"7z SFX: archive folders", MB_OK | MB_ICONINFORMATION );
	}
	return 1;
}

void SetEnvironment()
{
	for( int i = 0; i < (int)Variables.Size(); i++ )
	{
		CSfxStringU val = Variables[i].String;
		ReplaceVariablesEx( val );
		::SetEnvironmentVariable( Variables[i].ID, val );
	}
}

LPCWSTR UpdateFlagsCommon( LPCWSTR lpwszText, int * pnValue )
{
	while( (*lpwszText >= L'0' && *lpwszText <= L'9') || *lpwszText == L'+' || *lpwszText == L'-' )
	{
		int nValue = StringToLong( lpwszText );
		// skip to next
		while( *lpwszText == L'-' || *lpwszText == L'+' ) lpwszText++;
		while( *lpwszText >= L'0' && *lpwszText <= L'9' ) lpwszText++;
		if( nValue > 0 )
			pnValue[0] |= nValue;
		else
			pnValue[0] &= (~(0-nValue));
	}

	return lpwszText;
}

LPCWSTR UpdateGUIFlags( LPCWSTR lpwszText )
{
	if( GUIFlags == -1 || (*lpwszText != L'+' && *lpwszText != L'-') )
		GUIFlags = 0;

	return UpdateFlagsCommon( lpwszText, &GUIFlags );
}

LPCWSTR UpdateMiscFlags( LPCWSTR lpwszText )
{
	if( *lpwszText != L'+' && *lpwszText != L'-' )
		MiscFlags = 0;

	return UpdateFlagsCommon( lpwszText, &MiscFlags );
}

LPCWSTR UpdateOverwriteMode( LPCWSTR lpwszText )
{
	int nValue = OverwriteMode | OverwriteFlags;
	if( *lpwszText != L'+' && *lpwszText != L'-' )
		nValue = OVERWRITE_MODE_ALL;
	LPCWSTR lpwszRet = UpdateFlagsCommon( lpwszText, &nValue );
	if( (nValue&OVERWRITE_MODE_MASK) <= OVERWRITE_MODE_MAX )
		OverwriteMode = nValue & OVERWRITE_MODE_MASK;
	OverwriteFlags = nValue & (~OVERWRITE_MODE_MASK);
	return lpwszRet;
}

bool SaveConfiguration( LPCWSTR lpwszFileName, CSfxStringA & CfgData )
{
	COutFileStream	cfg;
	UInt32 writed;
	static BYTE utf8prefix[4] = { 0xEF, 0xBB, 0xBF, 0 };
	if( cfg.Create_ALWAYS( lpwszFileName ) == false )
	{
		CSfxStringU filePath = lpwszFileName;
		int nPos  = GetDirectorySeparatorPos( filePath );
		if( nPos < 0 )
			return false;
		filePath.ReleaseBuffer( nPos );
		if( CreateFolderTree( (LPCWSTR)filePath ) == FALSE || cfg.Create_ALWAYS( lpwszFileName ) == false )
			return false;
	}
	CSfxStringA fullCfg;
	fullCfg = (char *)utf8prefix;
	const int nStartLen = lstrlenA( kSignatureConfigStart );
	if( CfgData.Len() >= nStartLen && memcmp( (LPCSTR)CfgData, kSignatureConfigStart, nStartLen ) == 0 )
		fullCfg += (LPCSTR)CfgData;
	else
	{
		fullCfg += kSignatureConfigStart;
		fullCfg += (LPCSTR)CfgData;
		fullCfg += kSignatureConfigEnd;
	}
	if( ((ISequentialOutStream *)&cfg)->Write(fullCfg, fullCfg.Len(), &writed) != S_OK || writed != fullCfg.Len() )
		return false;
	return true;
}

void ReplaceVariableInShortcut( CSfxStringU& strShortcut, CSfxStringU& strVarName, CSfxStringU& strVarValue )
{
	int nVarNameLength = strVarName.Len();
	for( int i = 0; i < (int)strShortcut.Len(); i++ )
	{
		if( strShortcut[i] == L'%' &&
				MyStrincmp( ((const wchar_t *)strShortcut)+i+1, strVarName, nVarNameLength ) == 0 &&
					strShortcut[i+nVarNameLength+1] == L'%' )
		{
			// var found
			strShortcut.Delete( i, nVarNameLength+2 );
			strShortcut.Insert( i, strVarValue );
		}
	}
}

LPCWSTR IsSfxSwitch( LPCWSTR lpwszCommandLine, LPCWSTR lpwszSwitch )
{
	SKIP_WHITESPACES_W(lpwszCommandLine);
	// 1. check old notation
	if( lpwszCommandLine[0] == L'-' && lpwszCommandLine[1] == '-' )
	{
		lpwszCommandLine++;
	}
	// 2. New (common) notation
	if( lpwszCommandLine[0] == L'-' || lpwszCommandLine[0] == '/')
	{
		int nSwitchLength = lstrlen(lpwszSwitch);
		if( MyStrincmp( lpwszCommandLine+1, lpwszSwitch, lstrlen(lpwszSwitch) ) == 0 &&
				(((unsigned)lpwszCommandLine[nSwitchLength+1]) <= L' ' || lpwszCommandLine[nSwitchLength+1] == L':') )
		{
			return lpwszCommandLine+nSwitchLength+1;
		}
	}
	
	return NULL;
}

void PostExecute_Shortcut( LPCWSTR lpwszValue )
{
	CSfxStringU strShortcut = lpwszValue;
	ReplaceWithExtractPath( strShortcut, extractPath );
	ReplaceWithArchivePath( strShortcut, strSfxFolder );
	ReplaceWithArchiveName( strShortcut, strSfxName );
#ifdef _SFX_USE_PREFIX_PLATFORM
	ReplaceWithPlatform( strShortcut );
#endif // _SFX_USE_PREFIX_PLATFORM
	for( int i = 0; i < (int)Variables.Size(); i++ )
	{
		CSfxStringU varValue = MyGetEnvironmentVariable( Variables[i].ID );
		ExpandEnvironmentStrings( varValue );
		ReplaceWithExtractPath( varValue, extractPath );
		ReplaceWithArchivePath( varValue, strSfxFolder );
		ReplaceWithArchiveName( varValue, strSfxName );
#ifdef _SFX_USE_PREFIX_PLATFORM
		ReplaceWithPlatform( varValue );
#endif // _SFX_USE_PREFIX_PLATFORM

		ReplaceVariableInShortcut( strShortcut, Variables[i].ID, varValue );
	}
	CreateShortcut( strShortcut );
}

#if defined(_SFXTOOLS) || defined(_SFX_USE_UNINSTALL)
static void SfxCreateUninstallShortcut()
{
	LPCWSTR lpwszValue = GetTextConfigValue( CFG_UNINSTALL );
	if( lpwszValue == NULL || lpwszValue[0] != L'1' )
		return;
	if( strStartMenuFolder.IsEmpty() != false || g_fStartMenuFolderChecked == false )
		return;
	CSfxStringU dir = extractPath;
	if( dir.IsEmpty() != false )
	{
		lpwszValue = GetTextConfigValue( CFG_INSTALLPATH );
		if( lpwszValue != NULL && lpwszValue[0] != L'\0' )
		{
			dir = lpwszValue;
			ReplaceVariablesEx( dir );
			SfxMakeLongPath( dir, (LPCWSTR)strSfxFolder );
		}
	}
	if( dir.IsEmpty() != false )
		return;
	CSfxStringU name = L"uninst.exe";
	lpwszValue = GetTextConfigValue( CFG_UNINSTALLNAME );
	if( lpwszValue != NULL && lpwszValue[0] != L'\0' )
		name = lpwszValue;
	CSfxStringU target = dir;
	target += L'\\';
	target += name;
	if( ::GetFileAttributesW( (LPCWSTR)target ) == (DWORD)-1 )
		return;
	bool fCommon = false;
	int nIndex = 0;
	while( ( lpwszValue = GetTextConfigValue( CFG_SHORTCUT, &nIndex ) ) != NULL )
	{
		nIndex++;
		if( ( ( lpwszValue[0] | 0x20 ) == L'p' ) && ( ( lpwszValue[1] | 0x20 ) != L'u' ) )
			fCommon = true;
	}
	if( g_fInstallScopeEnabled != false )
		fCommon = ( g_fInstallMachine != false );
	LANGID lang = ( idSfxLang != 0 ) ? idSfxLang : (LANGID)::GetUserDefaultUILanguage();
	CSfxStringU leaf = ( PRIMARYLANGID( lang ) == LANG_RUSSIAN ) ?
			L"\x0423\x0434\x0430\x043b\x0435\x043d\x0438\x0435 " : L"Uninstall ";
	if( lpwszTitle != NULL )
		leaf += lpwszTitle;
	CSfxStringU sc;
	sc = ( fCommon != false ) ? L"P" : L"Pu";
	sc += L",{"; sc += target; sc += L"},{},{},{";
	sc += leaf; sc += L"},{"; sc += leaf; sc += L"},{"; sc += dir; sc += L"}";
	CreateShortcut( (LPCWSTR)sc );
}
#endif // _SFXTOOLS || _SFX_USE_UNINSTALL

void PostExecute_Delete( LPCWSTR lpwszValue )
{
	CSfxStringU tmp = lpwszValue;
	ReplaceVariablesEx( tmp );
	DeleteFileOrDirectoryAlways( tmp );
}

BOOL ResolveShortcutPath( LPCWSTR lpszShortcutData, CSfxStringU& outPath )
{
	outPath.Empty();
	if( lpszShortcutData == NULL || lpszShortcutData[0] == L'\0' )
		return FALSE;
	int nFolder;
	if( *lpszShortcutData >= L'0' && *lpszShortcutData <= L'9' )
		return FALSE;
	switch( lpszShortcutData[0]|0x20 )
	{
	case 'd':
		if( (lpszShortcutData[1]|0x20) == L'u' )
			nFolder = CSIDL_DESKTOPDIRECTORY;
		else
			nFolder = CSIDL_COMMON_DESKTOPDIRECTORY;
		break;
	default:
		return FALSE;
	}
	CSfxStringU str = lpszShortcutData;
	ReplaceWithExtractPath( str, extractPath );
	ReplaceWithArchivePath( str, strSfxFolder );
	ReplaceWithArchiveName( str, strSfxName );
#ifdef _SFX_USE_PREFIX_PLATFORM
	ReplaceWithPlatform( str );
#endif // _SFX_USE_PREFIX_PLATFORM
	for( int i = 0; i < (int)Variables.Size(); i++ )
	{
		CSfxStringU varValue = MyGetEnvironmentVariable( Variables[i].ID );
		ExpandEnvironmentStrings( varValue );
		ReplaceVariableInShortcut( str, Variables[i].ID, varValue );
	}
	LPCWSTR p = str;
	while( *p != L',' )
	{
		if( *p == L'\0' ) return FALSE;
		p++;
	}
	CSfxStringU srcFile, dstFolder, shortcutName;
	p = FetchShortcutSubstring( p, srcFile );
	if( srcFile.IsEmpty() != false )
		return FALSE;
	p = FetchShortcutSubstring( p, srcFile ); // commandLine
	p = FetchShortcutSubstring( p, dstFolder );
	p = FetchShortcutSubstring( p, srcFile ); // description
	p = FetchShortcutSubstring( p, shortcutName );
	if( shortcutName.IsEmpty() != false )
	{
		int nPos = GetDirectorySeparatorPos( srcFile );
		shortcutName = ((LPCTSTR)srcFile)+nPos+1;
		nPos = shortcutName.ReverseFind( L'.' );
		if( nPos >= 0 )
			shortcutName.ReleaseBuffer( nPos );
	}
	WCHAR wszPath[MAX_PATH+1];
	if( ::SHGetSpecialFolderPath(NULL,wszPath,nFolder,FALSE) == FALSE )
		return FALSE;
	CSfxStringU path = wszPath;
	path += L'\\';
	if( dstFolder.IsEmpty() == false )
	{
		path += dstFolder; path += L'\\';
	}
	SfxResolveRelativePath( path, strSfxFolder );
	path += shortcutName;
	path += L".lnk";
	outPath = path;
	return TRUE;
}

typedef void (* POST_EXECUTE_PROC)( LPCWSTR lpwszParamName );

void ProcessPostExecuteSub( POST_EXECUTE_PROC pfnPostExecute,
						    LPCWSTR lpwszParamPrefix,
							LPCWSTR lpwszBatchIndexes,
							int nUseDefault )
{
		CSfxStringU	ustrParamName;
		LPCWSTR	lpwszValue;
		LPCWSTR p1 = lpwszBatchIndexes;
		bool	fBatchExecuted = false;
		int nIndex;
		while( (*p1 >= L'0' && *p1 <= L'9') ||
			   (*p1 >= L'a' && *p1 <= L'z') ||
			   (*p1 >= L'A' && *p1 <= L'Z') ||
			   (lpwszBatchIndexes == p1 && nUseDefault == -1) )
		{
			ustrParamName = lpwszParamPrefix;
			ustrParamName += *p1;
			nIndex = 0;
			p1++;

			while( (lpwszValue = GetTextConfigValue( ustrParamName, &nIndex)) != NULL )
			{
				pfnPostExecute( lpwszValue );
				nIndex++;
				fBatchExecuted = true;
			}
		}
		switch( nUseDefault )
		{
		case 0:
			break;
		case 1:
			ProcessPostExecuteSub( pfnPostExecute, lpwszParamPrefix, L"\0", -1 );
			break;
		default:
			if( *lpwszBatchIndexes == L'\0' && nUseDefault == -1 )
				break;
			if( fBatchExecuted == false && *lpwszBatchIndexes != L'\0' )
				ProcessPostExecuteSub( pfnPostExecute, lpwszParamPrefix, L"\0",  -1 );
		}
}

void SetConfigVariables()
{
	LPCWSTR	lpwszValue;
	int from;

	// Language= : force UI language (decimal or hex LangID, e.g. 1049 or 0x419)
	// Must be applied before any GetLanguageString() caches idSfxLang.
#ifdef _SFX_USE_LANG
	if( (lpwszValue = GetTextConfigValue( CFG_LANGUAGE )) != NULL && lpwszValue[0] != L'\0' )
	{
		long idLang = (lpwszValue[0] == L'0' && (lpwszValue[1] == L'x' || lpwszValue[1] == L'X'))
			? StringToLong( lpwszValue + 2 ) /* crude hex fallback */
			: StringToLong( lpwszValue );
		if( idLang > 0 && idLang <= 0xffff )
		{
			idSfxLang = (LANGID)idLang;
			g_fSfxLangForced = true;
		}
	}
#endif // _SFX_USE_LANG

	// PayloadCRC= : expected CRC32 of the 7z data block (hex, e.g. 0x12345678).
	// 0 / absent disables the self-check. Reset so repeated SetConfigVariables()
	// passes (config reload + command-line reparse) never keep a stale value.
	ulPayloadCRC = 0;
	if( (lpwszValue = GetTextConfigValue( CFG_PAYLOADCRC )) != NULL && lpwszValue[0] != L'\0' )
	{
		if( lpwszValue[0] == L'0' && (lpwszValue[1] == L'x' || lpwszValue[1] == L'X') )
		{
			LPCWSTR p = lpwszValue + 2;
			unsigned long v = 0;
			while( *p != L'\0' )
			{
				int d = (*p >= L'0' && *p <= L'9') ? (*p - L'0')
					: (*p >= L'a' && *p <= L'f') ? (*p - L'a' + 10)
					: (*p >= L'A' && *p <= L'F') ? (*p - L'A' + 10) : -1;
				if( d < 0 ) break;
				v = (v << 4) | (unsigned long)d;
				p++;
			}
			ulPayloadCRC = v;
		}
		else
		{
			ulPayloadCRC = (unsigned long)StringToLong( lpwszValue );
		}
		// SetConfigVariables() runs twice per start: log the setting only when it changes
		static bool fCrcLogged = false;
		static unsigned long ulCrcLogged = 0;
		if( SfxLogReady() && ( fCrcLogged == false || ulCrcLogged != ulPayloadCRC ) )
		{
			WCHAR wszDbg[128];
			wsprintfW( wszDbg, L"[crc] cfg PayloadCRC=%s -> 0x%08X", lpwszValue, (unsigned)ulPayloadCRC );
			::SfxLogAppend( wszDbg );
			fCrcLogged = true;
			ulCrcLogged = ulPayloadCRC;
		}
	}
	else
	{
		static bool fCrcAbsentLogged = false;
		if( SfxLogReady() && fCrcAbsentLogged == false )
		{
			::SfxLogAppend( L"[crc] cfg PayloadCRC absent -> disabled" );
			fCrcAbsentLogged = true;
		}
	}

	// CleanMode= : low-footprint cleanup bitmask
	//   1 = silent self-delete of the exe (no visible cmd window)
	//   2 = deep temp-folder cleanup (fallback + empty wrapper dirs)
	//   4 = overwrite file contents before deleting (anti-recovery)
	//   8 = leave no auxiliary artifacts (suppress install log)
	nCleanMode = 0;
	if( (lpwszValue = GetTextConfigValue( CFG_CLEANMODE )) != NULL && lpwszValue[0] != L'\0' )
		nCleanMode = StringToLong( lpwszValue );
	if( nCleanMode < 0 ) nCleanMode = 0;

	// TempPrefix= : optional prefix for names created in %TEMP%
	strTempPrefix.Empty();
	if( (lpwszValue = GetTextConfigValue( CFG_TEMPPREFIX )) != NULL )
	{
		for( LPCWSTR p = lpwszValue; *p != L'\0' && strTempPrefix.Len() < 32; p++ )
		{
			WCHAR c = *p;
			if( c < L' ' || c == L'\\' || c == L'/' || c == L':' || c == L'*' ||
					c == L'?' || c == L'"' || c == L'<' || c == L'>' || c == L'|' )
				c = L'_';
			strTempPrefix += c;
		}
		while( strTempPrefix.Len() > 0 )
		{
			WCHAR c = strTempPrefix[strTempPrefix.Len()-1];
			if( c != L'.' && c != L' ' )
				break;
			strTempPrefix.ReleaseBuffer( strTempPrefix.Len()-1 );
		}
	}

	// CheckExitCode= : nonzero exit code of RunProgram is treated as an error
	nCheckExitCode = 0;
	nExecError = 0;
	if( (lpwszValue = GetTextConfigValue( CFG_CHECKEXITCODE )) != NULL )
	{
		if( lpwszValue[0] == L'1' || lpwszValue[0] == L'y' || lpwszValue[0] == L'Y' )
			nCheckExitCode = 1;
	}

	// PayloadSHA256= : expected SHA-256 of the same 7z block as PayloadCRC
	nPayloadSHA256Set = 0;
	if( (lpwszValue = GetTextConfigValue( CFG_PAYLOADSHA256 )) != NULL )
	{
		int nHex = 0;
		for( LPCWSTR p = lpwszValue; *p != L'\0' && nHex < 64; p++ )
		{
			int d = (*p >= L'0' && *p <= L'9') ? (*p - L'0')
				: (*p >= L'a' && *p <= L'f') ? (*p - L'a' + 10)
				: (*p >= L'A' && *p <= L'F') ? (*p - L'A' + 10) : -1;
			if( d < 0 )
				break;
			if( (nHex & 1) == 0 )
				ucPayloadSHA256[nHex >> 1] = (unsigned char)(d << 4);
			else
				ucPayloadSHA256[nHex >> 1] |= (unsigned char)d;
			nHex++;
		}
		if( nHex == 64 )
			nPayloadSHA256Set = 1;
	}

	// Main title
	if( (lpwszValue = GetTextConfigValue( CFG_TITLE )) != NULL )
	{
		strErrorTitle = lpwszValue; strErrorTitle += GetLanguageString( STR_ERROR_SUFFIX );
		lpwszErrorTitle = strErrorTitle;
#ifdef _SFX_USE_WARNINGS
		strWarningTitle = lpwszValue; strWarningTitle += GetLanguageString( STR_WARNING_SUFFIX );
		lpwszWarningTitle = strWarningTitle;
#endif // _SFX_USE_WARNINGS
		lpwszTitle = lpwszValue;
	}
	// Update error title
	if( (lpwszValue = GetTextConfigValue( CFG_ERRORTITLE )) != NULL )
		lpwszErrorTitle = lpwszValue;
#ifdef _SFX_USE_WARNINGS
	// Update warnings title
	if( (lpwszValue = GetTextConfigValue( CFG_WARNINGTITLE )) != NULL )
		lpwszWarningTitle = lpwszValue;
#endif // _SFX_USE_WARNINGS
	// Extract title
	if( (lpwszValue = GetTextConfigValue( CFG_EXTRACT_TITLE )) != NULL )
		lpwszExtractTitle = lpwszValue;
	// Load GUIMode & 7-Zip > 4.42 'Progress'
	if( (lpwszValue = GetTextConfigValue( CFG_PROGRESS)) != NULL && lstrcmpi( lpwszValue, L"no" ) == 0 )
		GUIMode = GUIMODE_HIDDEN;
	if( (lpwszValue = GetTextConfigValue( CFG_GUIMODE )) != NULL )
	{
		if( lpwszValue[0] >= L'0' && lpwszValue[0] <= L'0'+GUIMODE_MAX )
			GUIMode = lpwszValue[0] - L'0';
	}
#ifdef _SFX_WIZARD_DEFAULT
	// UIStyle= is honoured by the Wizard builds: "Wizard" enables the wizard UI,
	// classic stays the default; dialog builds ignore the parameter
	if( (lpwszValue = GetTextConfigValue( CFG_UISTYLE )) != NULL )
	{
		if( lstrcmpiW( lpwszValue, L"Wizard" ) == 0 ||
				lstrcmpiW( lpwszValue, L"1" ) == 0 )
			UIStyle = UISTYLE_WIZARD;
		else if( lstrcmpiW( lpwszValue, L"Classic" ) == 0 || lstrcmpiW( lpwszValue, L"0" ) == 0 )
			UIStyle = UISTYLE_CLASSIC;
	}
#else
	UIStyle = UISTYLE_CLASSIC;
#endif // _SFX_WIZARD_DEFAULT

	if( (lpwszValue = GetTextConfigValue( CFG_INSTALLSCOPE )) != NULL && lpwszValue[0] != L'\0' )
	{
		g_fInstallScopeEnabled = true;
		g_fInstallMachine = ( lstrcmpiW( lpwszValue, L"machine" ) == 0 ||
				lstrcmpiW( lpwszValue, L"all" ) == 0 ) ? true : false;
	}
	if( (lpwszValue = GetTextConfigValue( CFG_SHOWINSTALLSCOPE )) != NULL && lpwszValue[0] == L'1' )
		g_fInstallScopeEnabled = true;
// Load OverwriteMode
	if( (lpwszValue = GetTextConfigValue( CFG_OVERWRITE_MODE)) != NULL )
	{
		UpdateOverwriteMode( lpwszValue );
	}
	// Load GUIFlags
	from = 0;
	while( (lpwszValue = GetTextConfigValue( CFG_GUIFLAGS, &from )) != NULL )
	{
		from++;
		UpdateGUIFlags( lpwszValue );
	}
	// Load MiscFlags
	from = 0;
	while( (lpwszValue = GetTextConfigValue( CFG_MISCFLAGS, &from )) != NULL )
	{
		from++;
		UpdateMiscFlags( lpwszValue );
	}
	
	lpwszCancelText = GetTextConfigValue( CFG_EXTRACT_CANCELTEXT );
	lpwszExtractDialogText = GetTextConfigValue( CFG_EXTRACT_DIALOGTEXT );
	if( (lpwszValue = GetTextConfigValue( CFG_EXTRACT_DIALOGWIDTH)) != NULL )
		ExtractDialogWidth = StringToLong( lpwszValue );
	if( (lpwszValue = GetTextConfigValue( CFG_EXTRACTPATH_WIDTH)) != NULL )
		ExtractPathWidth = StringToLong( lpwszValue );
	
	// Extract path strings
	if( (lpwszValue = GetTextConfigValue(CFG_EXTRACT_PATH_TITLE)) != NULL )
		lpwszExtractPathTitle = lpwszValue;
	if( (lpwszValue = GetTextConfigValue(CFG_EXTRACT_PATH_TEXT)) != NULL )
		lpwszExtractPathText = lpwszValue;
	
	// Cancel prompt text
	if( (lpwszValue = GetTextConfigValue(CFG_CANCEL_PROMPT)) != NULL )
		lpwszCancelPrompt = lpwszValue;

#ifdef SFX_CRYPTO
	// password from config (command line '-p' has priority)
	if( CSfxArchive::CPassword::IsDefined() == false )
	{
		if( (lpwszValue = GetTextConfigValue(CFG_PASSWORD)) != NULL && lpwszValue[0] != L'\0' )
			CSfxArchive::CPassword::Set( lpwszValue );
	}
	// author code as archive password: SfxAuthor="..."
	if( (lpwszValue = GetTextConfigValue(CFG_SFXAUTHOR)) != NULL && lpwszValue[0] != L'\0' )
	{
		WCHAR wszAuthorCode[64];
		GetSfxAuthorCode( lpwszValue, wszAuthorCode, 64 );
		CSfxArchive::CPassword::SetAuthorCode( wszAuthorCode );
	}
	else
	{
		CSfxArchive::CPassword::SetAuthorCode( L"" );
	}
	if( (lpwszValue = GetTextConfigValue(CFG_PASSWORD_TITLE)) != NULL )
		lpwszPasswordTitle = lpwszValue;
	else
		lpwszPasswordTitle = lpwszTitle;
	if( (lpwszValue = GetTextConfigValue(CFG_PASSWORD_TEXT)) != NULL )
		lpwszPasswordText = lpwszValue;
	else
		lpwszPasswordText = GetLanguageString( STR_PASSWORD_TEXT );
#endif // SFX_CRYPTO
#ifdef _SFX_USE_VOLUME_NAME_STYLE
	if( (lpwszValue = GetTextConfigValue( CFG_VOLUME_NAME_STYLE )) != NULL )
	{
		if( lpwszValue[0] >= L'0' && lpwszValue[0] <= L'9' )
			nVolumeNameStyle = lpwszValue[0] - L'0';
	}
#endif // _SFX_USE_VOLUME_NAME_STYLE
}

// PayloadCRC= self-check: compute CRC32 of the 7z data block (from the '7z'
// signature to the end of file) and compare with the expected value.
static UInt32 ReadFullStream( IInStream * stream, Byte * buf, UInt32 size )
{
	UInt32 done = 0;
	while( done < size )
	{
		UInt32 read = 0;
		if( stream->Read( buf + done, size - done, &read ) != S_OK )
			break;
		if( read == 0 )
			break;
		done += read;
	}
	return done;
}

// PayloadCRC= self-check: CRC32 of the 7z data block (from the LAST '7z'
// signature to the end of the stream) must match ulPayloadCRC. The stream is
// the whole multivolume set, so all volumes are covered.
static bool CheckPayloadCRC()
{
	if( ulPayloadCRC == 0 && nPayloadSHA256Set == 0 )
		return true; // disabled

	IInStream * stream = gSfxArchive.GetStream();
	if( stream == NULL )
		return false;

	static const Byte kSig[6] = { '7', 'z', 0xBC, 0xAF, 0x27, 0x1C };
	const UInt32 kBufSize = (1 << 16);
	Byte *buf = new Byte[kBufSize];
	if( buf == NULL )
		return false;

	if( stream->Seek( 0, STREAM_SEEK_SET, NULL ) != S_OK )
	{
		delete[] buf;
		return false;
	}

	// Collect signature candidates: the stub embeds the same signature bytes.
	UInt64 basePos = 0;
	UInt64 lastSigPos = (UInt64)(Int64)-1;
	UInt64 cands[64];
	UInt32 nCands = 0;
	UInt32 tailLen = 0;
	for( ;; )
	{
		UInt32 read = ReadFullStream( stream, buf + tailLen, kBufSize - tailLen );
		UInt32 dataLen = tailLen + read;
		for( UInt32 i = 0; i + 6 <= dataLen; i++ )
		{
			if( memcmp( buf + i, kSig, 6 ) == 0 )
			{
				lastSigPos = basePos + i;
				if( nCands < 64 )
					cands[nCands++] = lastSigPos;
			}
		}
		if( read == 0 )
			break;
		tailLen = (dataLen >= 5) ? 5 : dataLen;
		memmove( buf, buf + dataLen - tailLen, tailLen );
		basePos += dataLen - tailLen;
	}

	if( lastSigPos == (UInt64)(Int64)-1 )
	{
		delete[] buf;
		::SfxLogAppend( L"[crc] signature not found" );
		return false;
	}

	UInt64 streamSize = 0;
	stream->Seek( 0, STREAM_SEEK_END, &streamSize );

	// Prefer the real archive block: pick the first candidate with a valid 7z start
	// header (CRC32 of the 20-byte start header) and hash exactly
	// 32 + NextHeaderOffset + NextHeaderSize bytes. That ignores nested signatures
	// inside the payload and a trailing Authenticode certificate. Fall back to the
	// last signature to the end of stream when no valid header is found.
	UInt64 hashPos = lastSigPos;
	UInt64 hashLen = 0;
	Byte hdr[32];
	for( UInt32 ci = 0; ci < nCands; ci++ )
	{
		if( stream->Seek( (Int64)cands[ci], STREAM_SEEK_SET, NULL ) != S_OK ||
				ReadFullStream( stream, hdr, 32 ) != 32 )
			continue;
		if( memcmp( hdr, kSig, 6 ) != 0 )
			continue;
		UInt32 storedCrc = (UInt32)hdr[8] | ((UInt32)hdr[9] << 8) |
			((UInt32)hdr[10] << 16) | ((UInt32)hdr[11] << 24);
		UInt32 hcrc = CRC_INIT_VAL;
		hcrc = CrcUpdate( hcrc, hdr + 12, 20 );
		if( CRC_GET_DIGEST( hcrc ) != storedCrc )
			continue;
		UInt64 nextOff = 0, nextSize = 0;
		for( int k = 0; k < 8; k++ )
		{
			nextOff |= ((UInt64)hdr[12 + k]) << (8 * k);
			nextSize |= ((UInt64)hdr[20 + k]) << (8 * k);
		}
		if( nextOff > ((UInt64)1 << 40) || nextSize > ((UInt64)1 << 40) )
			continue;
		UInt64 archLen = 32 + nextOff + nextSize;
		if( streamSize != 0 && (cands[ci] > streamSize || streamSize - cands[ci] < archLen) )
			continue;
		hashPos = cands[ci];
		hashLen = archLen;
		break;
	}

	if( stream->Seek( (Int64)hashPos, STREAM_SEEK_SET, NULL ) != S_OK )
	{
		delete[] buf;
		return false;
	}

	UInt32 crc = CRC_INIT_VAL;
	CSha256 sha;
	Byte digest[32];
	if( nPayloadSHA256Set != 0 )
		Sha256_Init( &sha );
	UInt64 left = hashLen;
	for( ;; )
	{
		UInt32 want = kBufSize;
		if( hashLen != 0 )
		{
			if( left == 0 )
				break;
			if( left < (UInt64)want )
				want = (UInt32)left;
		}
		UInt32 read = ReadFullStream( stream, buf, want );
		if( read == 0 )
			break;
		if( hashLen != 0 )
			left -= read;
		if( ulPayloadCRC != 0 )
			crc = CrcUpdate( crc, buf, read );
		if( nPayloadSHA256Set != 0 )
			Sha256_Update( &sha, buf, read );
	}
	bool fOk = true;
	if( ulPayloadCRC != 0 )
	{
		crc = CRC_GET_DIGEST( crc );
		WCHAR wszCrc[48];
		wsprintfW( wszCrc, L"[crc] ok computed=0x%08X", (unsigned)crc );
		::SfxLogAppend( wszCrc );
		if( crc != ulPayloadCRC )
			fOk = false;
	}
	if( nPayloadSHA256Set != 0 )
	{
		Sha256_Final( &sha, digest );
		if( memcmp( digest, ucPayloadSHA256, 32 ) != 0 )
		{
			::SfxLogAppend( L"[crc] sha256 MISMATCH" );
			fOk = false;
		}
		else
			::SfxLogAppend( L"[crc] sha256 ok" );
	}
	delete[] buf;
	return fOk;
}
void ShowSfxVersion()
{
	GUIFlags = GUIFLAGS_XPSTYLE;
	CSfxDialog_Version dlg;
	extern unsigned int g_NumCodecs;
	extern const CCodecInfo *g_Codecs[]; 
	CSfxStringU ustrVersion = GetLanguageString( STR_SFXVERSION );
	unsigned int ki;
	for( ki = 0; ki < g_NumCodecs; ki++ )
	{
		if( ki != 0 )
			ustrVersion += L", ";
		ustrVersion.AddAscii( g_Codecs[ki]->Name );
	}
#ifdef SFX_VOLUMES
	if( ki != 0 )
		ustrVersion += L", ";
	ustrVersion += L"Volumes";
#endif // SFX_VOLUMES
	WCHAR tmp[128];
	wsprintf( tmp, L" \n\t%X - %03X - %03X - %03X - %03X",
				SFXBUILD_OPTIONS1, SFXBUILD_OPTIONS2, SFXBUILD_OPTIONS3, SFXBUILD_OPTIONS4, SFXBUILD_OPTIONS5 );
	ustrVersion += tmp;
	ustrVersion += L"\n";
	dlg.Show( SD_OK|SD_ICONINFORMATION, lpwszTitle, ustrVersion );
}

void SfxCleanup()
{
	if( fUseInstallPath == false )
	{
		DeleteFileOrDirectoryAlways( extractPath );
		SfxCleanupFallbackTemp();
	}
	if( nCleanMode & 2 )
		SfxCleanupFallbackTemp(); // deep temp cleanup (fallback base) even if install-path used
}

#include <new.h>
int __cdecl sfx_new_handler( size_t size )
{
	MessageBoxA( NULL, "Could not allocate memory", "7-Zip SFX", MB_OK|MB_ICONSTOP|MB_SYSTEMMODAL );
	return 0;
}

static bool IsVolumeNameSuffix( LPCWSTR lpwszToken )
{
    int nLen = (int)wcslen( lpwszToken );
    int nPos = nLen - 1;
    int nDigits = 0;
    while( nPos >= 0 && lpwszToken[nPos] >= L'0' && lpwszToken[nPos] <= L'9' )
    {
        nDigits++;
        nPos--;
    }
    return ((nDigits == 3 || nDigits == 4) && nPos > 0 && lpwszToken[nPos] == L'.');
}

// A real 7z archive (and the first volume of a multivolume set) starts with the
// 7z signature, so the file content identifies the payload whatever the name is.
static bool SfxFileHas7zSignature( LPCWSTR lpwszToken )
{
    if( lpwszToken == NULL || lpwszToken[0] == L'\0' )
        return false;
    HANDLE hFile = ::CreateFileW( lpwszToken, GENERIC_READ,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
    if( hFile == INVALID_HANDLE_VALUE )
        return false;
    unsigned char data[6] = { 0 };
    DWORD dwRead = 0;
    BOOL fOk = ::ReadFile( hFile, data, sizeof(data), &dwRead, NULL );
    ::CloseHandle( hFile );
    if( fOk == FALSE || dwRead != sizeof(data) )
        return false;
    static const unsigned char kSignature[6] = { 0x37, 0x7A, 0xBC, 0xAF, 0x27, 0x1C };
    return ::memcmp( data, kSignature, sizeof(kSignature) ) == 0;
}

static bool IsCmdLineArchiveName( LPCWSTR lpwszToken )
{
    if( lpwszToken == NULL || lpwszToken[0] == L'\0' )
        return false;
    if( lpwszToken[0] == L'-' || lpwszToken[0] == L'/' )
        return false;
    // content first: any name and extension is accepted for a real 7z archive
    if( SfxFileHas7zSignature( lpwszToken ) != false )
        return true;
    // name-based fallback: keep the legacy behaviour for ".7z" names (so a typo
    // still produces the open error dialog) and for ".001"/".0001" volume sets.
    // Only the base name is checked: a directory such as "data.7z\file.bin"
    // must not turn an ordinary argument into an archive.
    LPCWSTR lpwszName = lpwszToken;
    for( LPCWSTR p = lpwszToken; *p != L'\0'; p++ )
    {
        if( *p == L'\\' || *p == L'/' )
            lpwszName = p + 1;
    }
    int nNameLen = (int)wcslen( lpwszName );
    if( nNameLen > 3 && lpwszName[nNameLen-3] == L'.' &&
            (lpwszName[nNameLen-2]|0x20) == L'7' && (lpwszName[nNameLen-1]|0x20) == L'z' )
        return true;
    return IsVolumeNameSuffix( lpwszToken );
}

// Loader mode only: take the first positional archive argument as the payload
// and remove that token from the command line. Everything else (including
// further archive-like arguments) stays available to RunProgram. The "-!"
// delimiter ends SFX argument processing, so tokens after it are never taken.
static bool SfxExtractCmdLineArchive( CSfxStringU& strCmdLine )
{
    LPWSTR pszCmd = strCmdLine.GetBuffer(0);
    LPWSTR p = pszCmd;
    bool fTaken = false;
    while( *p != L'\0' )
    {
        while( *p != L'\0' && ((unsigned)*p) <= L' ' )
            p++;
        if( *p == L'\0' )
            break;
        LPWSTR pTokenStart = p;
        LPWSTR pTokenValue = p;
        bool fQuoted = (*p == L'"');
        if( fQuoted != false )
        {
            pTokenValue = ++p;
            while( *p != L'\0' && *p != L'"' )
                p++;
        }
        else
        {
            while( *p != L'\0' && ((unsigned)*p) > L' ' )
                p++;
        }
        WCHAR cSave = *p;
        *p = L'\0';
        if( fQuoted == false && lstrcmpW( pTokenValue, L"-!" ) == 0 )
        {
            *p = cSave;
            break;
        }
        if( IsCmdLineArchiveName( pTokenValue ) != false )
        {
            g_strCmdLineArchive = pTokenValue;
            LPWSTR pBlankEnd = p;
            *p = cSave;
            if( fQuoted != false && cSave == L'"' )
                pBlankEnd = p + 1;
            for( LPWSTR q = pTokenStart; q < pBlankEnd; q++ )
                *q = L' ';
            fTaken = true;
            break;
        }
        *p = cSave;
        if( fQuoted != false && cSave == L'"' )
            p++;
    }
    strCmdLine.ReleaseBuffer();
    return fTaken;
}
#ifdef _SFX_USE_CUSTOM_EXCEPTIONS
int APIENTRY WinMain2( HINSTANCE hInstance,
					   HINSTANCE hPrevInstance,
					   LPSTR lpCmdLine, int nCmdShow );

int APIENTRY WinMain( HINSTANCE hInstance,
					  HINSTANCE hPrevInstance,
					  LPSTR lpCmdLine, int nCmdShow )
{
	try {
		return WinMain2( hInstance, hPrevInstance, lpCmdLine, nCmdShow );
	}
	catch( ... ) {
		return ERRC_EXCEPTION;
	}
}
int APIENTRY WinMain2( HINSTANCE hInstance,
#else
int APIENTRY WinMain( HINSTANCE hInstance,
#endif // _SFX_USE_CUSTOM_EXCEPTIONS
					 HINSTANCE hPrevInstance,
					 LPSTR lpCmdLine, int nCmdShow )
{
#ifdef _DEBUG
	DWORD dwStartTime = ::GetTickCount();
#endif // -DEBUG
	_set_new_handler( sfx_new_handler );
	CreateDummyWindow();

	OSVERSIONINFO versionInfo;
	versionInfo.dwOSVersionInfoSize = sizeof(versionInfo);
	if( ::GetVersionEx(&versionInfo) == FALSE ||
			versionInfo.dwPlatformId != VER_PLATFORM_WIN32_NT ||
				versionInfo.dwMajorVersion < 5 )
	{
		::MessageBoxA( NULL, "Sorry, this program requires Microsoft Windows 2000 or later.", "7-Zip SFX", MB_OK|MB_ICONSTOP|MB_SYSTEMMODAL );
		return ERRC_PLATFORM;
	}

	kSignatureConfigStart[0] = kSignatureConfigEnd[0] = ';';

	int		ShortcutDefault = -1;
	int		DeleteDefault = -1;
	int		SelfDelete = -1;
	LPCWSTR	lpwszValue;
	// Command line
	CSfxStringU tmpstr;
	CSfxStringU	SfxConfigFilename;
	CSfxStringU strCmdLine;

	SfxInit();

	strCmdLine = LoadQuotedString( ::GetCommandLine(), tmpstr );
	    ReplaceHexChars( strCmdLine );
	LPCWSTR str = strCmdLine;
#ifdef _SFX_USE_ENVIRONMENT_VARS
	SfxAddEnvironmentVarWithAlias( SFX_ENV_VAR_MODULE_PLATFORM, PLATFORM_NAME_W );
	SfxAddEnvironmentVarWithAlias( SFX_ENV_VAR_SYSTEM_PLATFORM, GetPlatformName() );
	SfxAddEnvironmentVarWithAlias( SFX_ENV_VAR_CMDLINE_0, ::GetCommandLine() );
#endif // _SFX_USE_ENVIRONMENT_VARS

#ifdef _SFX_USE_LANG
	#ifdef _SFX_USE_ENVIRONMENT_VARS
		wsprintf( tmpstr.GetBuffer(32), L"%d", idSfxLang );
		tmpstr.ReleaseBuffer();
		SfxAddEnvironmentVarWithAlias( SFX_ENV_VAR_SYSTEM_LANGUAGE, (LPCWSTR)tmpstr );
	#endif // _SFX_USE_ENVIRONMENT_VARS

	if( (lpwszValue = IsSfxSwitch( str, CMDLINE_SFXLANG )) != NULL && *lpwszValue == L':' )
	{
		long idLang=StringToLong( lpwszValue+1 );
		if( idLang > 0 && idLang <= 0xffff )
		{
			idSfxLang = (LANGID)idLang;
			g_fSfxLangForced = true;
		}
		str++;
		while( ((unsigned)*str) > L' ' ) str++;
	}
#endif // _SFX_USE_LANG

	if( IsSfxSwitch( str, CMDLINE_SFXVERSION ) != NULL )
	{
		ShowSfxVersion();
		return ERRC_NONE;
	}

#ifdef _SFX_USE_PREFIX_WAITALL
	if( (lpwszValue = IsSfxSwitch(str,CMDLINE_SFXWAITALL )) != NULL )
	{
		return Child_ExecuteSfxWaitAll( lpwszValue );
	}
#endif // _SFX_USE_PREFIX_WAITALL

#ifdef _SFX_USE_ELEVATION
	bool fInElevation = false;
	if( (lpwszValue = IsSfxSwitch(str,CMDLINE_SFXELEVATION)) != NULL )
	{
		fInElevation = true;
		str = lpwszValue;
	}
#endif // _SFX_USE_ELEVATION
#ifdef _DEBUG
	strModulePathName = L"S:\\tmp\\setup_button_x86_x64.exe";
	strModulePathName = L"S:\\tmp\\Aida64AE.exe";
	strModulePathName = L"C:\\tmp\\vars.exe";
#else
	if( ::GetModuleFileName( NULL, strModulePathName.GetBuffer(MAX_PATH*2), MAX_PATH*2 ) == 0 )
	{
		SfxErrorDialog( TRUE, ERR_MODULEPATHNAME );
		return ERRC_GET_PATHNAME;
	}
#endif
	strModulePathName.ReleaseBuffer();

	if( (lpwszValue = IsSfxSwitch( str, CMDLINE_SFXTEST )) != NULL )
#ifdef _SFX_USE_TEST
	{
		if( lpwszValue[0] != L':' )
			return ERRC_SFXTEST;
		switch( lpwszValue[1]|L' ' )
		{
		case L'd':
			// dialogs test
			if( lpwszValue[1] == L'D' )
			{
				if( lpwszValue[2] != L':' )
					return ERRC_SFXTEST;
				lpwszValue += 3;
				while( ((unsigned)*lpwszValue) > L' ' && *lpwszValue != L':' )
				{
					if( *lpwszValue == TSD_AUTOCLOSE )
						TSD_AutoClose = TRUE;
					TSD_Flags += *lpwszValue++;
				}
				if( TSD_Flags.IsEmpty() != false )
					return ERRC_SFXTEST;
			}
			else
				lpwszValue += 2;
			TSD_ExtractTimeout = 0;
			if( *lpwszValue == L':' )
			{
				TSD_ExtractTimeout=StringToLong( lpwszValue+1 );
			}
			if( TSD_ExtractTimeout > 3600 || TSD_ExtractTimeout == 0 )
					TSD_ExtractTimeout = 10;
			nTestModeType = TMT_DIALOGS;
			break;
		case L'a':
			nTestModeType = TMT_ARCHIVE;
			break;
		case L'c':
			if( lpwszValue[2] == L'c' )
				nTestModeType = TMT_CHECK_CONFIG;
			else
				nTestModeType = TMT_DIALOGS_TO_STDOUT;
			break;
		case L'o':
			if( lpwszValue[2] != L':' )
				return 0;
			switch( lpwszValue[3] )
			{
			case '1':
				return SFXBUILD_OPTIONS1;
			case '2':
				return SFXBUILD_OPTIONS2;
			case '3':
				return SFXBUILD_OPTIONS3;
			case '4':
				return SFXBUILD_OPTIONS4;
			case '5':
				return SFXBUILD_OPTIONS5;
			default:
				return 0;
			}
		case L'v':
			return 0x4000 | VERSION_REVISION;
		default:
			return ERRC_SFXTEST;
		}
	
		while( ((unsigned)*lpwszValue) > L' ' ) lpwszValue++;
		str = lpwszValue;
		
		if( (lpwszValue = IsSfxSwitch( str,CMDLINE_SFXCONFIG )) != NULL )
		{
			if( *lpwszValue == L':' ) lpwszValue++;
			SKIP_WHITESPACES_W( lpwszValue );
			tmpstr.Empty();
			str = LoadQuotedString( lpwszValue, tmpstr );
			if( nTestModeType != TMT_ARCHIVE )
				strModulePathName = tmpstr;
		}
		if( (lpwszValue = IsSfxSwitch( str,CMDLINE_SFXTESTREPORT )) != NULL )
		{
			if( *lpwszValue == L':' ) lpwszValue++;
			SKIP_WHITESPACES_W( lpwszValue );
			tmpstr.Empty();
			str = LoadQuotedString( lpwszValue, tmpstr );
			SfxTestSetReportPath( (LPCWSTR)tmpstr );
		}
	}
#else
	{
		return ERRC_SFXTEST;
	}
#endif // _SFX_USE_TEST

	strSfxFolder = strModulePathName;
	strSfxName = strModulePathName;
	int nPos = GetDirectorySeparatorPos( strModulePathName );
	if( nPos >= 0 )
	{
		strSfxFolder.ReleaseBuffer( nPos );
		strSfxName = ((const wchar_t *)strModulePathName) + nPos + 1;
		strTitle = ((const wchar_t *)strModulePathName)+nPos+1;
		if( (nPos = strTitle.ReverseFind( L'.' )) > 0 )
			strTitle.ReleaseBuffer( nPos );
		strErrorTitle = strTitle;
		strErrorTitle += GetLanguageString( STR_ERROR_SUFFIX );
		lpwszTitle = strTitle;
		lpwszErrorTitle = strErrorTitle;
#ifdef SFX_CRYPTO
		lpwszPasswordTitle = lpwszTitle;
#endif // SFX_CRYPTO
	}
#ifdef _SFX_USE_PREFIX_PLATFORM
	strOSPlatform = GetPlatformName();
#endif // _SFX_USE_PREFIX_PLATFORM
	
	if( gSfxArchive.Init(strModulePathName) == false )
	{
		SfxErrorDialog( TRUE, ERR_OPEN_ARCHIVE, (LPCWSTR)strModulePathName );
		return ERRC_OPEN_ARCHIVE;
	}

	// Read SFX config
	CSfxStringA	textConfig;
	int	result;

	gConfig.Clear();
	if( (result=LoadAndParseConfig(gSfxArchive.GetStream(),FALSE,&textConfig)) != 0 )
		return result;

#ifdef _SFX_USE_TEST
	if( nTestModeType == 0 && (lpwszValue = IsSfxSwitch( str,CMDLINE_SFXCONFIG )) != NULL )
#else
	if( (lpwszValue = IsSfxSwitch( str,CMDLINE_SFXCONFIG )) != NULL )
#endif // _SFX_USE_TEST
	{
		CSfxStringA fullCfg;
		if( ReadFullConfig( gSfxArchive.GetStream(), fullCfg ) != false && fullCfg.IsEmpty() == false )
			textConfig = fullCfg;
		if( *lpwszValue == L':' ) lpwszValue++;
		SKIP_WHITESPACES_W( lpwszValue );
		if( *lpwszValue != L'\0' )
		{
			if( SaveConfiguration( lpwszValue, textConfig ) == false )
			{
				SfxErrorDialog( FALSE, ERR_WRITE_CONFIG );
				return ERRC_CONFIG_DATA;
			}
		}
		else
		{
			if( textConfig.IsEmpty() )
			{
				SfxErrorDialog( FALSE, ERR_READ_CONFIG );
			}
			else
			{
				CSfxStringA rawCfg = textConfig;
				if( rawCfg.Len() >= 3 )
				{
					const unsigned char * pRaw = (const unsigned char *)(LPCSTR)rawCfg;
					if( pRaw[0] == 0xEF && pRaw[1] == 0xBB && pRaw[2] == 0xBF )
						rawCfg = ((LPCSTR)pRaw) + 3;
				}
				CSfxStringU strCfg = SfxMultiByteToUnicodeString( rawCfg, CP_UTF8 );
				if( strCfg.Len() > 0 && strCfg[0] == 0xFEFF )
					strCfg.Delete( 0, 1 );
				CSfxDialog_ConfigView dlg;
				dlg.ShowConfig( lpwszTitle, strCfg );
			}
		}
		return ERRC_NONE;
	}
	
	// Language strings as variables (%SfxStringNN%). 1.7.0 parity: the loop was
	// lost during the port, so resource-based dialogs kept raw placeholders
	// instead of localized button captions.
	{
		LANGSTRING * pLangString = SfxLangStrings;
		while( pLangString->id != 0 )
		{
			WCHAR wszVarName[sizeof(SFX_STRING_FORMAT)/sizeof(WCHAR)+32];
			wsprintf( wszVarName, SFX_STRING_FORMAT, pLangString->id );
			SfxAddEnvironmentVar( wszVarName, GetLanguageString(pLangString->id) );
			pLangString++;
		}
	}

	// parse command line
	gSfxArchive.SetCommandLine(str);
	if( (str=ParseCommandLineParameters()) == NULL )
		return ERR_CONFIG_CMDLINE;
SetConfigVariables();
#if defined(SFX_VOLUMES) && defined(_SFX_USE_VOLUME_NAME_STYLE)
	// Volumes in style 1 ("name.exe" + "name.001"...): the style is known only
	// after the embedded config is parsed, so attach the volumes now and re-open.
	if( nVolumeNameStyle != 0 && gSfxArchive.GetStreamsCount() <= 1 )
		gSfxArchive.Reopen( strModulePathName );
#endif // SFX_VOLUMES && _SFX_USE_VOLUME_NAME_STYLE
SfxLogInit();
	SfxConfigValidate();

#ifdef _SFX_USE_ELEVATION
    // Elevate before the archive is opened. An archive with an encrypted
    // header asks for the password inside Open(), and the elevated restart
    // starts a fresh process that would ask for it a second time.
    if( fInElevation == false && (MiscFlags&MISCFLAGS_ELEVATE) != 0 && IsRunAsAdmin() == FALSE )
    {
        SfxLogAppend( L"[elev] restart as administrator before opening the archive" );
        CSfxStringU sfxPath;
        CSfxStringU executeString;
        CSfxStringU strCmdLine = LoadQuotedString( ::GetCommandLine(), sfxPath );
        executeString = L"\"" + sfxPath + L"\" -" + CMDLINE_SFXELEVATION + L' ' + strCmdLine;
        ::SetProcessWorkingSetSize( ::GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1 );
        if( SfxExecute( executeString, SFXEXEC_RUNAS, NULL ) == FALSE )
            return ERRC_ELEVATE;
        return ERRC_NONE;
    }
#endif // _SFX_USE_ELEVATION

	// Open the archive. An encrypted header needs the password inside Open();
	// in the wizard the prompt is deferred until after the start and license
	// pages, right before the archive contents / destination folder step.
	bool fArchiveOpenDeferred = false;
	bool fArchiveOpened = false;
#ifdef SFX_CRYPTO
	bool fDeferPasswordPrompt = ( fExtractOnlyList == false &&
			GetTextConfigValue(CFG_EXTRACTONLYLIST) == NULL ) ? true : false;
#endif

    // External archive mode is loader-only:
    //   loader.exe archive.7z   (argument or drag & drop)
    //   Archive="archive.7z"    (optional fallback in loader config)
    // A normal SFX with an embedded payload must never turn a positional .7z
    // argument into the payload: that argument belongs to RunProgram.
    bool fExternalArchive = false;
    LPCWSTR lpwszArchiveCfg = GetTextConfigValue( CFG_ARCHIVE );
    bool fArchiveConfigured = ( lpwszArchiveCfg != NULL && lpwszArchiveCfg[0] != L'\0' );

    if( fArchiveConfigured == false )
    {
        // Try the embedded archive first (with the same deferred password
        // prompt as the final open below).
#ifdef SFX_CRYPTO
        if( fDeferPasswordPrompt != false )
            CSfxArchive::CPassword::SetDeferPrompt( true );
#endif
        fArchiveOpened = gSfxArchive.Open();
#ifdef SFX_CRYPTO
        if( fDeferPasswordPrompt != false )
        {
            CSfxArchive::CPassword::SetDeferPrompt( false );
            if( fArchiveOpened == false && CSfxArchive::CPassword::WasPromptDeferred() != false )
                fArchiveOpenDeferred = true;
        }
#endif
    }

    bool fEmbeddedArchive = ( fArchiveOpened != false || fArchiveOpenDeferred != false );
#ifdef SFX_CRYPTO
    // The embedded archive existed but asked for a password and was canceled:
    // still not a loader, let the normal open error path report it below.
    if( fEmbeddedArchive == false && CSfxArchive::CPassword::GetAttempts() > 0 )
        fEmbeddedArchive = true;
#endif
    if( fArchiveConfigured != false || fEmbeddedArchive == false )
    {
        CSfxStringU archivePathSrc;
        bool fArchiveFromCmdLine = false;
        // In loader mode the first positional archive argument is the payload
        // and is removed from the command line; remaining arguments stay for
        // RunProgram.
        if( SfxExtractCmdLineArchive( strCmdLine ) != false )
        {
            archivePathSrc = g_strCmdLineArchive;
            fArchiveFromCmdLine = true;
            // Rebuild the parsed command line without the archive token.
            gSfxArchive.SetCommandLine( strCmdLine );
            if( (str=ParseCommandLineParameters()) == NULL )
                return ERR_CONFIG_CMDLINE;
        }
        else if( fArchiveConfigured != false )
        {
            archivePathSrc = lpwszArchiveCfg;
            ReplaceVariables( archivePathSrc );
        }
        if( archivePathSrc.IsEmpty() == false )
        {
            CSfxStringU archivePath = archivePathSrc;
            bool fAbsolute = (archivePath.Len() > 1 && archivePath[1] == L':')
                || (archivePath.Len() > 1 && archivePath[0] == L'\\' && archivePath[1] == L'\\');
            if( fAbsolute == false && fArchiveFromCmdLine == false )
            {
                CSfxStringU strPath = strSfxFolder;
                if( strPath.Len() > 0 && strPath[strPath.Len()-1] != L'\\' )
                    strPath += L'\\';
                strPath += (LPCWSTR)archivePath;
                archivePath = strPath;
            }
            // diagnostics: any file name is accepted, so record what the loader picked
            SfxLogAppend( fArchiveFromCmdLine ? L"[loader] archive from command line:" : L"[loader] archive from config:" );
            SfxLogAppend( (LPCWSTR)archivePath );
            if( SfxFileHas7zSignature( (LPCWSTR)archivePath ) == false )
                SfxLogAppend( L"[loader] warning: file has no 7z signature" );

            if( gSfxArchive.Reopen( archivePath ) == false )
            {
                SfxErrorDialog( TRUE, ERR_OPEN_ARCHIVE, (LPCWSTR)archivePath );
                return ERRC_OPEN_ARCHIVE;
            }
            fExternalArchive = true;

#ifdef SFX_CRYPTO
            if( fDeferPasswordPrompt != false )
                CSfxArchive::CPassword::SetDeferPrompt( true );
#endif
            fArchiveOpened = gSfxArchive.Open();
#ifdef SFX_CRYPTO
            if( fDeferPasswordPrompt != false )
            {
                CSfxArchive::CPassword::SetDeferPrompt( false );
                if( fArchiveOpened == false && CSfxArchive::CPassword::WasPromptDeferred() != false )
                    fArchiveOpenDeferred = true;
            }
#endif
        }
    }

	if( fArchiveOpened == false && fArchiveOpenDeferred == false )
	{
		// report the missing volume instead of failing silently at extraction
		LPCWSTR lpwszErrorName = gSfxArchive.GetVolumeError();
		if( lpwszErrorName == NULL || lpwszErrorName[0] == L'\0' )
			lpwszErrorName = (LPCWSTR)strModulePathName;
		if( GUIMode != GUIMODE_HIDDEN )
			SfxErrorDialog( FALSE, ERR_OPEN_ARCHIVE, lpwszErrorName );
		return ERRC_OPEN_ARCHIVE;
	}
	if( fArchiveOpenDeferred == false )
	{
		{
			int nExtractOnlyListResult = DoExtractOnlyList();
			if( nExtractOnlyListResult != 0 )
				return (nExtractOnlyListResult > 0) ? ERRC_NONE : ERRC_CONFIG_DATA;
		}
		// Reinit config due possible changes in compressed version
		if( fExternalArchive == false )
		{
			gConfig.Clear();
			LoadAndParseConfig(gSfxArchive.GetStream(),NULL);
			SetConfigVariables();
		}
		// compressed config
		if( InitExtractOnlyPrefix() == false )
			return ERRC_CONFIG_DATA;
		if( strExtractOnlyPrefix.IsEmpty() == false )
		{
			SfxLogAppend( L"[extractonly] prefix:" );
			SfxLogAppend( (LPCWSTR)strExtractOnlyPrefix );
		}
		gSfxArchive.LoadAndParseCompressedConfig();
		ParseCommandLineParameters();
		SetConfigVariables();
#if defined(SFX_VOLUMES) && defined(_SFX_USE_VOLUME_NAME_STYLE)
		// VolumeNameStyle may come from the compressed config (stored inside the
		// archive): attach the volumes now and re-open the handler once.
		if( fExternalArchive == false && nVolumeNameStyle != 0 && gSfxArchive.GetStreamsCount() <= 1 )
		{
			gSfxArchive.Close();
			if( gSfxArchive.Reopen( strModulePathName ) )
				gSfxArchive.Open();
		}
#endif // SFX_VOLUMES && _SFX_USE_VOLUME_NAME_STYLE
	}

#ifdef _SFX_USE_ELEVATION
// Check elevation
	if( fInElevation == false && (MiscFlags&MISCFLAGS_ELEVATE) != 0 && IsRunAsAdmin() == FALSE )
	{
		CSfxStringU sfxPath;
		CSfxStringU executeString;
		CSfxStringU strCmdLine = LoadQuotedString( ::GetCommandLine(), sfxPath );
		executeString = L"\"" + sfxPath + L"\" -" + CMDLINE_SFXELEVATION + L' ' + strCmdLine;
		::SetProcessWorkingSetSize( ::GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1 );
		if( SfxExecute( executeString, SFXEXEC_RUNAS, NULL ) == FALSE )
			return ERRC_ELEVATE;
		return ERRC_NONE;
	}
#endif // _SFX_USE_ELEVATION

	// extra environment variables
	int		nIndex = 0;
	while( (lpwszValue = GetTextConfigValue( CFG_SETENVIRONMENT, &nIndex)) != NULL )
	{
		CSfxStringU strEnvName = lpwszValue;
		nPos = strEnvName.Find( L'=');
		if( nPos <= 0 )
			break;
		strEnvName.ReleaseBuffer( nPos );
		SfxAddEnvironmentVar( (LPCWSTR)strEnvName, lpwszValue+nPos+1 );
		nIndex++;
	}

	SetEnvironment();

	// Portable= / KeepOnError= / DataDir= (portable profile)
	if( (lpwszValue = GetTextConfigValue(CFG_PORTABLE)) != NULL && lpwszValue[0] == L'1' )
		nPortableMode = 1;
	if( (lpwszValue = GetTextConfigValue(CFG_KEEPONERROR)) != NULL && lpwszValue[0] == L'1' )
		nKeepOnError = 1;
	// PortableApp="Vendor\App" : portable mode + registry root in one line
	SfxPortableAppApply();
	if( (lpwszValue = GetTextConfigValue(CFG_DATADIR)) != NULL && lpwszValue[0] != L'\0' )
	{
		strDataDir = lpwszValue;
		ReplaceVariables( strDataDir );
	}
	// PortableApp= implies the Data folder next to the SFX; plain Portable=1
	// must not create Data unless DataDir= was explicitly configured.
	if( strPortableAppRoot.IsEmpty() == false && strDataDir.IsEmpty() != false )
	{
		strDataDir = strSfxFolder;
		if( strDataDir.IsEmpty() == false )
			strDataDir += L"\\Data";
	}
	if( strDataDir.IsEmpty() == false )
	{
		if( strDataDir[0] != L'\\' && strDataDir[1] != L':' )
			SfxMakeLongPath( strDataDir, strSfxFolder );
		else
			SfxMakeLongPath( strDataDir );
	}

	// Validate / create DataDir; fall back to %LOCALAPPDATA% or %TEMP% on
	// demand (PortableFallback=). Never prompts, always logs.
	if( nPortableMode != 0 || strDataDir.IsEmpty() == false )
	{
		if( SfxPortablePrepareDataDir() == false && nPortableMode != 0 )
			nPortableMode = 1;	// keep portable flow but without persistent storage
	}

	// LiveMode= : work on a local copy of DataDir, then sync the changes back
	SfxLiveModeBegin();
	struct SfxLiveModeScope { ~SfxLiveModeScope() { SfxLiveModeEnd(); } } liveModeScope;

	// PortableProfile= : APPDATA / LOCALAPPDATA inside the prepared DataDir
	SfxPortableProfileApply();

	// Require* : environment checks, may relaunch elevated
	{
		int nRequireResult = SfxApplyRequirements();
		if( gSfxExitRequested != false )
			return ERRC_NONE;
		if( nRequireResult != ERRC_NONE )
			return nRequireResult;
	}

	// -PortableReset : factory settings, no extraction and no RunProgram
	if( fPortableReset != false )
	{
		if( GUIMode != GUIMODE_HIDDEN && gSfxArchive.GetAssumeYes() == false )
		{
			CSfxStringU strPrompt = L"Reset the portable settings to factory defaults?";
			if( SfxBeginPrompt( lpwszTitle, (LPCWSTR)strPrompt ) == FALSE )
				return ERRC_CANCELED;
		}
		return SfxDoPortableReset();
	}

	// -RegistryRemove : portable uninstall, no extraction and no RunProgram
	if( fRegistryRemove != false )
	{
		if( GUIMode != GUIMODE_HIDDEN && gSfxArchive.GetAssumeYes() == false )
		{
			CSfxStringU strPrompt = L"Remove the portable registry entries?";
			if( SfxBeginPrompt( lpwszTitle, (LPCWSTR)strPrompt ) == FALSE )
				return ERRC_CANCELED;
		}
		return SfxDoRegistryRemove( (LPCWSTR)strRegistryRemoveList );
	}


	if( gSfxArchive.GetShowHelp() != false )
	{
		if( (lpwszValue = GetTextConfigValue(CFG_HELP_TEXT)) == NULL )
				lpwszValue = GetLanguageString( STR_DEFAULT_HELP_TEXT );
		CSfxDialog_HelpText	dlg;
		dlg.Show( SD_OK|SD_ICONINFORMATION, lpwszTitle, lpwszValue );
		return ERRC_NONE;
	}

	if( gSfxArchive.GetAssumeYes() != false )
		GUIFlags &= (~GUIFLAGS_CONFIRM_CANCEL);

	(void)CoInitialize( NULL );

	// Path to extract (portable mode always extracts to a temp folder)
	if( nPortableMode == 0 && (lpwszValue = GetTextConfigValue(CFG_INSTALLPATH)) != NULL )
	{
		extractPath = lpwszValue;
		fUseInstallPath = true;
	}

	ReplaceVariables( extractPath );

#ifdef _SFX_USE_SINGLEINSTANCE
	// Single-instance guard: only for a fixed (shared) extraction path.
	// 0 = off (default), 1 = silent exit, 2 = activate the running copy.
	if( (lpwszValue = GetTextConfigValue(CFG_SINGLEINSTANCE)) != NULL )
	{
		long nMode = StringToLong( lpwszValue );
		if( nMode > 2 ) nMode = 2;
		nSingleInstanceMode = (int)nMode;
		if( nMode > 0 && fUseInstallPath != false && extractPath.IsEmpty() == false )
		{
			if( SfxTryAcquireSingleInstance( extractPath ) == false )
			{
				if( nMode == 2 )
					SfxActivateRunningInstance( extractPath );
				return ERRC_NONE;
			}
			if( nMode == 2 )
				SfxStartInstanceWatcher( extractPath );
		}
	}
#endif // _SFX_USE_SINGLEINSTANCE

#ifdef _SFX_USE_BEGINPROMPTTIMEOUT
	if( (lpwszValue = GetTextConfigValue( CFG_BEGINPROMPTTIMEOUT)) != NULL )
		BeginPromptTimeout = StringToLong( lpwszValue );
#endif // _SFX_USE_BEGINPROMPTTIMEOUT

#ifdef _SFX_USE_TEST
	if( TSD_Flags.IsEmpty() == false )
	{
		return TestSfxDialogs();
	}
	if( nTestModeType == TMT_DIALOGS_TO_STDOUT )
	{
		return TestSfxDialogsToStdout();
	}
#endif // _SFX_USE_TEST

#ifdef _SFX_USE_CONFIG_EARLY_EXECUTE
	#if defined(_SFX_USE_ENVIRONMENT_VARS) && defined(_SFX_USE_SFXAPI)
		SfxAddEnvironmentVarInternal( SFX_ENV_VAR_APIPATH, L"", false );
		SetEnvironment();
	#endif // defined(_SFX_USE_ENVIRONMENT_VARS) && defined(_SFX_USE_SFXAPI)
	if( GetTextConfigValue(CFG_EXECUTE_ON_LOAD) != NULL && gSfxArchive.GetNoRun() == false )
	{
		#if defined(_SFX_USE_ENVIRONMENT_VARS) && defined(_SFX_USE_SFXAPI)
			SfxAddEnvironmentVarInternal( SFX_ENV_VAR_APIPATH, gSfxApi.GetDirectory(), false );
			SetEnvironment();
		#endif // defined(_SFX_USE_ENVIRONMENT_VARS) && defined(_SFX_USE_SFXAPI)
		ExecuteBatch( CFG_EXECUTE_ON_LOAD, SFX_ON_LOAD_DIR, L"", CSfxStringU(L""), L"" );
	}
#endif // _SFX_USE_CONFIG_EARLY_EXECUTE

	// KillProcess= : close running copies before extraction
	if( gSfxArchive.GetNoRun() == false )
	{
		int nKillResult = SfxApplyKillProcess();
		if( nKillResult != ERRC_NONE )
			return nKillResult;
	}

#ifdef _SFX_USE_SFXAPI
	gSfxArchive.HidePrepareDialog();
#endif // _SFX_USE_SFXAPI
#ifdef _DEBUG
	DWORD dwTime = ::GetTickCount()-dwStartTime;
	CHAR msg[128];
	wsprintfA( msg, "Time: %u msec", dwTime );
	::MessageBoxA( NULL, msg, "Time", MB_OK );
#endif // -DEBUG
	// ShowLanguage=1 : choose the installer UI language before the first page
	bool fHasLanguagePage = false;
	if( gSfxArchive.GetAssumeYes() == false && g_fSfxLangForced == false &&
			(lpwszValue = GetTextConfigValue(CFG_SHOWLANGUAGE)) != NULL && lpwszValue[0] == L'1' )
		fHasLanguagePage = true;
Loc_Language:
	if( fHasLanguagePage != false )
	{
		g_fSfxWizardPageBack = FALSE;
		LPCWSTR lpwszLangTitle = GetTextConfigValue( CFG_LANGUAGETITLE );
		if( lpwszLangTitle == NULL || lpwszLangTitle[0] == L'\0' )
			lpwszLangTitle = GetLanguageString( STR_LANGUAGE_TITLE );
		LPCWSTR lpwszLangText = GetTextConfigValue( CFG_LANGUAGETEXT );
		if( lpwszLangText == NULL || lpwszLangText[0] == L'\0' )
			lpwszLangText = GetLanguageString( STR_LANGUAGE_TEXT );
		if( SfxLanguageDialog( lpwszLangTitle, lpwszLangText ) == FALSE )
			return ERRC_CANCELED;
		DWORD dwSelectedLang = g_dwSfxSelectedLanguage;
		if( dwSelectedLang > 0 && dwSelectedLang <= 0xffff )
		{
			SfxRefreshUiLanguage( (LANGID)dwSelectedLang );
			g_fSfxLangForced = true;
			lpwszErrorTitle = GetLanguageString( STR_ERROR_TITLE );
#ifdef _SFX_USE_WARNINGS
			lpwszWarningTitle = GetLanguageString( STR_WARNING_TITLE );
#endif
			lpwszTitle = GetLanguageString( STR_TITLE );
			lpwszExtractTitle = GetLanguageString( STR_EXTRACT_TITLE );
			lpwszExtractPathTitle = GetLanguageString( STR_EXTRACT_PATH_TITLE );
			lpwszExtractPathText = GetLanguageString( STR_EXTRACT_PATH_TEXT );
			lpwszCancelPrompt = GetLanguageString( STR_CANCEL_PROMPT );
#ifdef SFX_CRYPTO
			lpwszPasswordTitle = NULL;
			lpwszPasswordText = NULL;
#endif
			if( fExternalArchive == false )
			{
				gConfig.Clear();
				LoadAndParseConfig( gSfxArchive.GetStream(), NULL );
				SetConfigVariables();
				if( fArchiveOpenDeferred == false )
					gSfxArchive.LoadAndParseCompressedConfig();
				ParseCommandLineParameters();
				SetConfigVariables();
			}
		}
	}

	// Which pre-install wizard pages are configured (needed for "Back")
	bool fHasBeginPage = false;
	bool fHasLicensePage = false;
	bool fHasContentsPage = false;
	bool fHasComponentsPage = false;
	bool fHasStartMenuPage = false;
	bool fComponentsLoaded = false;
	bool fDestinationPageShown = false;
	bool fRebootRequested = false;
	{
		LPCWSTR lpwszCheck;
		if( (lpwszCheck = GetTextConfigValue(CFG_BEGINPROMPT)) != NULL && lpwszCheck[0] != L'\0' )
			fHasBeginPage = true;
		if( (lpwszCheck = GetTextConfigValue(CFG_LICENSETEXT)) != NULL && lpwszCheck[0] != L'\0' )
			fHasLicensePage = true;
		if( (lpwszCheck = GetTextConfigValue(CFG_SHOWCONTENTS)) != NULL && lpwszCheck[0] == L'1' )
			fHasContentsPage = true;
		if( (lpwszCheck = GetTextConfigValue(CFG_SHOWCOMPONENTS)) != NULL && lpwszCheck[0] == L'1' )
			fHasComponentsPage = true;
		if( (lpwszCheck = GetTextConfigValue(CFG_SHOWSTARTMENU)) != NULL && lpwszCheck[0] == L'1' )
			fHasStartMenuPage = true;
	}
#ifdef _SFX_CLASSIC
	// the classic (7zSFXTools) build has no components/start-menu wizard pages;
	// the language, welcome, license, password, contents and folder pages are regular dialogs
	fHasComponentsPage = false;
	fHasStartMenuPage = false;
#endif

	// Begin prompt
Loc_BeginPrompt:
	g_fSfxWizardPageBack = ( fHasLanguagePage != false ) ? TRUE : FALSE;
	if( (lpwszValue = GetTextConfigValue(CFG_BEGINPROMPT)) != NULL )
	{
		if( gSfxArchive.GetAssumeYes() == false )
		{
			if( SfxBeginPrompt( lpwszTitle, lpwszValue ) == FALSE )
			{
				if( fUseBackward != false && g_fSfxWizardPageBack != FALSE )
					goto Loc_Language;
				return ERRC_CANCELED;
			}
			if( GetKeyState(VK_SHIFT)&0x8000 )
			{
				gSfxArchive.SetAutoInstall(true);
				gSfxArchive.SetAssumeYes(true);
			}
#ifdef _SFX_USE_BEGINPROMPTTIMEOUT
			if( CSfxDialog::IsTimedOut() != FALSE )
				GUIFlags &= ~GUIFLAGS_EXTRACT_PATH2;
#endif // _SFX_USE_BEGINPROMPTTIMEOUT
		}
	}

Loc_License:
	// License= : optional agreement/description page before the extraction
	if( gSfxArchive.GetAssumeYes() == false &&
			(lpwszValue = GetTextConfigValue( CFG_LICENSETEXT )) != NULL &&
			lpwszValue[ 0 ] != L'\0' )
	{
		g_fSfxWizardPageBack = ( fHasBeginPage != false || fHasLanguagePage != false ) ? TRUE : FALSE;
		if( SfxLicenseDialog( lpwszValue ) == FALSE )
		{
			if( fUseBackward != false && g_fSfxWizardPageBack != FALSE )
			{
				if( fHasBeginPage != false )
					goto Loc_BeginPrompt;
				if( fHasLanguagePage != false )
					goto Loc_Language;
			}
			return ERRC_CANCELED;
		}
	}
	// Archive with an encrypted header could not be opened before the wizard
	// pages: ask for the password here, after the start/license pages and
	// before the archive contents and the destination folder pages.
	if( fArchiveOpenDeferred != false )
	{
		g_fSfxWizardPageBack = ( fHasLicensePage != false || fHasBeginPage != false ||
				fHasLanguagePage != false ) ? TRUE : FALSE;
#ifdef SFX_CRYPTO
		CSfxArchive::CPassword::SetValidateProc( SfxValidateOpenPassword );
		BOOL fPasswordOk = CSfxArchive::CPassword::ShowDialog();
		CSfxArchive::CPassword::SetValidateProc( NULL );
#else
		BOOL fPasswordOk = FALSE;
#endif
		if( fPasswordOk == FALSE )
		{
			if( fUseBackward != false && g_fSfxWizardPageBack != FALSE )
			{
				if( fHasLicensePage != false )
					goto Loc_License;
				if( fHasBeginPage != false )
					goto Loc_BeginPrompt;
				if( fHasLanguagePage != false )
					goto Loc_Language;
			}
			return ERRC_CANCELED;
		}
		if( gSfxArchive.Open() == false )
		{
			LPCWSTR lpwszErrorName = gSfxArchive.GetVolumeError();
			if( lpwszErrorName == NULL || lpwszErrorName[0] == L'\0' )
				lpwszErrorName = (LPCWSTR)strModulePathName;
			if( GUIMode != GUIMODE_HIDDEN )
				SfxErrorDialog( FALSE, ERR_OPEN_ARCHIVE, lpwszErrorName );
			return ERRC_OPEN_ARCHIVE;
		}
		fArchiveOpenDeferred = false;
		{
			int nExtractOnlyListResult = DoExtractOnlyList();
			if( nExtractOnlyListResult != 0 )
				return (nExtractOnlyListResult > 0) ? ERRC_NONE : ERRC_CONFIG_DATA;
		}
		if( fExternalArchive == false )
		{
			gConfig.Clear();
			LoadAndParseConfig(gSfxArchive.GetStream(),NULL);
			SetConfigVariables();
		}
		if( InitExtractOnlyPrefix() == false )
			return ERRC_CONFIG_DATA;
		if( strExtractOnlyPrefix.IsEmpty() == false )
		{
			SfxLogAppend( L"[extractonly] prefix:" );
			SfxLogAppend( (LPCWSTR)strExtractOnlyPrefix );
		}
		gSfxArchive.LoadAndParseCompressedConfig();
		ParseCommandLineParameters();
		SetConfigVariables();
#if defined(SFX_VOLUMES) && defined(_SFX_USE_VOLUME_NAME_STYLE)
		if( fExternalArchive == false && nVolumeNameStyle != 0 && gSfxArchive.GetStreamsCount() <= 1 )
		{
			gSfxArchive.Close();
			if( gSfxArchive.Reopen( strModulePathName ) )
				gSfxArchive.Open();
		}
#endif // SFX_VOLUMES && _SFX_USE_VOLUME_NAME_STYLE
		// the compressed config may add pages: refresh the wizard page flags
		{
			LPCWSTR lpwszCheck;
			fHasContentsPage = false;
			if( (lpwszCheck = GetTextConfigValue(CFG_SHOWCONTENTS)) != NULL && lpwszCheck[0] == L'1' )
				fHasContentsPage = true;
			fHasComponentsPage = false;
			if( (lpwszCheck = GetTextConfigValue(CFG_SHOWCOMPONENTS)) != NULL && lpwszCheck[0] == L'1' )
				fHasComponentsPage = true;
			fHasStartMenuPage = false;
			if( (lpwszCheck = GetTextConfigValue(CFG_SHOWSTARTMENU)) != NULL && lpwszCheck[0] == L'1' )
				fHasStartMenuPage = true;
#ifdef _SFX_CLASSIC
			fHasComponentsPage = false;
			fHasStartMenuPage = false;
#endif
			fComponentsLoaded = false;
		}
	}
#ifdef SFX_CRYPTO
	// Data-encrypted archive (header readable): ask for the password here too,
	// before the contents / destination pages, so extraction never prompts.
	if( CSfxArchive::CPassword::IsDefined() == false &&
			CSfxArchive::CPassword::IsAuthorCodeDefined() == false &&
			gSfxArchive.IsEncrypted() != false )
	{
		g_fSfxWizardPageBack = ( fHasLicensePage != false || fHasBeginPage != false ||
				fHasLanguagePage != false ) ? TRUE : FALSE;
		CSfxArchive::CPassword::SetValidateProc( SfxValidateDataPassword );
		BOOL fPasswordOk = CSfxArchive::CPassword::ShowDialog();
		CSfxArchive::CPassword::SetValidateProc( NULL );
		if( fPasswordOk == FALSE )
		{
			if( fUseBackward != false && g_fSfxWizardPageBack != FALSE )
			{
				if( fHasLicensePage != false )
					goto Loc_License;
				if( fHasBeginPage != false )
					goto Loc_BeginPrompt;
				if( fHasLanguagePage != false )
					goto Loc_Language;
			}
			return ERRC_CANCELED;
		}
	}
#endif // SFX_CRYPTO
	// Start Menu folder default (also used by Shortcut entries)
	strStartMenuFolder.Empty();
	if( (lpwszValue = GetTextConfigValue( CFG_STARTMENUFOLDER )) != NULL )
	{
		strStartMenuFolder = lpwszValue;
		ReplaceVariablesEx( strStartMenuFolder );
		strStartMenuFolder.Trim();
	}
if( strStartMenuFolder.IsEmpty() != false && lpwszTitle != NULL )
			strStartMenuFolder = lpwszTitle;
	// StartMenuFolderChecked=1|0 : the "create a Start Menu folder" check box
	g_fStartMenuFolderChecked = true;
	if( (lpwszValue = GetTextConfigValue( CFG_STARTMENUFOLDERCHECKED )) != NULL &&
			lpwszValue[0] == L'0' )
		g_fStartMenuFolderChecked = false;
	// DesktopShortcut=... and DesktopShortcutChecked=1|0
	g_fDesktopShortcutChecked = true;
	lpwszValue = GetTextConfigValue( CFG_DESKTOPSHORTCUT );
	if( lpwszValue == NULL || lpwszValue[0] == L'\0' )
		g_fDesktopShortcutChecked = false;
	else if( ( lpwszValue = GetTextConfigValue( CFG_DESKTOPSHORTCUTCHECKED ) ) != NULL &&
			lpwszValue[0] == L'0' )
		g_fDesktopShortcutChecked = false;
Loc_Components:
	if( fComponentsLoaded == false )
	{
#ifdef _SFX_USE_EXTRACT_MASK
		SfxComponentsLoad();
#endif // _SFX_USE_EXTRACT_MASK
		fComponentsLoaded = true;
	}
	// ShowComponents=1 : optional components based on ExtractMask
	if( gSfxArchive.GetAssumeYes() == false && fHasComponentsPage != false &&
			(lpwszValue = GetTextConfigValue( CFG_SHOWCOMPONENTS )) != NULL &&
			lpwszValue[ 0 ] == L'1' )
	{
		g_fSfxWizardPageBack = ( fHasLicensePage != false || fHasBeginPage != false ||
				fHasLanguagePage != false ) ? TRUE : FALSE;
		LPCWSTR lpwszCompTitle = GetTextConfigValue( CFG_COMPONENTSTITLE );
		if( lpwszCompTitle == NULL || lpwszCompTitle[0] == L'\0' )
			lpwszCompTitle = GetLanguageString( STR_COMPONENTS_TITLE );
		LPCWSTR lpwszCompText = GetTextConfigValue( CFG_COMPONENTSTEXT );
		if( lpwszCompText == NULL || lpwszCompText[0] == L'\0' )
			lpwszCompText = GetLanguageString( STR_COMPONENTS_TEXT );
		if( SfxComponentsDialog( lpwszCompTitle, lpwszCompText ) == FALSE )
		{
			if( fUseBackward != false && g_fSfxWizardPageBack != FALSE )
			{
				if( fHasLicensePage != false )
					goto Loc_License;
				if( fHasBeginPage != false )
					goto Loc_BeginPrompt;
				if( fHasLanguagePage != false )
					goto Loc_Language;
			}
			return ERRC_CANCELED;
		}
#ifdef _SFX_USE_EXTRACT_MASK
		SfxComponentsRefreshDependencies();
#endif // _SFX_USE_EXTRACT_MASK
	}
Loc_Contents:
	// ShowContents=1 : list what is inside the archive before the extraction
	if( gSfxArchive.GetAssumeYes() == false &&
			(lpwszValue = GetTextConfigValue( CFG_SHOWCONTENTS )) != NULL &&
			lpwszValue[ 0 ] == L'1' )
	{
		g_fSfxWizardPageBack = ( fHasComponentsPage != false || fHasLicensePage != false ||
				fHasBeginPage != false || fHasLanguagePage != false ) ? TRUE : FALSE;
		if( SfxContentsDialog() == FALSE )
		{
			if( fUseBackward != false && g_fSfxWizardPageBack != FALSE )
			{
				if( fHasComponentsPage != false )
					goto Loc_Components;
				if( fHasLicensePage != false )
					goto Loc_License;
				if( fHasBeginPage != false )
					goto Loc_BeginPrompt;
				if( fHasLanguagePage != false )
					goto Loc_Language;
			}
			return ERRC_CANCELED;
		}
	}
	// check autoinstall
	CSfxStringU	executeName;
	if( gSfxArchive.GetAutoInstall() != false )
	{
		LPCWSTR p1 = gSfxArchive.GetBatchInstall();
		do {
			executeName = CFG_AUTOINSTALL;
			executeName += *p1;
			if( GetTextConfigValue( executeName ) == NULL )
			{
				// auto install command not found
				SfxErrorDialog( FALSE, ERR_AUTOINSTALL_NOTFOUND, (LPCWSTR)executeName );
				return ERRC_BAD_AUTOINSTALL;
			}
			p1++;
		} while( (*p1 >= L'0' && *p1 <= L'9') ||
				 (*p1 >= L'a' && *p1 <= L'z') ||
				 (*p1 >= L'A' && *p1 <= L'Z') );
		executeName = CFG_AUTOINSTALL;
	}

	bool fUseExecuteFile = false;
	// check for 'ExecuteFile' (only if no 'autoinstall' commands)
	if( executeName.IsEmpty() != false && GetTextConfigValue( CFG_EXECUTEFILE ) != NULL )
	{
		executeName = CFG_EXECUTEFILE;
		fUseExecuteFile = true;
	}
	// if no 'ExecuteFile' - try 'RunProgram'
	if( executeName.IsEmpty() != false && GetTextConfigValue( CFG_RUNPROGRAM ) != NULL )
		executeName = CFG_RUNPROGRAM;

	// Path to extract
Loc_Destination:
	if( gSfxArchive.GetAutoInstall() == false && gSfxArchive.GetAssumeYes() == false &&
			(GUIFlags&(GUIFLAGS_EXTRACT_PATH2|GUIFLAGS_EXTRACT_PATH1)) == GUIFLAGS_EXTRACT_PATH2 )
	{
		fDestinationPageShown = true;
		g_fSfxWizardPageBack = ( fHasContentsPage != false || fHasComponentsPage != false ||
				fHasLicensePage != false || fHasBeginPage != false ||
				fHasLanguagePage != false ) ? TRUE : FALSE;
		if( SfxExtractPathDialog( lpwszExtractPathTitle, lpwszExtractPathText ) == FALSE )
		{
			if( fUseBackward != false && g_fSfxWizardPageBack != FALSE )
			{
				if( fHasContentsPage != false )
					goto Loc_Contents;
				if( fHasComponentsPage != false )
					goto Loc_Components;
				if( fHasLicensePage != false )
					goto Loc_License;
				if( fHasBeginPage != false )
					goto Loc_BeginPrompt;
				if( fHasLanguagePage != false )
					goto Loc_Language;
			}
			return ERRC_CANCELED;
		}
	}
	// "All users" was selected in the destination page: restart elevated and
	// remember the chosen scope and destination folder.
	if( g_fInstallScopeEnabled != false && g_fInstallMachine != false &&
			SfxEnvIsElevated() == FALSE )
	{
		CSfxStringU strExtra = L"-InstallScope=machine -InstallPath=\"";
		strExtra += extractPath;
		strExtra += L"\"";
		if( SfxRelaunchElevatedExtra( (LPCWSTR)strExtra ) == FALSE )
		{
			// the UAC prompt was cancelled: keep the installer open and go back
			// to the destination page so the user can pick another scope
			if( GUIMode == GUIMODE_HIDDEN )
				return ERRC_NONE;
			CSfxDialog_Warning dlgWarning;
			dlgWarning.Show( SD_OK | SD_ICONWARNING, lpwszWarningTitle,
					GetLanguageString( STR_ELEVATION_CANCELLED ), NULL );
			goto Loc_Destination;
		}
		return ERRC_NONE;
	}

Loc_StartMenu:
	if( gSfxArchive.GetAutoInstall() == false && gSfxArchive.GetAssumeYes() == false &&
			fHasStartMenuPage != false &&
			(lpwszValue = GetTextConfigValue( CFG_SHOWSTARTMENU )) != NULL &&
			lpwszValue[ 0 ] == L'1' )
	{
		g_fSfxWizardPageBack = ( fDestinationPageShown != false ||
				fHasContentsPage != false || fHasComponentsPage != false ||
				fHasLicensePage != false || fHasBeginPage != false ||
				fHasLanguagePage != false ) ? TRUE : FALSE;
		LPCWSTR lpwszSMTitle = GetTextConfigValue( CFG_STARTMENUTITLE );
		if( lpwszSMTitle == NULL || lpwszSMTitle[0] == L'\0' )
			lpwszSMTitle = GetLanguageString( STR_STARTMENU_TITLE );
		LPCWSTR lpwszSMText = GetTextConfigValue( CFG_STARTMENUTEXT );
		if( lpwszSMText == NULL || lpwszSMText[0] == L'\0' )
			lpwszSMText = GetLanguageString( STR_STARTMENU_TEXT );
		if( SfxStartMenuDialog( lpwszSMTitle, lpwszSMText ) == FALSE )
		{
			if( fUseBackward != false && g_fSfxWizardPageBack != FALSE )
			{
				if( fDestinationPageShown != false )
					goto Loc_Destination;
				if( fHasContentsPage != false )
					goto Loc_Contents;
				if( fHasComponentsPage != false )
					goto Loc_Components;
				if( fHasLicensePage != false )
					goto Loc_License;
				if( fHasBeginPage != false )
					goto Loc_BeginPrompt;
				if( fHasLanguagePage != false )
					goto Loc_Language;
			}
			return ERRC_CANCELED;
		}
	}
	g_fSfxWizardPageBack = FALSE;

	// 
		if( g_fInstallScopeEnabled != false && extractPath.IsEmpty() != false && nPortableMode == 0 )
	{
		extractPath = SfxInstallDefaultDir( g_fInstallMachine != false );
		fUseInstallPath = true;
	}
	if( extractPath.IsEmpty() != false )
	{
		// create temp path
		extractPath = CreateTempName( L"" );
		fUseInstallPath = false;
	}
	else
	{
		CSfxStringU tmp = extractPath;
		ReplaceVariables( tmp );
		if( tmp.IsEmpty() == false )
			extractPath = tmp;
		fUseInstallPath = true;
	}

	if( extractPath[extractPath.Len()-1] == L'\\' || extractPath[extractPath.Len()-1] == L'/' )
	{
		extractPath.ReleaseBuffer( extractPath.Len()-1 );
	}

	// relative InstallPath is resolved against the module folder
	SfxMakeLongPath( extractPath, strSfxFolder );

	if( gSfxArchive.GetAssumeYes() != false )
		MiscFlags |= MISCFLAGS_NO_CHECK_DISK_FREE | MISCFLAGS_NO_CHECK_RAM;
#ifdef _SFX_USE_CONFIG_EARLY_EXECUTE
	CSfxStringU strPreExtract = CFG_PREEXTRACT;
	strPreExtract += *gSfxArchive.GetBatchInstall();
	if( GetTextConfigValue(strPreExtract) != NULL && gSfxArchive.GetNoRun() == false )
	{
		#if defined(_SFX_USE_ENVIRONMENT_VARS) && defined(_SFX_USE_SFXAPI)
			SfxAddEnvironmentVarInternal( SFX_ENV_VAR_APIPATH, gSfxApi.GetDirectory(), false );
			SetEnvironment();
		#endif // defined(_SFX_USE_ENVIRONMENT_VARS) && defined(_SFX_USE_SFXAPI)
		ExecuteBatch( CFG_PREEXTRACT, SFX_ON_LOAD_DIR, gSfxArchive.GetBatchInstall(), CSfxStringU(L""), L"" );
	}
#endif // _SFX_USE_CONFIG_EARLY_EXECUTE

	// KillProcess= : close running copies before extraction
	if( gSfxArchive.GetNoRun() == false )
	{
		int nKillResult = SfxApplyKillProcess();
		if( nKillResult != ERRC_NONE )
			return nKillResult;
	}

	// PayloadCRC= self-check: abort before extracting if the 7z data block is corrupted
	if( CheckPayloadCRC() == false )
	{
		::SfxLogAppend( L"[crc] MISMATCH" );
		if( GUIMode != GUIMODE_HIDDEN )
			SfxErrorDialog( FALSE, ERR_7Z_CRC_ERROR );
		return ERRC_EXTRACT;
	}

#ifdef _SFX_USE_TEST
	HRESULT hrStatus;
	if( TSD_ExtractTimeout == 0 )
		hrStatus = ExtractArchive( extractPath );
	else
	{
		if( ExtractDialog() != FALSE )
			hrStatus = S_OK;
		else
			hrStatus = E_FAIL;
	}
#else
	// RetryAttempts= : allow N retries when extraction fails (transient lock/AV)
	LPCWSTR lpwszRetry = GetTextConfigValue( CFG_RETRYATTEMPTS );
	nRetryAttempts = (lpwszRetry != NULL) ? _wtoi( lpwszRetry ) : 0;
	if( nRetryAttempts < 0 ) nRetryAttempts = 0;
	HRESULT hrStatus = ExtractArchive( extractPath );
	int nTry = 0;
	while( hrStatus != S_OK && nTry < nRetryAttempts )
	{
		SfxLogAppend( L"[extract] retry" );
		::Sleep( 300 );
		SfxCleanup();
		hrStatus = ExtractArchive( extractPath );
		nTry++;
	}
#endif // _SFX_USE_TEST

	// delete temporary folder
	if( hrStatus != S_OK )
	{
		SfxLogAppend( L"[extract] FAILED" );
		if( nKeepOnError == 0 ) SfxCleanup();
		return ERRC_EXTRACT;
	}
	SfxLogAppend( L"[extract] OK" );

	// RegistryRestore= snapshot must capture the state BEFORE our writes
	if( gSfxArchive.GetNoRun() == false )
	{
		// a crashed run may have left its snapshot on disk
		SfxRegRestorePending();
		SfxLockPortableData();
		SfxRegSnapshotConfig();
		SfxRegDeltaCapture();
		SfxRegImportConfig();
		SfxRegLoadConfig();
		int nRegistryResult = SfxRegApplyConfig();
		if( nRegistryResult != ERRC_NONE )
		{
			if( nKeepOnError == 0 ) SfxCleanup();
			return nRegistryResult;
		}
		SfxPortableDataOverlay( false );
		SfxApplyLinkDir();
		SfxApplyPathRestoreCapture();
		SfxApplyIniWrite();
#if defined(_SFXTOOLS) || defined(_SFX_USE_UNINSTALL)
	SfxUninstallPrepare();
#endif
	}

	//
	SetEnvironment();

	// Move= / Copy= : file operations inside the extracted tree
	if( gSfxArchive.GetNoRun() == false || fUseInstallPath == false )
	{
		int nFileOpsResult = SfxApplyMove();
		if( nFileOpsResult == ERRC_NONE )
			nFileOpsResult = SfxApplyCopy();
		if( nFileOpsResult != ERRC_NONE )
		{
			if( nKeepOnError == 0 ) SfxCleanup();
			return nFileOpsResult;
		}
	}

	// Env=/EnvUnset=/TempDir= ; registry and path features need a finished program
	SfxApplyEnvironment();
	gSfxForceWait = ( GetTextConfigValue( CFG_REGISTRYSAVE ) != NULL ||
			GetTextConfigValue( CFG_REGISTRYRESTORE ) != NULL ||
			GetTextConfigValue( CFG_REGISTRYCLEANUP ) != NULL ||
			GetTextConfigValue( CFG_PATHRESTORE ) != NULL ||
			GetTextConfigValue( CFG_REGISTRYDELTA ) != NULL );
	// WaitWindow= : small message while external programs run
	bool fWaitWindow = false;
	if( (lpwszValue = GetTextConfigValue( CFG_WAITWINDOW )) != NULL && lpwszValue[0] != L'\0' &&
			(gSfxArchive.GetNoRun() == false || fUseInstallPath == false) )
	{
		CSfxStringU strWaitText = lpwszValue;
		ReplaceVariablesEx( strWaitText );
		if( strWaitText.IsEmpty() == false )
		{
			SfxWaitWindowShow( (LPCWSTR)strWaitText );
			fWaitWindow = true;
		}
	}

	if( gSfxArchive.GetNoRun() == false || fUseInstallPath == false )
	{
		// execute program
		CSfxStringU	ustrDirPrefix;
		CSfxStringU	ustrRunProgram;
		if( gSfxArchive.GetAutoInstall() == false )
			GetConfigDirectory( ustrDirPrefix );

		if( executeName.IsEmpty() != false )
		{
			if( fUseInstallPath == false )
			{
				lpwszValue = L"setup.exe";
				ustrRunProgram = extractPath + L"\\" + lpwszValue;
				if( ::GetFileAttributes( ustrRunProgram ) == (DWORD)-1 )
				{
					// nothing to execute
					SfxLogAppend( L"[run] setup.exe not found" );
					if( nKeepOnError == 0 ) SfxCleanup();
					SfxErrorDialog( FALSE, ERR_NO_SETUP_EXE );
					return ERRC_NOTHING_TO_EXECUTE;
				}
				SfxLogAppend( L"[run] executing setup.exe" );
				ExecuteConfigProgram( CSfxStringU(lpwszValue), extractPath, fUseExecuteFile, ustrDirPrefix, str );
			}
		}
		else
		{
			SfxLogAppend( L"[run] executing batch" );
			ExecuteBatch( executeName, extractPath, gSfxArchive.GetBatchInstall(), ustrDirPrefix, str );
		}

		// CheckExitCode= : a failed program makes the whole installation fail
		if( nExecError != 0 && nCheckExitCode != 0 )
		{
			if( fWaitWindow != false )
				SfxWaitWindowHide();
			if( nKeepOnError == 0 ) SfxCleanup();
			return ERRC_EXECUTE;
		}
	
#ifdef _SFX_USE_TEST
		if( nTestModeType == 0 )
		{
#endif // _SFX_USE_TEST
				// WaitProcess= / PathRestore= : after the program exits
		SfxApplyWaitProcess();
		SfxApplyPathRestoreRevert();

// create shortcuts
#define SH_TEST
		SetEnvironment();
		ProcessPostExecuteSub( PostExecute_Shortcut, CFG_SHORTCUT, gSfxArchive.GetBatchInstall(), ShortcutDefault );

		// optional desktop shortcut (also registered in the uninstall manifest)
		if( g_fDesktopShortcutChecked != false )
		{
			if( ( lpwszValue = GetTextConfigValue( CFG_DESKTOPSHORTCUT ) ) != NULL &&
					lpwszValue[0] != L'\0' )
				PostExecute_Shortcut( lpwszValue );
		}
#if defined(_SFXTOOLS) || defined(_SFX_USE_UNINSTALL)
		SfxCreateUninstallShortcut();
#endif

		::SetCurrentDirectory( strSfxFolder );
		ProcessPostExecuteSub( PostExecute_Delete, CFG_DELETE, gSfxArchive.GetBatchInstall(), DeleteDefault );

		// RunAfter= : post-setup command, runs last while the extract folder exists
		if( (lpwszValue = GetTextConfigValue( CFG_RUNAFTER )) != NULL && lpwszValue[0] != L'\0' &&
				gSfxArchive.GetNoRun() == false )
		{
			CSfxStringU strAfter = lpwszValue;
			CSfxStringU ustrNoDirPrefix;
			ExecuteConfigProgram( strAfter, extractPath, false, ustrNoDirPrefix, L"" );
		}

				if( GetTextConfigValue( CFG_SYSTEMREFRESH ) != NULL )
			SfxApplySystemRefresh();

// portable registry: save user data, clean up and restore captured keys
		if( GetTextConfigValue( CFG_REGISTRYCLEANUP ) != NULL ||
				GetTextConfigValue( CFG_REGISTRYRESTORE ) != NULL ||
				GetTextConfigValue( CFG_REGISTRYSAVE ) != NULL ||
				GetTextConfigValue( CFG_REGISTRYDELTA ) != NULL ||
				nPortableMode != 0 )
		{
			if( gPortableReadOnly == false )
			{
				SfxPortableDataOverlay( true );
				SfxRegSaveConfig();
				SfxRegExportConfig();
				SfxRegDeltaApply();
				SfxRegCleanupConfig();
				SfxRegRestoreConfig();
			}
			SfxReleasePortableLock();
		}
		SfxCleanup();
#ifdef _SFX_USE_TEST
		}
#endif // _SFX_USE_TEST
	}
	if( fWaitWindow != false )
		SfxWaitWindowHide();
	if( FinishMessage == -1 && gSfxArchive.GetAssumeYes() == false )
	{
			FinishMessage = 1;
	}
	if( FinishMessage > 0 && (lpwszValue = GetTextConfigValue( CFG_FINISHMESSAGE )) != NULL )
	{
		if( FinishMessage > FINISHMESSAGE_MAX_TIMEOUT )
			FinishMessage = FINISHMESSAGE_MAX_TIMEOUT;
		CSfxDialog_FinishMessage	dlg;
		dlg.Show( SD_OK|SD_ICONINFORMATION, lpwszTitle, lpwszValue );
		::SfxLogAppend( dlg.IsRunOnFinishChecked() != FALSE ? L"[run] on finish: checked" : L"[run] on finish: unchecked" );
		if( dlg.IsRebootChecked() != FALSE )
		{
			if( SfxConfirmDialog( GetLanguageString( STR_REBOOT_CONFIRM ) ) != FALSE )
			{
				fRebootRequested = true;
				SfxLogAppend( L"[reboot] confirmed" );
			}
			else
				SfxLogAppend( L"[reboot] declined" );
		}
		// ReadMe= : open the readme file from the installation folder
		if( dlg.IsReadMeChecked() != FALSE )
		{
			lpwszValue = GetTextConfigValue( CFG_README );
			if( lpwszValue != NULL && lpwszValue[0] != L'\0' )
			{
				CSfxStringU strReadMe = lpwszValue;
				ReplaceVariablesEx( strReadMe );
				ExpandEnvironmentStrings( strReadMe );
				if( strReadMe.Find( L'\\' ) < 0 && strReadMe.Find( L'/' ) < 0 &&
						strReadMe.Find( L':' ) < 0 && extractPath.IsEmpty() == false )
				{
					CSfxStringU strFull = extractPath;
					strFull += L'\\';
					strFull += strReadMe;
					strReadMe = strFull;
				}
				CSfxStringU strReadMeCmd = L"\"";
				strReadMeCmd += strReadMe;
				strReadMeCmd += L"\"";
				SfxLogAppend( L"[readme] open" );
				SfxExecute( (LPCWSTR)strReadMeCmd, SFXEXEC_NOWAIT, extractPath );
			}
		}
		// VisitSiteChecked= : "visit the author's website" checkbox opens HomePageUrl
		if( dlg.IsVisitSiteChecked() != FALSE )
		{
			lpwszValue = GetTextConfigValue( CFG_HOMEPAGEURL );
			if( lpwszValue != NULL && lpwszValue[0] != L'\0' )
			{
				CSfxStringU strUrl = lpwszValue;
				ReplaceVariablesEx( strUrl );
				strUrl.Trim();
				if( strUrl.IsEmpty() == false )
				{
					SfxLogAppend( L"[visit] open home page" );
					SfxOpenUrl( (LPCWSTR)strUrl );
				}
			}
		}
		// RunOnFinish= : independent command, run only if the user kept the checkbox
		if( dlg.IsRunOnFinishChecked() != FALSE )
		{
			lpwszValue = GetTextConfigValue( CFG_RUNONFINISH );
			if( lpwszValue != NULL && lpwszValue[0] != L'\0' )
			{
				CSfxStringU strRunOnFinish = lpwszValue;
				CSfxStringU ustrNoDirPrefix;
				ExecuteConfigProgram( strRunOnFinish, extractPath, false, ustrNoDirPrefix, L"" );
			}
		}
	}

	// self delete
#ifdef _SFX_USE_TEST
	if( gSfxArchive.GetNoRun() == false && nTestModeType == 0 )
#else
	if( gSfxArchive.GetNoRun() == false )
#endif // _SFX_USE_TEST
	{
		switch( SelfDelete )
		{
		case 0:
			break;
		case 1:
			DeleteSFX( strModulePathName );
			break;
		default:
			if( (lpwszValue = GetTextConfigValue(CFG_SELFDELETE)) != NULL && lpwszValue[0] == L'1' )
				DeleteSFX( strModulePathName );
			break;
		}
		// Portable=1 extracts to a temporary folder and cleans up after the
		// application exits, but the SFX file itself stays on disk. The SFX is
		// deleted only when SelfDelete=1 is configured explicitly.
	}
	
	// password configured but 7-Zip never asked for it: the archive is not encrypted
	if( CSfxArchive::CPassword::IsDefined() != false || CSfxArchive::CPassword::IsAuthorCodeDefined() != false )
	{
		if( CSfxArchive::CPassword::WasUsed() == false )
			SfxLogAppend( L"[password] archive is not encrypted - password not required" );
	}
	if( fRebootRequested != false )
	{
		SfxLogAppend( L"[reboot] request" );
		SfxRequestReboot();
	}
	SfxLogAppend( L"[done] OK" );
	return ERRC_NONE;
}

void DeleteSFX( CSfxStringU moduleName )
{
	WCHAR	szRoot[4];
	if( moduleName[1] == L':' && (moduleName[2] == L'\\' || moduleName[2] == L'/') )
	{
		szRoot[0] = moduleName[0];
		szRoot[1] = L':'; szRoot[2] = L'\\'; szRoot[3] = L'\0';
		if( ::GetDriveType(szRoot) != DRIVE_FIXED )
			return;
	}
	else
	{
		return;
	}

	// CleanMode bit 1: silent self-delete. A direct DeleteFileW of our own
	// still-loaded image always fails, so schedule a reboot-delete as a
	// catch-all fallback and then fall through to the hidden self-cleaning
	// .cmd helper below, which retries the delete after this process exits
	// and removes itself (no visible window, transient trace).
	if( nCleanMode & 1 )
	{
		ClearFileAttributes( moduleName );
		::MoveFileExW( moduleName, NULL, MOVEFILE_DELAY_UNTIL_REBOOT );
	}

	CSfxStringU tmpPath = CreateTempName( L".cmd" );

	HANDLE hfCmd = ::CreateFile( tmpPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( hfCmd != INVALID_HANDLE_VALUE )
	{
		CSfxStringU cmdBody;
		cmdBody = L":Repeat\r\n";
		cmdBody += L"del \""; cmdBody += moduleName; cmdBody += L"\"\r\n";
		cmdBody += L"if exist \""; cmdBody += moduleName; cmdBody += L"\" goto Repeat\r\n";
		cmdBody += L"del \""; cmdBody += tmpPath; cmdBody += L"\"\r\n";
		DWORD dwWrited;
		BOOL fWrited = WriteFile( hfCmd, SfxUnicodeStringToMultiByte(cmdBody, CP_OEMCP), cmdBody.Len(), &dwWrited, NULL );
		::CloseHandle( hfCmd );
		if( fWrited == FALSE || dwWrited != (DWORD)cmdBody.Len() )
		{
			DeleteFileOrDirectoryAlways( tmpPath );
			return;
		}
		ClearFileAttributes( moduleName );
		// execute cmd
		ShellExecute( NULL, L"open", tmpPath, NULL, NULL, SW_HIDE );
	}
}
