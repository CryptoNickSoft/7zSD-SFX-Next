/*---------------------------------------------------------------------------*/
/* File:        FileOps.cpp                                                  */
/* Description: Move=, Copy=, KillProcess= config parameters                 */
/*---------------------------------------------------------------------------*/
#include "stdafx.h"
#include "7zSfxModInt.h"
#include <tlhelp32.h>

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
