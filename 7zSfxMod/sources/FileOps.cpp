/*---------------------------------------------------------------------------*/
/* File:        FileOps.cpp                                                  */
/* Description: Move=, Copy=, KillProcess= config parameters                 */
/*---------------------------------------------------------------------------*/
#include "stdafx.h"
#include "7zSfxModInt.h"
#include <tlhelp32.h>
#include <wininet.h>
#include <winioctl.h>
#include <shellapi.h>

#pragma comment(lib, "wininet.lib")

#ifndef ERRC_FILEOPS
	#define ERRC_FILEOPS 12
#endif

/*---------------------------------------------------------------------------*/
// Split "a,b,c" into fields; fields may be quoted with " or { }; doubled
// quotes inside a field are literal. Returns number of fields found.
/*---------------------------------------------------------------------------*/
static int SfxSplitFields( LPCWSTR src, CSfxStringU* fields, int maxFields )
{
	int n = 0;
	if( src == NULL )
		return 0;
	while( *src != L'\0' && n < maxFields )
	{
		while( *src == L' ' || *src == L'\t' || *src == L',' ) src++;
		if( *src == L'\0' )
			break;
		WCHAR close = 0;
		if( *src == L'"' ) { close = L'"'; src++; }
		else if( *src == L'{' ) { close = L'}'; src++; }
		CSfxStringU value;
		while( *src != L'\0' )
		{
			if( close != 0 && *src == close )
			{
				if( src[1] == close ) { value += *src; src += 2; continue; }
				src++;
				break;
			}
			if( close == 0 && *src == L',' )
				break;
			value += *src++;
		}
		value.Trim();
		fields[n++] = value;
	}
	return n;
}

/*---------------------------------------------------------------------------*/
// Expand variables and resolve a relative path against the extraction folder.
/*---------------------------------------------------------------------------*/
static CSfxStringU SfxFileOpsPath( LPCWSTR lpwszValue )
{
	CSfxStringU path = lpwszValue;
	ReplaceVariablesEx( path );
	path.Trim();
	if( path.IsEmpty() == false && path[0] != L'\\' && path[1] != L':' )
	{
		CSfxStringU full = extractPath;
		if( full.IsEmpty() == false && full[full.Len()-1] != L'\\' )
			full += L'\\';
		full += path;
		path = full;
	}
	SfxMakeLongPath( path );
	return path;
}

/*---------------------------------------------------------------------------*/
static bool SfxFlagPresent( CSfxStringU* fields, int count, int fromIndex, LPCWSTR flag )
{
	for( int i = fromIndex; i < count; i++ )
		if( lstrcmpiW( (LPCWSTR)fields[i], flag ) == 0 )
			return true;
	return false;
}

/*---------------------------------------------------------------------------*/
// Recursive directory copy: used by Copy= when the source is a directory.
/*---------------------------------------------------------------------------*/
static bool SfxCopyDirectory( LPCWSTR lpwszSrc, LPCWSTR lpwszDst, bool fOverwrite, bool fFailIfExists, CSfxStringU& error )
{
	if( CreateFolderTree( lpwszDst ) == FALSE && ::GetFileAttributes( lpwszDst ) == (DWORD)-1 )
	{
		error = L"cannot create directory";
		return false;
	}

	CSfxStringU mask = lpwszSrc;
	mask += L"\\*";
	WIN32_FIND_DATAW fd;
	HANDLE hFind = ::FindFirstFileW( mask, &fd );
	if( hFind == INVALID_HANDLE_VALUE )
	{
		error = L"cannot enumerate directory";
		return false;
	}

	bool ok = true;
	do
	{
		if( lstrcmpW( fd.cFileName, L"." ) == 0 || lstrcmpW( fd.cFileName, L".." ) == 0 )
			continue;

		CSfxStringU src = lpwszSrc;
		src += L'\\';
		src += fd.cFileName;
		CSfxStringU dst = lpwszDst;
		dst += L'\\';
		dst += fd.cFileName;

		if( (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 )
		{
			if( SfxCopyDirectory( src, dst, fOverwrite, fFailIfExists, error ) == false )
			{
				ok = false;
				break;
			}
			continue;
		}

		if( fFailIfExists != false && ::GetFileAttributes( dst ) != (DWORD)-1 )
		{
			error = L"target exists";
			ok = false;
			break;
		}
		if( ::CopyFileW( src, dst, fOverwrite == false ? TRUE : FALSE ) == FALSE )
		{
			error = L"CopyFile failed";
			ok = false;
			break;
		}
	}
	while( ::FindNextFileW( hFind, &fd ) != FALSE );

	::FindClose( hFind );
	return ok;
}

/*---------------------------------------------------------------------------*/
// Copy="src,dst[,overwrite][,recursive][,createpath][,failifexists]"
/*---------------------------------------------------------------------------*/
static bool SfxDoCopy( LPCWSTR lpwszValue, CSfxStringU& error )
{
	CSfxStringU fields[8];
	int n = SfxSplitFields( lpwszValue, fields, 8 );
	if( n < 2 )
	{
		error = L"Copy: expected src,dst";
		return false;
	}

	CSfxStringU src = SfxFileOpsPath( fields[0] );
	CSfxStringU dst = SfxFileOpsPath( fields[1] );
	bool fOverwrite = SfxFlagPresent( fields, n, 2, L"overwrite" );
	bool fRecursive = SfxFlagPresent( fields, n, 2, L"recursive" );
	bool fCreate = SfxFlagPresent( fields, n, 2, L"createpath" );
	bool fFailIfExists = SfxFlagPresent( fields, n, 2, L"failifexists" );

	DWORD attrs = ::GetFileAttributesW( src );
	if( attrs == (DWORD)-1 )
	{
		error = L"source not found";
		return false;
	}

	if( fCreate != false )
	{
		CSfxStringU parent = dst;
		int pos = parent.ReverseFind( L'\\' );
		if( pos > 0 )
		{
			parent.ReleaseBuffer( pos );
			SfxMakeLongPath( parent );
			CreateFolderTree( parent );
		}
	}

	if( (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0 )
	{
		if( fRecursive == false )
		{
			error = L"source is a directory: add 'recursive'";
			return false;
		}
		return SfxCopyDirectory( src, dst, fOverwrite, fFailIfExists, error );
	}

	if( fFailIfExists != false && ::GetFileAttributesW( dst ) != (DWORD)-1 )
	{
		error = L"target exists";
		return false;
	}
	if( ::CopyFileW( src, dst, fOverwrite == false ? TRUE : FALSE ) == FALSE )
	{
		error = L"CopyFile failed";
		return false;
	}
	return true;
}

/*---------------------------------------------------------------------------*/
// Move="src,dst[,overwrite][,failifexists][,allowcopy][,createpath]"
/*---------------------------------------------------------------------------*/
static bool SfxDoMove( LPCWSTR lpwszValue, CSfxStringU& error )
{
	CSfxStringU fields[8];
	int n = SfxSplitFields( lpwszValue, fields, 8 );
	if( n < 2 )
	{
		error = L"Move: expected src,dst";
		return false;
	}

	CSfxStringU src = SfxFileOpsPath( fields[0] );
	CSfxStringU dst = SfxFileOpsPath( fields[1] );
	bool fOverwrite = SfxFlagPresent( fields, n, 2, L"overwrite" );
	bool fAllowCopy = SfxFlagPresent( fields, n, 2, L"allowcopy" );
	bool fCreate = SfxFlagPresent( fields, n, 2, L"createpath" );
	bool fFailIfExists = SfxFlagPresent( fields, n, 2, L"failifexists" );

	DWORD attrs = ::GetFileAttributesW( src );
	if( attrs == (DWORD)-1 )
	{
		error = L"source not found";
		return false;
	}
	if( fFailIfExists != false && ::GetFileAttributesW( dst ) != (DWORD)-1 )
	{
		error = L"target exists";
		return false;
	}

	if( fCreate != false )
	{
		CSfxStringU parent = dst;
		int pos = parent.ReverseFind( L'\\' );
		if( pos > 0 )
		{
			parent.ReleaseBuffer( pos );
			SfxMakeLongPath( parent );
			CreateFolderTree( parent );
		}
	}

	DWORD flags = 0;
	if( fOverwrite != false )
		flags |= MOVEFILE_REPLACE_EXISTING;
	if( fAllowCopy != false )
		flags |= MOVEFILE_COPY_ALLOWED;

	if( ::MoveFileExW( src, dst, flags ) == FALSE )
	{
		DWORD dwError = ::GetLastError();
		if( dwError == ERROR_NOT_SAME_DEVICE )
			error = L"cannot move a directory across volumes";
		else if( dwError == ERROR_ALREADY_EXISTS || dwError == ERROR_FILE_EXISTS )
			error = L"target exists";
		else if( dwError == ERROR_SHARING_VIOLATION || dwError == ERROR_ACCESS_DENIED )
			error = L"source is busy or access denied";
		else
			error = L"MoveFileEx failed";
		return false;
	}
	return true;
}

/*---------------------------------------------------------------------------*/
static int SfxApplyFileOps( LPCWSTR lpwszParamName, bool fMove )
{
	LPCWSTR lpwszValue = NULL;
	int nIndex = 0;
	int nResult = ERRC_NONE;

	while( (lpwszValue = GetTextConfigValue( lpwszParamName, &nIndex )) != NULL )
	{
		if( lpwszValue[0] == L'\0' )
			continue;
		CSfxStringU error;
		bool ok = fMove ? SfxDoMove( lpwszValue, error ) : SfxDoCopy( lpwszValue, error );
		nIndex++;
		if( ok != false )
		{
			CSfxStringU line = fMove ? L"[move] ok" : L"[copy] ok";
			SfxLogAppend( line );
		}
		else
		{
			CSfxStringU line = fMove ? L"[move] FAILED: " : L"[copy] FAILED: ";
			line += error;
			line += L" (";
			line += lpwszValue;
			line += L")";
			SfxLogAppend( line );
			nResult = ERRC_FILEOPS;
		}
	}
	return nResult;
}

int SfxApplyMove()
{
	return SfxApplyFileOps( CFG_MOVE, true );
}

int SfxApplyCopy()
{
	return SfxApplyFileOps( CFG_COPY, false );
}

/*---------------------------------------------------------------------------*/
// KillProcess="name[,timeout=5000][,force][,ignoremissing]"
/* name may contain '*' and may be given with or without .exe
/*---------------------------------------------------------------------------*/
static CSfxStringU SfxLowerCopy( LPCWSTR src )
{
	CSfxStringU out;
	for( ; *src != L'\0'; src++ )
	{
		WCHAR c = *src;
		if( c >= L'A' && c <= L'Z' )
			c = (WCHAR)( c + 32 );
		out += c;
	}
	return out;
}
static bool SfxProcessNameMatches( LPCWSTR lpwszImage, LPCWSTR lpwszMask )
{
	CSfxStringU image;
	CSfxStringU mask;
	image = SfxLowerCopy( lpwszImage );
	mask = SfxLowerCopy( lpwszMask );
	if( mask.Find( L".exe" ) < 0 )
		mask += L".exe";

	LPCWSTR s = image;
	LPCWSTR m = mask;
	while( *m != L'\0' )
	{
		if( *m == L'*' )
		{
			m++;
			if( *m == L'\0' )
				return true;
			while( *s != L'\0' )
			{
				if( SfxProcessNameMatches( s, m ) != false )
					return true;
				s++;
			}
			return false;
		}
		if( *s == L'\0' || *s != *m )
			return false;
		s++;
		m++;
	}
	return *s == L'\0';
}

static bool SfxCloseWindowsOfProcess( DWORD dwPid )
{
	struct CLOSE_CTX { DWORD pid; int closed; };
	CLOSE_CTX ctx = { dwPid, 0 };

	struct LOCAL
	{
		static BOOL CALLBACK EnumProc( HWND hwnd, LPARAM lParam )
		{
			CLOSE_CTX* p = (CLOSE_CTX*)lParam;
			DWORD pid = 0;
			::GetWindowThreadProcessId( hwnd, &pid );
			if( pid == p->pid && ::IsWindowVisible( hwnd ) != FALSE )
			{
				::PostMessageW( hwnd, WM_CLOSE, 0, 0 );
				p->closed++;
			}
			return TRUE;
		}
	};

	::EnumWindows( LOCAL::EnumProc, (LPARAM)&ctx );
	return ctx.closed > 0;
}

static bool SfxProcessAlive( DWORD dwPid )
{
	HANDLE h = ::OpenProcess( PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwPid );
	if( h == NULL )
		return false;
	DWORD code = 0;
	bool alive = (::GetExitCodeProcess( h, &code ) != FALSE && code == STILL_ACTIVE);
	::CloseHandle( h );
	return alive;
}

int SfxApplyKillProcess()
{
	LPCWSTR lpwszValue = NULL;
	int nIndex = 0;
	int nResult = ERRC_NONE;

	while( (lpwszValue = GetTextConfigValue( CFG_KILLPROCESS, &nIndex )) != NULL )
	{
		if( lpwszValue[0] == L'\0' )
			continue;

		CSfxStringU fields[8];
		int n = SfxSplitFields( lpwszValue, fields, 8 );
		if( n < 1 )
			continue;

		CSfxStringU mask = fields[0];
		int nTimeout = 5000;
		bool fForce = SfxFlagPresent( fields, n, 1, L"force" );
		bool fIgnoreMissing = true;

		for( int i = 1; i < n; i++ )
		{
			CSfxStringU& f = fields[i];
			if( _wcsnicmp( (LPCWSTR)f, L"timeout=", 8 ) == 0 )
				nTimeout = _wtoi( (LPCWSTR)f + 8 );
		}
		if( SfxFlagPresent( fields, n, 1, L"failifmissing" ) != false )
			fIgnoreMissing = false;

		int nMatched = 0;
		int nClosed = 0;

		HANDLE hSnap = ::CreateToolhelp32Snapshot( TH32CS_SNAPPROCESS, 0 );
		if( hSnap != INVALID_HANDLE_VALUE )
		{
			PROCESSENTRY32W pe;
			pe.dwSize = sizeof( pe );
			if( ::Process32FirstW( hSnap, &pe ) != FALSE )
			{
				do
				{
					if( SfxProcessNameMatches( pe.szExeFile, mask ) == false )
						continue;
					nMatched++;
					DWORD pid = pe.th32ProcessID;
					if( pid == ::GetCurrentProcessId() )
						continue;

					if( fForce != false )
					{
						HANDLE hProc = ::OpenProcess( PROCESS_TERMINATE, FALSE, pid );
						if( hProc != NULL )
						{
							if( ::TerminateProcess( hProc, 1 ) != FALSE )
								nClosed++;
							::CloseHandle( hProc );
						}
					}
					else
					{
						if( SfxCloseWindowsOfProcess( pid ) != false )
							nClosed++;
						int waited = 0;
						while( waited < nTimeout && SfxProcessAlive( pid ) != false )
						{
							::Sleep( 100 );
							waited += 100;
						}
					}
				}
				while( ::Process32NextW( hSnap, &pe ) != FALSE );
			}
			::CloseHandle( hSnap );
		}

		CSfxStringU line = L"[kill] ";
		line += mask;
		WCHAR wszNumbers[128];
		wsprintfW( wszNumbers, L": matched=%d closed=%d force=%d", nMatched, nClosed, (int)fForce );
		line += wszNumbers;
		SfxLogAppend( line );

		if( nMatched == 0 && fIgnoreMissing == false )
			nResult = ERRC_EXECUTE;
		else if( nMatched > 0 && nClosed == 0 && fIgnoreMissing == false )
			nResult = ERRC_EXECUTE;
		nIndex++;
	}
	return nResult;
}
/*---------------------------------------------------------------------------*/
/* Portable extras: requirements, LinkDir, PathRestore, IniWrite, WaitProcess */
/*---------------------------------------------------------------------------*/
#ifndef ERRC_REQUIREMENT
	#define ERRC_REQUIREMENT 14
#endif

bool gSfxExitRequested = false;

static bool SfxPathExists( LPCWSTR lpwszPath )
{
	return ::GetFileAttributesW( lpwszPath ) != (DWORD)-1;
}

static bool SfxIsReparse( LPCWSTR lpwszPath )
{
	DWORD dwAttr = ::GetFileAttributesW( lpwszPath );
	return dwAttr != (DWORD)-1 && ( dwAttr & FILE_ATTRIBUTE_REPARSE_POINT ) != 0;
}

static bool SfxDeletePathTree( LPCWSTR lpwszPath )
{
	DWORD dwAttr = ::GetFileAttributesW( lpwszPath );
	if( dwAttr == (DWORD)-1 )
		return true;
	if( ( dwAttr & FILE_ATTRIBUTE_DIRECTORY ) == 0 )
	{
		if( ( dwAttr & FILE_ATTRIBUTE_READONLY ) != 0 )
			::SetFileAttributesW( lpwszPath, FILE_ATTRIBUTE_NORMAL );
		return ::DeleteFileW( lpwszPath ) != FALSE;
	}
	CSfxStringU mask = lpwszPath;
	mask += L"\\*";
	WIN32_FIND_DATAW fd;
	HANDLE hFind = ::FindFirstFileW( mask, &fd );
	if( hFind != INVALID_HANDLE_VALUE )
	{
		do
		{
			if( lstrcmpW( fd.cFileName, L"." ) == 0 || lstrcmpW( fd.cFileName, L".." ) == 0 )
				continue;
			CSfxStringU child = lpwszPath;
			child += L'\\';
			child += fd.cFileName;
			SfxDeletePathTree( (LPCWSTR)child );
		}
		while( ::FindNextFileW( hFind, &fd ) != FALSE );
		::FindClose( hFind );
	}
	return ::RemoveDirectoryW( lpwszPath ) != FALSE;
}

static int SfxSplitPipe( LPCWSTR src, CSfxStringU * fields, int maxFields )
{
	int n = 0;
	if( src == NULL )
		return 0;
	LPCWSTR p = src;
	while( n < maxFields )
	{
		CSfxStringU value;
		while( *p != L'\0' && *p != L'|' )
		{
			value += *p;
			p++;
		}
		value.Trim();
		fields[ n++ ] = value;
		if( *p == L'\0' )
			break;
		p++;
	}
	return n;
}

struct SFX_TOKEN_ELEVATION
{
	DWORD TokenIsElevated;
};

static bool SfxIsElevated()
{
	HANDLE hToken = NULL;
	if( ::OpenProcessToken( ::GetCurrentProcess(), TOKEN_QUERY, &hToken ) == FALSE )
		return false;
	SFX_TOKEN_ELEVATION elevation;
	DWORD cb = sizeof( elevation );
	::ZeroMemory( &elevation, sizeof(elevation) );
	BOOL ok = ::GetTokenInformation( hToken, (TOKEN_INFORMATION_CLASS)20, &elevation, cb, &cb );
	::CloseHandle( hToken );
	return ok != FALSE && elevation.TokenIsElevated != 0;
}

BOOL SfxRelaunchElevatedExtra( LPCWSTR lpwszExtraParams )
{
	LPCWSTR p = ::GetCommandLineW();
	if( *p == L'"' )
	{
		p++;
		while( *p != L'\0' && *p != L'"' ) p++;
		if( *p == L'"' ) p++;
	}
	else
	{
		while( *p != L'\0' && *p != L' ' ) p++;
	}
	while( *p == L' ' ) p++;

	CSfxStringU strParams = p;
	if( lpwszExtraParams != NULL && lpwszExtraParams[0] != L'\0' )
	{
		if( strParams.IsEmpty() == false && strParams[ strParams.Len() - 1 ] != L' ' )
			strParams += L' ';
		strParams += lpwszExtraParams;
	}

	SHELLEXECUTEINFOW sei;
	::ZeroMemory( &sei, sizeof(sei) );
	sei.cbSize = sizeof(sei);
	sei.fMask = SEE_MASK_NOCLOSEPROCESS;
	sei.lpVerb = L"runas";
	sei.lpFile = (LPCWSTR)strModulePathName;
	sei.lpParameters = (LPCWSTR)strParams;
	sei.nShow = SW_SHOWNORMAL;
	if( ::ShellExecuteExW( &sei ) != FALSE )
	{
		SfxLogAppend( L"[require] admin: elevated copy started" );
		if( sei.hProcess != NULL )
			::CloseHandle( sei.hProcess );
		gSfxExitRequested = true;
		return TRUE;
	}
	SfxLogAppend( L"[require] admin: elevation was cancelled" );
	return FALSE;
}

static void SfxRelaunchElevated()
{
	SfxRelaunchElevatedExtra( NULL );
}

typedef LONG (WINAPI * SFX_RTLGETVERSION)( OSVERSIONINFOW * );

static bool SfxOsAtLeast( int nMajor, int nMinor )
{
	HMODULE hNtdll = ::GetModuleHandleW( L"ntdll.dll" );
	if( hNtdll == NULL )
		return false;
	SFX_RTLGETVERSION pfn = (SFX_RTLGETVERSION)::GetProcAddress( hNtdll, "RtlGetVersion" );
	if( pfn == NULL )
		return false;
	OSVERSIONINFOW vi;
	::ZeroMemory( &vi, sizeof(vi) );
	vi.dwOSVersionInfoSize = sizeof(vi);
	if( pfn( &vi ) != 0 )
		return false;
	if( (int)vi.dwMajorVersion > nMajor )
		return true;
	if( (int)vi.dwMajorVersion == nMajor && (int)vi.dwMinorVersion >= nMinor )
		return true;
	return false;
}

static bool SfxHasDotNet4()
{
	HKEY hKey = NULL;
	if( ::RegOpenKeyExW( HKEY_LOCAL_MACHINE,
			L"SOFTWARE\\Microsoft\\NET Framework Setup\\NDP\\v4\\Full",
			0, KEY_READ, &hKey ) != ERROR_SUCCESS )
		return false;
	DWORD dwType = 0;
	DWORD dwRelease = 0;
	DWORD cb = sizeof( dwRelease );
	LONG rc = ::RegQueryValueExW( hKey, L"Release", NULL, &dwType, (BYTE*)&dwRelease, &cb );
	::RegCloseKey( hKey );
	return rc == ERROR_SUCCESS && dwType == REG_DWORD;
}

static bool SfxHasJava()
{
	WCHAR wszPath[ 8 ];
	if( ::GetEnvironmentVariableW( L"JAVA_HOME", wszPath, 8 ) > 0 )
		return true;
	static LPCWSTR s_candidates[] = {
		L"SOFTWARE\\JavaSoft\\Java Runtime Environment",
		L"SOFTWARE\\JavaSoft\\Java Development Kit",
		L"SOFTWARE\\JavaSoft\\JRE",
		L"SOFTWARE\\JavaSoft\\JDK"
	};
	for( int i = 0; i < 4; i++ )
	{
		HKEY hKey = NULL;
		if( ::RegOpenKeyExW( HKEY_LOCAL_MACHINE, s_candidates[ i ], 0, KEY_READ, &hKey ) == ERROR_SUCCESS )
		{
			::RegCloseKey( hKey );
			return true;
		}
	}
	return false;
}

static bool SfxHasInternet()
{
	return ::InternetGetConnectedState( NULL, 0 ) != FALSE;
}

BOOL SfxEnvIsElevated() { return SfxIsElevated() != false ? TRUE : FALSE; }
BOOL SfxEnvOsAtLeast( int nMajor, int nMinor ) { return SfxOsAtLeast( nMajor, nMinor ) != false ? TRUE : FALSE; }
BOOL SfxEnvHasDotNet4() { return SfxHasDotNet4() != false ? TRUE : FALSE; }
BOOL SfxEnvHasJava() { return SfxHasJava() != false ? TRUE : FALSE; }
BOOL SfxEnvHasInternet() { return SfxHasInternet() != false ? TRUE : FALSE; }

int SfxApplyRequirements()
{
	LPCWSTR lpwszValue = NULL;

	if( ( lpwszValue = GetTextConfigValue( CFG_INSTALLSCOPE ) ) != NULL &&
			( lstrcmpiW( lpwszValue, L"machine" ) == 0 || lstrcmpiW( lpwszValue, L"all" ) == 0 ) )
	{
		if( SfxIsElevated() == false )
		{
			SfxRelaunchElevated();
			return ERRC_NONE;
		}
		SfxLogAppend( L"[require] install scope: machine" );
	}
if( ( lpwszValue = GetTextConfigValue( CFG_REQUIREADMIN ) ) != NULL && lpwszValue[0] == L'1' )
	{
		if( SfxIsElevated() == false )
		{
			SfxRelaunchElevated();
			return ERRC_NONE;
		}
		SfxLogAppend( L"[require] admin: ok" );
	}
	if( ( lpwszValue = GetTextConfigValue( CFG_REQUIREOS ) ) != NULL && lpwszValue[0] != L'\0' )
	{
		WCHAR * pEnd = NULL;
		long nMajor = wcstol( lpwszValue, &pEnd, 10 );
		long nMinor = ( pEnd != NULL && *pEnd == L'.' ) ? wcstol( pEnd + 1, NULL, 10 ) : 0;
		if( SfxOsAtLeast( (int)nMajor, (int)nMinor ) == false )
		{
			SfxLogAppend( L"[require] OS version is too old" );
			return ERRC_REQUIREMENT;
		}
	}
	if( ( lpwszValue = GetTextConfigValue( CFG_REQUIREONLINE ) ) != NULL && lpwszValue[0] == L'1' )
	{
		if( SfxHasInternet() == false )
		{
			SfxLogAppend( L"[require] no internet connection" );
			return ERRC_REQUIREMENT;
		}
	}
	if( ( lpwszValue = GetTextConfigValue( CFG_REQUIREDOTNET ) ) != NULL &&
			lpwszValue[0] != L'\0' && lpwszValue[0] != L'0' )
	{
		if( SfxHasDotNet4() == false )
		{
			SfxLogAppend( L"[require] .NET Framework 4 not found" );
			return ERRC_REQUIREMENT;
		}
	}
	if( ( lpwszValue = GetTextConfigValue( CFG_REQUIREJAVA ) ) != NULL &&
			( lpwszValue[0] == L'1' || lpwszValue[0] == L'2' ) )
	{
		if( SfxHasJava() == false )
		{
			SfxLogAppend( L"[require] Java not found" );
			return ERRC_REQUIREMENT;
		}
	}
	return ERRC_NONE;
}

#pragma pack(push, 1)
struct SFX_REPARSE_MOUNT
{
	DWORD	ReparseTag;
	WORD	ReparseDataLength;
	WORD	Reserved;
	WORD	SubstituteNameOffset;
	WORD	SubstituteNameLength;
	WORD	PrintNameOffset;
	WORD	PrintNameLength;
	WCHAR	PathBuffer[ 1 ];
};
#pragma pack(pop)

static bool SfxCreateJunction( LPCWSTR lpwszLink, LPCWSTR lpwszTarget )
{
	if( CreateFolderTreeQuiet( lpwszTarget ) == FALSE && SfxPathExists( lpwszTarget ) == false )
		return false;
	if( SfxPathExists( lpwszLink ) == false )
	{
		if( CreateFolderTreeQuiet( lpwszLink ) == FALSE )
			return false;
	}

	CSfxStringU strSubst = L"\\??\\";
	strSubst += lpwszTarget;
	WORD nSubst = (WORD)( strSubst.Len() * sizeof(WCHAR) );
	WORD nPrint = (WORD)( lstrlenW( lpwszTarget ) * sizeof(WCHAR) );
	DWORD nTotal = (DWORD)( FIELD_OFFSET( SFX_REPARSE_MOUNT, PathBuffer ) +
			nSubst + sizeof(WCHAR) + nPrint + sizeof(WCHAR) );
	BYTE * pBuf = new BYTE[ nTotal ];
	::ZeroMemory( pBuf, nTotal );
	SFX_REPARSE_MOUNT * pReparse = (SFX_REPARSE_MOUNT *)pBuf;
	pReparse->ReparseTag = IO_REPARSE_TAG_MOUNT_POINT;
	pReparse->ReparseDataLength = (WORD)( nTotal - 8 );
	pReparse->SubstituteNameOffset = 0;
	pReparse->SubstituteNameLength = nSubst;
	pReparse->PrintNameOffset = (WORD)( nSubst + sizeof(WCHAR) );
	pReparse->PrintNameLength = nPrint;
	memcpy( pReparse->PathBuffer, (LPCWSTR)strSubst, nSubst );
	memcpy( (BYTE *)pReparse->PathBuffer + nSubst + sizeof(WCHAR), lpwszTarget, nPrint );

	HANDLE hLink = ::CreateFileW( lpwszLink, GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
			FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL );
	bool ok = false;
	if( hLink != INVALID_HANDLE_VALUE )
	{
		DWORD dwBytes = 0;
		ok = ::DeviceIoControl( hLink, FSCTL_SET_REPARSE_POINT, pBuf, nTotal,
				NULL, 0, &dwBytes, NULL ) != FALSE;
		::CloseHandle( hLink );
	}
	delete [] pBuf;
	return ok;
}

int SfxApplyLinkDir()
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	while( ( lpwszValue = GetTextConfigValue( CFG_LINKDIR, &nIndex ) ) != NULL )
	{
		nIndex++;
		if( lpwszValue[0] == L'\0' )
			continue;
		CSfxStringU strValue = lpwszValue;
		ReplaceVariablesEx( strValue );
		int nSep = strValue.Find( L'=' );
		if( nSep <= 0 )
		{
			SfxLogAppend( L"[link] INVALID: expected link=target" );
			continue;
		}
		CSfxStringU strLink = strValue.Left( nSep );
		unsigned nRest = strValue.Len() - (unsigned)( nSep + 1 );
		CSfxStringU strTarget = strValue.Mid( (unsigned)( nSep + 1 ), nRest );
		strLink.Trim();
		strTarget.Trim();
		if( strLink.IsEmpty() != false || strTarget.IsEmpty() != false )
			continue;
		SfxMakeLongPath( strLink, (LPCWSTR)strSfxFolder );
		SfxMakeLongPath( strTarget, (LPCWSTR)strSfxFolder );

		if( SfxPathExists( (LPCWSTR)strLink ) != false && SfxIsReparse( (LPCWSTR)strLink ) == false )
		{
			CreateFolderTreeQuiet( (LPCWSTR)strTarget );
			CSfxStringU strError;
			SfxCopyDirectory( (LPCWSTR)strLink, (LPCWSTR)strTarget, true, false, strError );
			SfxDeletePathTree( (LPCWSTR)strLink );
			SfxLogAppend( L"[link] existing data moved" );
		}
		if( SfxCreateJunction( (LPCWSTR)strLink, (LPCWSTR)strTarget ) != false )
			SfxLogAppend( L"[link] junction created" );
		else
			SfxLogAppend( L"[link] FAILED" );
	}
	return ERRC_NONE;
}

struct SfxPathRestoreItem
{
	CSfxStringU path;
	CSfxStringU backup;
	bool existed;
};

static CObjectVector<SfxPathRestoreItem> gPathRestore;
static CSfxStringU gPathRestoreDir;

static CSfxStringU SfxPathRestoreBase();
static void SfxPathRestoreWriteManifest();

int SfxApplyPathRestoreCapture()
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	int nCaptured = 0;
	while( ( lpwszValue = GetTextConfigValue( CFG_PATHRESTORE, &nIndex ) ) != NULL )
	{
		nIndex++;
		CSfxStringU strList = lpwszValue;
		int nStart = 0;
		for( int i = 0; i <= (int)strList.Len(); i++ )
		{
			if( i < (int)strList.Len() && strList[ i ] != L';' )
				continue;
			CSfxStringU strItem = strList.Mid( (unsigned)nStart, (unsigned)( i - nStart ) );
			nStart = i + 1;
			strItem.Trim();
			if( strItem.IsEmpty() != false )
				continue;
			ReplaceVariablesEx( strItem );
			SfxMakeLongPath( strItem, (LPCWSTR)strSfxFolder );

			if( gPathRestoreDir.IsEmpty() != false )
			{
				SfxApplyPathRestoreRecover();
				gPathRestoreDir = SfxPathRestoreBase();
				CreateFolderTreeQuiet( (LPCWSTR)gPathRestoreDir );
			}

			SfxPathRestoreItem item;
			item.path = strItem;
			item.existed = SfxPathExists( (LPCWSTR)strItem );
			if( item.existed != false )
			{
				WCHAR wszNum[ 16 ];
				wsprintfW( wszNum, L"%d", (int)gPathRestore.Size() );
				CSfxStringU strBackup = gPathRestoreDir;
				strBackup += L'\\';
				strBackup += wszNum;
				DWORD dwAttr = ::GetFileAttributesW( (LPCWSTR)strItem );
				if( ( dwAttr & FILE_ATTRIBUTE_DIRECTORY ) != 0 )
				{
					CSfxStringU strError;
					SfxCopyDirectory( (LPCWSTR)strItem, (LPCWSTR)strBackup, true, false, strError );
					item.backup = strBackup;
				}
				else
				{
					CreateFolderTreeQuiet( (LPCWSTR)strBackup );
					CSfxStringU strFile = strBackup;
					strFile += L"\\file.bin";
					if( ::CopyFileW( (LPCWSTR)strItem, (LPCWSTR)strFile, FALSE ) != FALSE )
						item.backup = strFile;
				}
			}
			gPathRestore.Add( item );
			nCaptured++;
		}
	}
	if( nCaptured > 0 )
	{
		WCHAR wszNum[ 64 ];
		wsprintfW( wszNum, L"[path-restore] captured %d path(s)", nCaptured );
		SfxLogAppend( wszNum );
	}
	SfxPathRestoreWriteManifest();
	return ERRC_NONE;
}

int SfxApplyPathRestoreRevert()
{
	if( gPathRestore.Size() == 0 )
		return ERRC_NONE;
	int nRestored = 0;
	for( int i = 0; i < (int)gPathRestore.Size(); i++ )
	{
		SfxPathRestoreItem & item = gPathRestore[ i ];
		SfxDeletePathTree( (LPCWSTR)item.path );
		if( item.existed != false && item.backup.IsEmpty() == false )
		{
			DWORD dwAttr = ::GetFileAttributesW( (LPCWSTR)item.backup );
			if( ( dwAttr & FILE_ATTRIBUTE_DIRECTORY ) != 0 )
			{
				CSfxStringU strError;
				SfxCopyDirectory( (LPCWSTR)item.backup, (LPCWSTR)item.path, true, false, strError );
			}
			else
			{
				CSfxStringU strParent = item.path;
				int nPos = strParent.ReverseFind( L'\\' );
				if( nPos > 0 )
					strParent.ReleaseBuffer( nPos );
				CreateFolderTreeQuiet( (LPCWSTR)strParent );
				::CopyFileW( (LPCWSTR)item.backup, (LPCWSTR)item.path, FALSE );
			}
			nRestored++;
		}
	}
	if( gPathRestoreDir.IsEmpty() == false )
		SfxDeletePathTree( (LPCWSTR)gPathRestoreDir );
	gPathRestore.Clear();
	WCHAR wszNum[ 64 ];
	wsprintfW( wszNum, L"[path-restore] restored %d path(s)", nRestored );
	SfxLogAppend( wszNum );
	return ERRC_NONE;
}

int SfxApplyIniWrite()
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	while( ( lpwszValue = GetTextConfigValue( CFG_INIWRITE, &nIndex ) ) != NULL )
	{
		nIndex++;
		CSfxStringU fields[ 4 ];
		int n = SfxSplitPipe( lpwszValue, fields, 4 );
		if( n < 4 )
		{
			SfxLogAppend( L"[ini] INVALID: expected file|section|key|value" );
			continue;
		}
		for( int i = 0; i < 4; i++ )
			ReplaceVariablesEx( fields[ i ] );
		CSfxStringU strFile = fields[ 0 ];
		if( strFile.Find( L':' ) < 0 )
		{
			CSfxStringU strFull = extractPath;
			strFull += L'\\';
			strFull += strFile;
			strFile = strFull;
		}
		if( ::WritePrivateProfileStringW( (LPCWSTR)fields[ 1 ], (LPCWSTR)fields[ 2 ],
				(LPCWSTR)fields[ 3 ], (LPCWSTR)strFile ) != FALSE )
			SfxLogAppend( L"[ini] written" );
		else
			SfxLogAppend( L"[ini] FAILED" );
	}
	return ERRC_NONE;
}

static bool SfxAnyProcessMatches( LPCWSTR lpwszMask )
{
	HANDLE hSnap = ::CreateToolhelp32Snapshot( TH32CS_SNAPPROCESS, 0 );
	if( hSnap == INVALID_HANDLE_VALUE )
		return false;
	PROCESSENTRY32W pe;
	::ZeroMemory( &pe, sizeof(pe) );
	pe.dwSize = sizeof(pe);
	bool found = false;
	if( ::Process32FirstW( hSnap, &pe ) != FALSE )
	{
		do
		{
			if( SfxProcessNameMatches( pe.szExeFile, lpwszMask ) != false )
			{
				found = true;
				break;
			}
		}
		while( ::Process32NextW( hSnap, &pe ) != FALSE );
	}
	::CloseHandle( hSnap );
	return found;
}

int SfxApplyWaitProcess()
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	CObjectVector<CSfxStringU> masks;
	while( ( lpwszValue = GetTextConfigValue( CFG_WAITPROCESS, &nIndex ) ) != NULL )
	{
		nIndex++;
		CSfxStringU strList = lpwszValue;
		int nStart = 0;
		for( int i = 0; i <= (int)strList.Len(); i++ )
		{
			if( i < (int)strList.Len() && strList[ i ] != L';' )
				continue;
			CSfxStringU strItem = strList.Mid( (unsigned)nStart, (unsigned)( i - nStart ) );
			nStart = i + 1;
			strItem.Trim();
			if( strItem.IsEmpty() == false )
				masks.Add( strItem );
		}
	}
	if( masks.Size() == 0 )
		return ERRC_NONE;
	for( int nTry = 0; nTry < 240; nTry++ )
	{
		bool fAny = false;
		for( int i = 0; i < (int)masks.Size(); i++ )
		{
			if( SfxAnyProcessMatches( (LPCWSTR)masks[ i ] ) != false )
			{
				fAny = true;
				break;
			}
		}
		if( fAny == false )
			break;
		::Sleep( 250 );
	}
	SfxLogAppend( L"[wait] done" );
	return ERRC_NONE;
}

void SfxApplySystemRefresh()
{
	::SHChangeNotify( SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL );
	SfxLogAppend( L"[shell] refreshed" );
}

/*---------------------------------------------------------------------------*/
// Portable state: environment, persistent path snapshot, single-instance lock
/*---------------------------------------------------------------------------*/
bool gPortableReadOnly = false;
static HANDLE gPortableLockFile = INVALID_HANDLE_VALUE;

static CSfxStringU SfxFileOpsDataDir()
{
	CSfxStringU dir = strDataDir;
	if( dir.IsEmpty() != false )
	{
		LPCWSTR lpwszDataDir = GetTextConfigValue( CFG_DATADIR );
		if( lpwszDataDir != NULL && lpwszDataDir[ 0 ] != L'\0' )
		{
			dir = lpwszDataDir;
			ReplaceVariablesEx( dir );
		}
	}
	if( dir.IsEmpty() != false )
		return dir;
	if( dir[ 0 ] != L'\\' && dir[ 1 ] != L':' )
		SfxMakeLongPath( dir, (LPCWSTR)strSfxFolder );
	else
		SfxMakeLongPath( dir );
	return dir;
}
static CSfxStringU SfxDataRoot()
{
	CSfxStringU dir = strDataDir;
	if( dir.IsEmpty() != false )
	{
		dir = extractPath;
		if( dir.IsEmpty() == false )
		{
			if( dir[ dir.Len() - 1 ] == L'\\' )
				dir.ReleaseBuffer( dir.Len() - 1 );
			dir += L"\\Data";
		}
	}
	return dir;
}

static CSfxStringU SfxStateDir()
{
	CSfxStringU dir = SfxDataRoot();
	if( dir.IsEmpty() != false )
		return dir;
	dir += L"\\settings";
	CreateFolderTreeQuiet( (LPCWSTR)dir );
	return dir;
}

static CSfxStringU SfxLeafName( LPCWSTR lpwszPath )
{
	CSfxStringU path = lpwszPath;
	int nPos = path.ReverseFind( L'\\' );
	CSfxStringU leaf;
	for( int i = ( nPos < 0 ) ? 0 : nPos + 1; i < (int)path.Len(); i++ )
		leaf += path[ i ];
	return leaf;
}

static bool SfxReadTextA( LPCWSTR lpwszPath, CSfxStringA& data )
{
	HANDLE h = ::CreateFileW( lpwszPath, GENERIC_READ, FILE_SHARE_READ, NULL,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return false;
	DWORD size = ::GetFileSize( h, NULL );
	if( size == 0xFFFFFFFF )
	{
		::CloseHandle( h );
		return false;
	}
	char * buf = new char[ size + 1 ];
	DWORD got = 0;
	BOOL ok = ::ReadFile( h, buf, size, &got, NULL );
	::CloseHandle( h );
	buf[ got ] = 0;
	if( ok == FALSE )
	{
		delete [] buf;
		return false;
	}
	data = buf;
	delete [] buf;
	return true;
}

static bool SfxWriteTextA( LPCWSTR lpwszPath, const CSfxStringA& data )
{
	HANDLE h = ::CreateFileW( lpwszPath, GENERIC_WRITE, 0, NULL,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return false;
	DWORD written = 0;
	BOOL ok = ::WriteFile( h, (LPCSTR)data, (DWORD)data.Len(), &written, NULL );
	::CloseHandle( h );
	return ok != FALSE && written == data.Len();
}

static CSfxStringU SfxPathRestoreBase()
{
	CSfxStringU dir = SfxStateDir();
	if( dir.IsEmpty() != false )
		return dir;
	dir += L"\\pathrestore";
	return dir;
}

static void SfxPathRestoreWriteManifest()
{
	if( gPathRestoreDir.IsEmpty() != false )
		return;
	CreateFolderTreeQuiet( (LPCWSTR)gPathRestoreDir );
	CSfxStringU file = gPathRestoreDir;
	file += L"\\manifest.txt";
	CSfxStringA out;
	for( int i = 0; i < (int)gPathRestore.Size(); i++ )
	{
		CSfxStringU line = ( gPathRestore[ i ].existed != false ) ? L"E|" : L"N|";
		line += gPathRestore[ i ].path;
		line += L'|';
		line += gPathRestore[ i ].backup;
		line += L"\r\n";
		out += SfxUnicodeStringToMultiByte( line, CP_UTF8 );
	}
	SfxWriteTextA( (LPCWSTR)file, out );
}

static void SfxPathRestoreParseManifest()
{
	CSfxStringU file = SfxPathRestoreBase();
	if( file.IsEmpty() != false )
		return;
	file += L"\\manifest.txt";
	CSfxStringA data;
	if( SfxReadTextA( (LPCWSTR)file, data ) == false )
		return;
	CSfxStringU text = SfxMultiByteToUnicodeString( data, CP_UTF8 );
	int nStart = 0;
	for( int i = 0; i <= (int)text.Len(); i++ )
	{
		if( i < (int)text.Len() && text[ i ] != L'\n' && text[ i ] != L'\r' )
			continue;
		if( i > nStart )
		{
			CSfxStringU line = text.Mid( (unsigned)nStart, (unsigned)( i - nStart ) );
			line.Trim();
			CSfxStringU fields[ 3 ];
			int n = SfxSplitPipe( (LPCWSTR)line, fields, 3 );
			if( n >= 2 && fields[ 1 ].IsEmpty() == false )
			{
				SfxPathRestoreItem item;
				item.path = fields[ 1 ];
				item.existed = ( fields[ 0 ] == L"E" );
				if( n >= 3 )
					item.backup = fields[ 2 ];
				gPathRestore.Add( item );
			}
		}
		nStart = i + 1;
	}
}

int SfxApplyPathRestoreRecover()
{
	CSfxStringU base = SfxPathRestoreBase();
	if( base.IsEmpty() != false )
		return ERRC_NONE;
	CSfxStringU file = base;
	file += L"\\manifest.txt";
	if( ::GetFileAttributesW( (LPCWSTR)file ) == (DWORD)-1 )
		return ERRC_NONE;
	gPathRestoreDir = base;
	gPathRestore.Clear();
	SfxPathRestoreParseManifest();
	if( gPathRestore.Size() == 0 )
	{
		SfxDeletePathTree( (LPCWSTR)base );
		return ERRC_NONE;
	}
	WCHAR wszNum[ 64 ];
	wsprintfW( wszNum, L"[path-restore] recovering %d path(s) from the previous run",
			(int)gPathRestore.Size() );
	SfxLogAppend( wszNum );
	SfxApplyPathRestoreRevert();
	return ERRC_NONE;
}

static bool SfxDirWritable( LPCWSTR lpwszDir )
{
	CSfxStringU probe = lpwszDir;
	probe += L"\\.wtest";
	HANDLE h = ::CreateFileW( (LPCWSTR)probe, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
			FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return false;
	::CloseHandle( h );
	return true;
}

int SfxLockPortableData()
{
	if( strDataDir.IsEmpty() != false )
		return ERRC_NONE;
	CreateFolderTreeQuiet( (LPCWSTR)strDataDir );
	if( SfxDirWritable( (LPCWSTR)strDataDir ) == false )
	{
		WCHAR * pszLocal = NULL;
		size_t nLen = 0;
		if( _wdupenv_s( &pszLocal, &nLen, L"LOCALAPPDATA" ) == 0 && pszLocal != NULL )
		{
			CSfxStringU fallback = pszLocal;
			free( pszLocal );
			if( fallback.IsEmpty() == false )
			{
				fallback += L"\\7zSD\\";
				fallback += SfxLeafName( (LPCWSTR)strSfxFolder );
				fallback += L"\\Data";
				CreateFolderTreeQuiet( (LPCWSTR)fallback );
				strDataDir = fallback;
				CSfxStringU line = L"[portable] DataDir is not writable, using ";
				line += strDataDir;
				SfxLogAppend( line );
			}
		}
	}
	if( gPortableLockFile != INVALID_HANDLE_VALUE )
		return ERRC_NONE;
	CSfxStringU dir = SfxStateDir();
	if( dir.IsEmpty() != false )
		return ERRC_NONE;
	CSfxStringU file = dir;
	file += L"\\.lock";
	int nTimeout = 10000;
	LPCWSTR lpwszTimeout = GetTextConfigValue( CFG_LOCKTIMEOUT );
	if( lpwszTimeout != NULL && lpwszTimeout[ 0 ] != L'\0' )
	{
		int v = _wtoi( lpwszTimeout );
		if( v >= 0 && v <= 600000 )
			nTimeout = v;
	}
	for( int nElapsed = 0; ; nElapsed += 250 )
	{
		gPortableLockFile = ::CreateFileW( (LPCWSTR)file, GENERIC_READ | GENERIC_WRITE, 0, NULL,
				OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN, NULL );
		if( gPortableLockFile != INVALID_HANDLE_VALUE )
		{
			SfxLogAppend( L"[portable] locked" );
			return ERRC_NONE;
		}
		if( nElapsed >= nTimeout )
			break;
		::Sleep( 250 );
	}
	gPortableReadOnly = true;
	SfxLogAppend( L"[portable] another instance is running: save and restore are skipped" );
	return ERRC_NONE;
}

void SfxReleasePortableLock()
{
	if( gPortableLockFile != INVALID_HANDLE_VALUE )
	{
		::CloseHandle( gPortableLockFile );
		gPortableLockFile = INVALID_HANDLE_VALUE;
	}
}

/*---------------------------------------------------------------------------*/
// LiveMode= : work on a local copy of DataDir, sync the changes back on exit
/*---------------------------------------------------------------------------*/
static bool gLiveModeActive = false;
static CSfxStringU gLiveOrigDataDir;
static CSfxStringU gLiveWorkDir;
static CSfxStringU gLiveWorkRoot;
static CObjectVector<CSfxStringU> gLiveBaseline;

static bool SfxLiveSkipped( const CSfxStringU & rel )
{
	return lstrcmpiW( (LPCWSTR)rel, L"settings\\.lock" ) == 0;
}

static void SfxLiveMirror( LPCWSTR lpwszSrc, LPCWSTR lpwszDst, LPCWSTR lpwszRel,
		CObjectVector<CSfxStringU> * pBaseline, int & nFailures )
{
	CreateFolderTreeQuiet( lpwszDst );
	CSfxStringU mask = lpwszSrc;
	mask += L"\\*";
	WIN32_FIND_DATAW fd;
	HANDLE hFind = ::FindFirstFileW( (LPCWSTR)mask, &fd );
	if( hFind == INVALID_HANDLE_VALUE )
		return;
	do
	{
		if( lstrcmpW( fd.cFileName, L"." ) == 0 || lstrcmpW( fd.cFileName, L".." ) == 0 )
			continue;
		if( ( fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ) != 0 )
			continue;
		CSfxStringU rel = ( lpwszRel != NULL && lpwszRel[ 0 ] != L'\0' ) ? lpwszRel : L"";
		if( rel.IsEmpty() == false )
			rel += L'\\';
		rel += fd.cFileName;
		if( SfxLiveSkipped( rel ) != false )
			continue;
		CSfxStringU src = lpwszSrc;
		src += L'\\';
		src += fd.cFileName;
		CSfxStringU dst = lpwszDst;
		dst += L'\\';
		dst += fd.cFileName;
		if( ( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) != 0 )
		{
			SfxLiveMirror( (LPCWSTR)src, (LPCWSTR)dst, (LPCWSTR)rel, pBaseline, nFailures );
			continue;
		}
		DWORD dwAttr = ::GetFileAttributesW( (LPCWSTR)dst );
		if( dwAttr != (DWORD)-1 && ( dwAttr & FILE_ATTRIBUTE_READONLY ) != 0 )
			::SetFileAttributesW( (LPCWSTR)dst, FILE_ATTRIBUTE_NORMAL );
		if( ::CopyFileW( (LPCWSTR)src, (LPCWSTR)dst, FALSE ) == FALSE )
		{
			nFailures++;
			continue;
		}
		if( pBaseline != NULL )
			pBaseline->Add( rel );
	}
	while( ::FindNextFileW( hFind, &fd ) != FALSE );
	::FindClose( hFind );
}

static CSfxStringU SfxLivePackageName()
{
	CSfxStringU name = SfxLeafName( (LPCWSTR)strModulePathName );
	int nDot = name.ReverseFind( L'.' );
	if( nDot > 0 )
		name.ReleaseBuffer( nDot );
	if( name.IsEmpty() != false )
		name = L"SfxPackage";
	return name;
}

static bool SfxLiveEnvDir( LPCWSTR lpwszVar, CSfxStringU & out )
{
	WCHAR * psz = NULL;
	size_t nLen = 0;
	if( _wdupenv_s( &psz, &nLen, lpwszVar ) != 0 || psz == NULL )
		return false;
	if( psz[ 0 ] == L'\0' )
	{
		free( psz );
		return false;
	}
	out = psz;
	free( psz );
	return true;
}

void SfxLiveModeBegin()
{
	gLiveModeActive = false;
	gLiveBaseline.Clear();
	LPCWSTR lpwszLive = GetTextConfigValue( CFG_LIVEMODE );
	if( lpwszLive == NULL || lpwszLive[ 0 ] != L'1' )
		return;
	if( strDataDir.IsEmpty() != false )
		return;
	CSfxStringU name = SfxLivePackageName();
	CSfxStringU orig = strDataDir;
	CreateFolderTreeQuiet( (LPCWSTR)orig );
	if( SfxDirWritable( (LPCWSTR)orig ) == false )
	{
		CSfxStringU base;
		if( SfxLiveEnvDir( L"LOCALAPPDATA", base ) == false &&
				SfxLiveEnvDir( L"TEMP", base ) == false )
		{
			SfxLogAppend( L"[live] no local folder for the working copy" );
			return;
		}
		CSfxStringU fallback = base;
		fallback += L"\\SfxPortable\\";
		fallback += name;
		fallback += L"\\Data";
		if( CreateFolderTreeQuiet( (LPCWSTR)fallback ) == FALSE )
		{
			SfxLogAppend( L"[live] local fallback is not writable" );
			return;
		}
		SfxMakeLongPath( fallback );
		orig = fallback;
		CSfxStringU line = L"[live] DataDir is read-only, using ";
		line += orig;
		SfxLogAppend( line );
	}
	CSfxStringU base;
	if( SfxLiveEnvDir( L"LOCALAPPDATA", base ) == false &&
			SfxLiveEnvDir( L"TEMP", base ) == false )
	{
		SfxLogAppend( L"[live] no local folder for the working copy" );
		return;
	}
	CSfxStringU workRoot = base;
	workRoot += L"\\7zSFX\\Live\\";
	workRoot += name;
	workRoot += L"_";
	WCHAR wszPid[ 32 ];
	wsprintfW( wszPid, L"%u", (unsigned)::GetCurrentProcessId() );
	workRoot += wszPid;
	CSfxStringU work = workRoot;
	work += L"\\Data";
	if( CreateFolderTreeQuiet( (LPCWSTR)work ) == FALSE )
	{
		SfxLogAppend( L"[live] cannot create the working copy" );
		return;
	}
	SfxMakeLongPath( workRoot );
	SfxMakeLongPath( work );
	int nFailures = 0;
	SfxLiveMirror( (LPCWSTR)orig, (LPCWSTR)work, L"", &gLiveBaseline, nFailures );
	gLiveOrigDataDir = orig;
	gLiveWorkDir = work;
	gLiveWorkRoot = workRoot;
	gLiveModeActive = true;
	strDataDir = work;
	CSfxStringU line = L"[live] DataDir -> ";
	line += work;
	SfxLogAppend( line );
	if( nFailures > 0 )
	{
		WCHAR wszNum[ 64 ];
		wsprintfW( wszNum, L"[live] %d file(s) were not copied to the working folder", nFailures );
		SfxLogAppend( wszNum );
	}
}

void SfxLiveModeEnd()
{
	if( gLiveModeActive == false )
		return;
	gLiveModeActive = false;
	int nFailures = 0;
	CreateFolderTreeQuiet( (LPCWSTR)gLiveOrigDataDir );
	SfxLiveMirror( (LPCWSTR)gLiveWorkDir, (LPCWSTR)gLiveOrigDataDir, L"", NULL, nFailures );
	for( int i = 0; i < (int)gLiveBaseline.Size(); i++ )
	{
		CSfxStringU wf = gLiveWorkDir;
		wf += L'\\';
		wf += gLiveBaseline[ i ];
		if( ::GetFileAttributesW( (LPCWSTR)wf ) != (DWORD)-1 )
			continue;
		CSfxStringU of = gLiveOrigDataDir;
		of += L'\\';
		of += gLiveBaseline[ i ];
		DWORD attr = ::GetFileAttributesW( (LPCWSTR)of );
		if( attr != (DWORD)-1 )
		{
			if( ( attr & FILE_ATTRIBUTE_READONLY ) != 0 )
				::SetFileAttributesW( (LPCWSTR)of, FILE_ATTRIBUTE_NORMAL );
			::DeleteFileW( (LPCWSTR)of );
		}
	}
	if( nFailures == 0 )
	{
		SfxDeletePathTree( (LPCWSTR)gLiveWorkRoot );
		SfxLogAppend( L"[live] changes saved back" );
	}
	else
	{
		WCHAR wszNum[ 64 ];
		wsprintfW( wszNum, L"[live] %d file(s) failed to save; working copy kept", nFailures );
		SfxLogAppend( wszNum );
	}
	gLiveBaseline.Clear();
	strDataDir = gLiveOrigDataDir;
	gLiveOrigDataDir.Empty();
	gLiveWorkDir.Empty();
	gLiveWorkRoot.Empty();
}

static void SfxEnvLog( LPCWSTR lpwszName, bool fOk )
{
	CSfxStringU line = ( fOk != false ) ? L"[env] set " : L"[env] FAILED ";
	line += lpwszName;
	SfxLogAppend( line );
}

int SfxApplyEnvironment()
{
	LPCWSTR lpwszValue = GetTextConfigValue( CFG_TEMPDIR );
	if( lpwszValue != NULL && lpwszValue[ 0 ] != L'\0' )
	{
		CSfxStringU dir = lpwszValue;
		ReplaceVariablesEx( dir );
		if( dir == L"1" )
		{
			dir = SfxDataRoot();
			if( dir.IsEmpty() == false )
				dir += L"\\Temp";
		}
		if( dir.IsEmpty() == false )
		{
			CreateFolderTreeQuiet( (LPCWSTR)dir );
			BOOL a = ::SetEnvironmentVariableW( L"TMP", (LPCWSTR)dir );
			BOOL b = ::SetEnvironmentVariableW( L"TEMP", (LPCWSTR)dir );
			SfxEnvLog( L"TMP/TEMP", a != FALSE && b != FALSE );
		}
	}
	int nIndex = 0;
	while( ( lpwszValue = GetTextConfigValue( CFG_ENV, &nIndex ) ) != NULL )
	{
		nIndex++;
		CSfxStringU strValue = lpwszValue;
		ReplaceVariablesEx( strValue );
		int nSep = strValue.Find( L'=' );
		if( nSep <= 0 )
		{
			SfxLogAppend( L"[env] INVALID: expected NAME=value" );
			continue;
		}
		CSfxStringU strName = strValue.Left( nSep );
		CSfxStringU strVal = strValue.Mid( (unsigned)( nSep + 1 ),
				(unsigned)( strValue.Len() - nSep - 1 ) );
		strName.Trim();
		if( strName.IsEmpty() != false )
			continue;
		SfxEnvLog( (LPCWSTR)strName,
				::SetEnvironmentVariableW( (LPCWSTR)strName, (LPCWSTR)strVal ) != FALSE );
	}
	nIndex = 0;
	while( ( lpwszValue = GetTextConfigValue( CFG_ENVUNSET, &nIndex ) ) != NULL )
	{
		nIndex++;
		CSfxStringU strList = lpwszValue;
		int nStart = 0;
		for( int i = 0; i <= (int)strList.Len(); i++ )
		{
			if( i < (int)strList.Len() && strList[ i ] != L';' )
				continue;
			CSfxStringU strName = strList.Mid( (unsigned)nStart, (unsigned)( i - nStart ) );
			nStart = i + 1;
			strName.Trim();
			if( strName.IsEmpty() != false )
				continue;
			SfxEnvLog( (LPCWSTR)strName,
					::SetEnvironmentVariableW( (LPCWSTR)strName, NULL ) != FALSE );
		}
	}
	return ERRC_NONE;
}
/*---------------------------------------------------------------------------*/
// Uninstall= : extract uninst.exe from the module resources and write the
// manifest the uninstaller reads next to itself.
/*---------------------------------------------------------------------------*/
#if defined(_SFXTOOLS) || defined(_SFX_USE_UNINSTALL)
#include "resource.h"

static void SfxUninstLine( CSfxStringA & out, const CSfxStringU & text )
{
	CSfxStringU line = text;
	line += L"\r\n";
	out += SfxUnicodeStringToMultiByte( line, CP_UTF8 );
}

static void SfxUninstAddKey( CSfxStringA & out, int & nIndex, LPCWSTR lpwszKey,
		CObjectVector<CSfxStringU> & seen )
{
	CSfxStringU key = lpwszKey;
	ReplaceVariablesEx( key );
	key.Trim();
	if( key.IsEmpty() != false )
		return;
	for( int i = 0; i < (int)seen.Size(); i++ )
	{
		if( lstrcmpiW( (LPCWSTR)seen[ i ], (LPCWSTR)key ) == 0 )
			return;
	}
	seen.Add( key );
	WCHAR wszNum[ 16 ];
	wsprintfW( wszNum, L"%d", nIndex );
	CSfxStringU line = L"Registry";
	line += wszNum;
	line += L"=";
	line += key;
	SfxUninstLine( out, line );
	nIndex++;
}

static CSfxStringU SfxUninstProcessName( LPCWSTR lpwszRun )
{
	CSfxStringU run = lpwszRun;
	ReplaceVariablesEx( run );
	run.Trim();
	for( int nGuard = 0; nGuard < 4; nGuard++ )
	{
		if( run.IsEmpty() != false )
			return run;
		int nSpace = run.Find( L' ' );
		CSfxStringU head = ( nSpace > 0 ) ? run.Left( nSpace ) : run;
		if( head.IsEmpty() == false && head[ head.Len() - 1 ] == L':' )
		{
			if( nSpace > 0 )
				run = run.Mid( (unsigned)( nSpace + 1 ), (unsigned)( run.Len() - nSpace - 1 ) );
			else
				return CSfxStringU();
			continue;
		}
		break;
	}
	run.Trim();
	if( run.IsEmpty() != false )
		return run;
	if( run[ 0 ] == L'"' )
	{
		int nClose = run.Find( L'"', 1 );
		if( nClose > 1 )
			run = run.Mid( 1, (unsigned)( nClose - 1 ) );
	}
	else
	{
		int nSpace = run.Find( L' ' );
		if( nSpace > 0 )
			run = run.Left( nSpace );
	}
	int nPos = run.ReverseFind( L'\\' );
	if( nPos >= 0 )
		run = run.Mid( (unsigned)( nPos + 1 ), (unsigned)( run.Len() - nPos - 1 ) );
	return run;
}

static CSfxStringU SfxUninstPlainPath( const CSfxStringU & path )
{
	LPCWSTR p = path;
	if( wcsncmp( p, L"\\\\?\\UNC\\", 8 ) == 0 )
	{
		CSfxStringU plain = L"\\\\";
		plain += ( p + 8 );
		return plain;
	}
	if( wcsncmp( p, L"\\\\?\\", 4 ) == 0 )
		return CSfxStringU( p + 4 );
	return path;
}

static CSfxStringU SfxUninstCfgText( LPCWSTR lpwszParam )
{
	LPCWSTR lpwszValue = GetTextConfigValue( lpwszParam );
	CSfxStringU text;
	if( lpwszValue != NULL && lpwszValue[ 0 ] != L'\0' )
	{
		text = lpwszValue;
		ReplaceVariablesEx( text );
		text.Trim();
	}
	return text;
}

static bool SfxUninstRegStr( HKEY hKey, LPCWSTR lpwszName, const CSfxStringU & value )
{
	DWORD cb = (DWORD)( ( value.Len() + 1 ) * sizeof( WCHAR ) );
	return ::RegSetValueExW( hKey, lpwszName, 0, REG_SZ,
			(const BYTE *)(LPCWSTR)value, cb ) == ERROR_SUCCESS;
}

static bool SfxUninstRegDword( HKEY hKey, LPCWSTR lpwszName, DWORD value )
{
	return ::RegSetValueExW( hKey, lpwszName, 0, REG_DWORD,
			(const BYTE *)&value, sizeof( value ) ) == ERROR_SUCCESS;
}

static void SfxUninstDirSize( LPCWSTR lpwszDir, unsigned __int64 & size )
{
	WIN32_FIND_DATAW fd;
	CSfxStringU mask = lpwszDir;
	mask += L"\\*";
	HANDLE h = ::FindFirstFileW( (LPCWSTR)mask, &fd );
	if( h == INVALID_HANDLE_VALUE )
		return;
	do
	{
		if( fd.cFileName[ 0 ] == L'.' && ( fd.cFileName[ 1 ] == L'\0' ||
				( fd.cFileName[ 1 ] == L'.' && fd.cFileName[ 2 ] == L'\0' ) ) )
			continue;
		if( ( fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ) != 0 )
			continue;
		CSfxStringU child = lpwszDir;
		child += L'\\';
		child += fd.cFileName;
		if( ( fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) != 0 )
			SfxUninstDirSize( (LPCWSTR)child, size );
		else
			size += ( (unsigned __int64)fd.nFileSizeHigh << 32 ) | fd.nFileSizeLow;
	}
	while( ::FindNextFileW( h, &fd ) != FALSE );
	::FindClose( h );
}

static CSfxStringU SfxUninstKeyName()
{
	CSfxStringU key = SfxUninstCfgText( CFG_UNINSTALLKEY );
	if( key.IsEmpty() != false )
		key = SfxUninstCfgText( CFG_UNINSTALLDISPLAYNAME );
	if( key.IsEmpty() != false && lpwszTitle != NULL && lpwszTitle[ 0 ] != L'\0' )
	{
		key = lpwszTitle;
		ReplaceVariablesEx( key );
		key.Trim();
	}
	if( key.IsEmpty() != false )
	{
		key = strModulePathName;
		int nSlash = key.ReverseFind( L'\\' );
		if( nSlash >= 0 )
			key = key.Mid( (unsigned)( nSlash + 1 ), (unsigned)( key.Len() - nSlash - 1 ) );
		int nDot = key.ReverseFind( L'.' );
		if( nDot > 0 )
			key = key.Left( nDot );
	}
	CSfxStringU safe;
	for( int i = 0; i < (int)key.Len(); i++ )
	{
		WCHAR c = key[ i ];
		if( c < L' ' || c == L'\\' || c == L'/' || c == L':' || c == L'*' ||
				c == L'?' || c == L'"' || c == L'<' || c == L'>' || c == L'|' )
			c = L'_';
		safe += c;
	}
	safe.Trim();
	if( safe.IsEmpty() != false )
		safe = L"7zSFX Uninstall";
	return safe;
}

// Uninstall="1": add the program to Control Panel > Programs and Features
// (HKLM when the install is elevated, HKCU otherwise). Returns the full
// registry path to be removed by uninst.exe, or empty when skipped.
static CSfxStringU SfxUninstRegisterPanel( const CSfxStringU & dir,
		const CSfxStringU & exeName )
{
	LPCWSTR lpwszValue = GetTextConfigValue( CFG_UNINSTALLPANEL );
	if( lpwszValue != NULL && lpwszValue[ 0 ] == L'0' )
		return CSfxStringU();

	bool fAdmin = ( g_fInstallScopeEnabled != false ) ?
			( g_fInstallMachine != false ) : ( SfxIsElevated() != false );
	CSfxStringU keyName = SfxUninstKeyName();
	CSfxStringU sub = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\";
	sub += keyName;
	HKEY hRoot = ( fAdmin != false ) ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
	HKEY hKey = NULL;
	long rc = ::RegCreateKeyExW( hRoot, (LPCWSTR)sub, 0, NULL, REG_OPTION_NON_VOLATILE,
			KEY_SET_VALUE, NULL, &hKey, NULL );
	if( rc != ERROR_SUCCESS )
	{
		SfxLogAppend( L"[uninstall] cannot register in Control Panel" );
		return CSfxStringU();
	}

	CSfxStringU plainDir = SfxUninstPlainPath( dir );
	CSfxStringU exePath = plainDir;
	exePath += L'\\';
	exePath += exeName;

	CSfxStringU display = SfxUninstCfgText( CFG_UNINSTALLDISPLAYNAME );
	if( display.IsEmpty() != false )
		display = SfxUninstCfgText( CFG_TITLE );
	if( display.IsEmpty() != false && lpwszTitle != NULL && lpwszTitle[ 0 ] != L'\0' )
	{
		display = lpwszTitle;
		ReplaceVariablesEx( display );
		display.Trim();
	}
	if( display.IsEmpty() != false )
		display = keyName;

	CSfxStringU uninstall = L"\"";
	uninstall += exePath;
	uninstall += L"\"";
	CSfxStringU uninstallQuiet = uninstall;
	uninstallQuiet += L" /silent";

	SfxUninstRegStr( hKey, L"DisplayName", display );
	SfxUninstRegStr( hKey, L"InstallLocation", plainDir );
	SfxUninstRegStr( hKey, L"UninstallString", uninstall );
	SfxUninstRegStr( hKey, L"QuietUninstallString", uninstallQuiet );

	CSfxStringU icon = SfxUninstCfgText( CFG_UNINSTALLICON );
	if( icon.IsEmpty() != false )
		icon = exePath;
	else
	{
		icon.Replace( L"%UninstallExe%", exePath );
		icon.Replace( L"%InstallDir%", plainDir );
	}
	SfxUninstRegStr( hKey, L"DisplayIcon", icon );

	CSfxStringU version = SfxUninstCfgText( CFG_UNINSTALLVERSION );
	if( version.IsEmpty() == false )
		SfxUninstRegStr( hKey, L"DisplayVersion", version );
	CSfxStringU publisher = SfxUninstCfgText( CFG_UNINSTALLPUBLISHER );
	if( publisher.IsEmpty() == false )
		SfxUninstRegStr( hKey, L"Publisher", publisher );
	CSfxStringU url = SfxUninstCfgText( CFG_HOMEPAGEURL );
	if( url.IsEmpty() == false )
		SfxUninstRegStr( hKey, L"URLInfoAbout", url );

	SYSTEMTIME st;
	::GetLocalTime( &st );
	WCHAR wszDate[ 16 ];
	wsprintfW( wszDate, L"%04u%02u%02u", st.wYear, st.wMonth, st.wDay );
	SfxUninstRegStr( hKey, L"InstallDate", wszDate );

	unsigned __int64 bytes = 0;
	SfxUninstDirSize( (LPCWSTR)dir, bytes );
	DWORD kb = (DWORD)( bytes / 1024 );
	if( kb == 0 && bytes > 0 )
		kb = 1;
	SfxUninstRegDword( hKey, L"EstimatedSize", kb );
	SfxUninstRegDword( hKey, L"NoModify", 1 );
	SfxUninstRegDword( hKey, L"NoRepair", 1 );
	::RegCloseKey( hKey );

	CSfxStringU regPath = ( fAdmin != false ) ? L"HKLM\\" : L"HKCU\\";
	regPath += sub;
	SfxLogAppend( L"[uninstall] registered in Control Panel" );
	return regPath;
}

int SfxUninstallPrepare()
{
	LPCWSTR lpwszValue = GetTextConfigValue( CFG_UNINSTALL );
	if( lpwszValue == NULL || lpwszValue[ 0 ] != L'1' )
		return ERRC_NONE;

	// extractPath already reflects the folder chosen in the ExtractPath dialog
	CSfxStringU dir = extractPath;
	if( dir.IsEmpty() != false )
	{
		lpwszValue = GetTextConfigValue( CFG_INSTALLPATH );
		if( lpwszValue != NULL && lpwszValue[ 0 ] != L'\0' )
		{
			dir = lpwszValue;
			ReplaceVariablesEx( dir );
			SfxMakeLongPath( dir, (LPCWSTR)strSfxFolder );
		}
	}
	if( dir.IsEmpty() != false )
		return ERRC_NONE;
	CreateFolderTreeQuiet( (LPCWSTR)dir );

	CSfxStringU strName = L"uninst.exe";
	lpwszValue = GetTextConfigValue( CFG_UNINSTALLNAME );
	if( lpwszValue != NULL && lpwszValue[ 0 ] != L'\0' )
		strName = lpwszValue;

	HINSTANCE hInst = ::GetModuleHandleW( NULL );
	HRSRC hRes = ::FindResourceW( hInst, MAKEINTRESOURCEW( IDR_UNINST ), RT_RCDATA );
	if( hRes == NULL )
	{
		SfxLogAppend( L"[uninstall] resource not found" );
		return ERRC_NONE;
	}
	DWORD size = ::SizeofResource( hInst, hRes );
	HGLOBAL hMem = ::LoadResource( hInst, hRes );
	const void * pData = ( hMem != NULL ) ? ::LockResource( hMem ) : NULL;
	if( pData == NULL || size == 0 )
	{
		SfxLogAppend( L"[uninstall] resource is empty" );
		return ERRC_NONE;
	}
	CSfxStringU strFile = dir;
	strFile += L'\\';
	strFile += strName;
	HANDLE hFile = ::CreateFileW( (LPCWSTR)strFile, GENERIC_WRITE, 0, NULL,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( hFile == INVALID_HANDLE_VALUE )
	{
		SfxLogAppend( L"[uninstall] cannot write the uninstaller" );
		return ERRC_NONE;
	}
	DWORD written = 0;
	::WriteFile( hFile, pData, size, &written, NULL );
	::CloseHandle( hFile );

	CSfxStringA out;
	out += "# 7zsfx uninstall manifest\r\n";
	CSfxStringU line = L"InstallDir=";
	line += dir;
	SfxUninstLine( out, line );
	line = L"Admin=";
	line += ( ( g_fInstallScopeEnabled != false ) ? ( g_fInstallMachine != false ) : ( SfxIsElevated() != false ) ) ? L"1" : L"0";
	SfxUninstLine( out, line );
#ifdef _SFX_USE_BEGINPROMPTTIMEOUT
	lpwszValue = GetTextConfigValue( CFG_BEGINPROMPTTIMEOUT );
	if( lpwszValue != NULL && lpwszValue[0] != L'\0' )
	{
		long nCloseTimeout = StringToLong( lpwszValue );
		if( nCloseTimeout > 0 )
		{
			WCHAR wszTimeout[ 16 ];
			wsprintfW( wszTimeout, L"%d", (int)nCloseTimeout );
			line = L"CloseTimeout=";
			line += wszTimeout;
			SfxUninstLine( out, line );
		}
	}
#endif // _SFX_USE_BEGINPROMPTTIMEOUT
	if( lpwszTitle != NULL && lpwszTitle[0] != L'\0' )
	{
		line = L"Name=";
		line += lpwszTitle;
		SfxUninstLine( out, line );
	}
	if( strStartMenuFolder.IsEmpty() == false && g_fStartMenuFolderChecked != false )
	{
		bool fCommon = false;
		LPCWSTR lpwszShortcut;
		int nShortcutIndex = 0;
		while( (lpwszShortcut = GetTextConfigValue( CFG_SHORTCUT, &nShortcutIndex )) != NULL )
		{
			nShortcutIndex++;
			if( (lpwszShortcut[0]|0x20) == L'p' && (lpwszShortcut[1]|0x20) != L'u' )
				fCommon = true;
		}
		WCHAR wszBase[MAX_PATH + 1];
		wszBase[0] = L'\0';
		if( ::SHGetSpecialFolderPathW( NULL, wszBase, fCommon ? CSIDL_COMMON_PROGRAMS : CSIDL_PROGRAMS, FALSE ) != FALSE )
		{
			CSfxStringU smPath = wszBase;
			smPath += L'\\';
			smPath += strStartMenuFolder;
			line = L"StartMenuFolder=";
			line += smPath;
			SfxUninstLine( out, line );
		}
	}
	if( g_fDesktopShortcutChecked != false )
	{
		if( ( lpwszValue = GetTextConfigValue( CFG_DESKTOPSHORTCUT ) ) != NULL &&
				lpwszValue[0] != L'\0' )
		{
			CSfxStringU dsPath;
			if( ResolveShortcutPath( lpwszValue, dsPath ) != FALSE )
			{
				line = L"DesktopShortcut=";
				line += dsPath;
				SfxUninstLine( out, line );
			}
		}
	}

	CSfxStringU dataDir = SfxFileOpsDataDir();
	if( dataDir.IsEmpty() == false )
	{
		line = L"DataDir=";
		line += dataDir;
		SfxUninstLine( out, line );
	}

	bool fKeep = false;
	lpwszValue = GetTextConfigValue( CFG_UNINSTALLKEEPDATA );
	if( lpwszValue != NULL && lpwszValue[ 0 ] == L'1' )
		fKeep = true;
	line = L"KeepData=";
	line += ( fKeep != false ) ? L"1" : L"0";
	SfxUninstLine( out, line );

	line = L"Process=";
	bool fFirst = true;
	int nIndex = 0;
	while( ( lpwszValue = GetTextConfigValue( CFG_RUNPROGRAM, &nIndex ) ) != NULL )
	{
		nIndex++;
		CSfxStringU proc = SfxUninstProcessName( lpwszValue );
		if( proc.IsEmpty() != false )
			continue;
		if( fFirst == false )
			line += L';';
		line += proc;
		fFirst = false;
	}
	if( fFirst == false )
		SfxUninstLine( out, line );

	int nKey = 1;
	CObjectVector<CSfxStringU> seenKeys;
	LPCWSTR s_keyParams[ 3 ] = { CFG_REGISTRYCLEANUP, CFG_REGISTRYRESTORE, CFG_REGISTRYSAVE };
	for( int p = 0; p < 3; p++ )
	{
		nIndex = 0;
		while( ( lpwszValue = GetTextConfigValue( s_keyParams[ p ], &nIndex ) ) != NULL )
		{
			nIndex++;
			SfxUninstAddKey( out, nKey, lpwszValue, seenKeys );
		}
	}
	if( strPortableAppRoot.IsEmpty() == false )
		SfxUninstAddKey( out, nKey, (LPCWSTR)strPortableAppRoot, seenKeys );

	int nValue = 1;
	nIndex = 0;
	while( ( lpwszValue = GetTextConfigValue( CFG_REGISTRY, &nIndex ) ) != NULL )
	{
		nIndex++;
		CSfxStringU fields[ 5 ];
		int n = SfxSplitFields( lpwszValue, fields, 5 );
		if( n < 2 || fields[ 0 ].IsEmpty() != false || fields[ 1 ].IsEmpty() != false )
			continue;
		WCHAR wszNum[ 16 ];
		wsprintfW( wszNum, L"%d", nValue );
		CSfxStringU vline = L"Value";
		vline += wszNum;
		vline += L"=";
		vline += fields[ 0 ];
		vline += L'|';
		vline += fields[ 1 ];
		SfxUninstLine( out, vline );
		SfxUninstAddKey( out, nKey, (LPCWSTR)fields[ 0 ], seenKeys );
		nValue++;
	}

	CSfxStringU panelKey = SfxUninstRegisterPanel( dir, strName );
	if( panelKey.IsEmpty() == false )
		SfxUninstAddKey( out, nKey, (LPCWSTR)panelKey, seenKeys );

	CSfxStringU iniFile = dir;
	iniFile += L"\\uninstall.ini";
	SfxWriteTextA( (LPCWSTR)iniFile, out );
	SfxLogAppend( L"[uninstall] prepared" );
	return ERRC_NONE;
}
#endif