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
#include <tlhelp32.h>
#include "resource.h"

#define U_MAX_ITEMS	64
#define U_LEN		300
#define U_PATH		( MAX_PATH * 2 )

static WCHAR	g_szSelf[ U_PATH ];
static WCHAR	g_szDir[ U_PATH ];
static int		g_nErrors;
static BOOL		g_fSilent;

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
		return ::DeleteFileW( path ) != FALSE;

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
/* result message: Russian for Russian Windows, English otherwise */
/*---------------------------------------------------------------------------*/
static void SfxShowResult( BOOL fOk )
{
	WCHAR text[ 512 ];
	WCHAR title[ 128 ];
	BOOL ru = SfxIsRussian();

	if( g_fSilent != FALSE )
		return;

	if( ru != FALSE )
	{
		SfxCopy( title, 128, L"Удаление программы" );
		if( fOk != FALSE )
			SfxCopy( text, 512, L"Удаление завершено успешно." );
		else
			wsprintfW( text, L"Удаление завершено с ошибками: %d.\n\n"
					L"Часть файлов или ключей реестра удалить не удалось.", g_nErrors );
	}
	else
	{
		SfxCopy( title, 128, L"Uninstall" );
		if( fOk != FALSE )
			SfxCopy( text, 512, L"The program was removed successfully." );
		else
			wsprintfW( text, L"Uninstall finished with %d error(s).\n\n"
					L"Some files or registry keys could not be removed.", g_nErrors );
	}
	::MessageBoxW( NULL, text, title,
			( fOk != FALSE ) ? MB_ICONINFORMATION : MB_ICONWARNING );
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
static WCHAR	g_process[ U_LEN ];
static WCHAR	g_buf[ U_PATH ];
static WCHAR	g_copy[ U_PATH ];
static WCHAR	g_mask[ U_PATH ];
static WCHAR	g_child[ U_PATH ];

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
		::MessageBoxW( NULL, g_cmdLine, L"Uninstall", MB_ICONERROR );
		return 3;
	}

	g_installDir[ 0 ] = L'\0';
	g_dataDir[ 0 ] = L'\0';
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
		else if( SfxEqI( g_buf, L"KeepData" ) != FALSE )
			keepData = ( eq[ 0 ] == L'1' ) ? TRUE : FALSE;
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
		::MessageBoxW( NULL, g_cmdLine, L"Uninstall", MB_ICONERROR );
		return 3;
	}

	for( i = 1; i < argc; i++ )
	{
		if( SfxEqI( argv[ i ], L"/keepdata" ) != FALSE )
			keepData = TRUE;
	}

	if( g_process[ 0 ] != L'\0' )
		SfxKillProcesses( g_process );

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
	}

	if( keepData == FALSE && g_dataDir[ 0 ] != L'\0' &&
			SfxEqI( g_dataDir, g_installDir ) == FALSE )
	{
		if( SfxDeleteTree( g_dataDir ) == FALSE )
			g_nErrors++;
	}

	if( SfxSelfCopyToTemp( g_copy, U_PATH ) != FALSE )
		SfxSpawnCleanup( g_copy, g_installDir );
	else
		g_nErrors++;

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
	}

	fOk = ( g_nErrors == 0 ) ? TRUE : FALSE;
	SfxShowResult( fOk );
	return 0;
}
extern "C" int WINAPI WinMainCRTStartup( void )
{
	::ExitProcess( (UINT)SfxRun() );
	return 0;
}
