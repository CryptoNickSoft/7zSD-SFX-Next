/*---------------------------------------------------------------------------*/
/* File:        Helpers.cpp                                                  */
/* Created:     Sat, 30 Jul 2005 11:10:00 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Last update: Sun, 20 Mar 2016 07:07:28 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Revision:    3886                                                         */
/*---------------------------------------------------------------------------*/
/* Revision:    1697                                                         */
/* Updated:     Mon, 22 Mar 2010 11:16:07 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: New file stamp.                                              */
/*---------------------------------------------------------------------------*/
#include "stdafx.h"
#include "7zSfxModInt.h"
#ifdef _SFX_USE_IMAGES
	#include <olectl.h>
	#include <comdef.h>
#endif // _SFX_USE_IMAGES

// --- install log (optional, LogFile=) ---
void SfxLogInit()
{
	strLogFile.Empty();
	if( GetTextConfigValue( CFG_LOGFILE ) != NULL )
	{
		strLogFile = GetTextConfigValue( CFG_LOGFILE );
		// LogFile= may use module variables and environment variables (%TEMP%, %%T, ...)
		ReplaceVariablesEx( strLogFile );
		ExpandEnvironmentStrings( strLogFile );
		// relative LogFile is resolved against the module folder
		SfxMakeLongPath( strLogFile, strSfxFolder );
	}
	if( strLogFile.IsEmpty() == false )
	{
		// run header: the log is appended across runs, so mark where each one starts
		SYSTEMTIME st;
		::GetLocalTime( &st );
		WCHAR wszHdr[160];
		wsprintfW( wszHdr, L"=== %04u-%02u-%02u %02u:%02u:%02u pid=%u ===",
			(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
			(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
			(unsigned)::GetCurrentProcessId() );
		SfxLogAppend( wszHdr );
	}
}

// log is usable only after SfxLogInit() resolved LogFile=
bool SfxLogReady()
{
	return strLogFile.IsEmpty() == false;
}

void SfxLogAppend( LPCWSTR lpwszLine )
{
	if( strLogFile.IsEmpty() != false )
		return;
	if( nCleanMode & 8 ) // CleanMode bit 8: leave no auxiliary artifacts
		return;
	CSfxStringU lineU = lpwszLine;
	lineU += L"\r\n";
	CSfxStringA lineA = SfxUnicodeStringToMultiByte( lineU, CP_UTF8 );
	HANDLE h = ::CreateFileW( strLogFile, FILE_APPEND_DATA, FILE_SHARE_READ,
	                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return;
	DWORD wrote = 0;
	::WriteFile( h, (LPCVOID)(LPCSTR)lineA, lineA.Len(), &wrote, NULL );
	::CloseHandle( h );
}
// --- /install log ---

CSfxCurrentDirectory::CSfxCurrentDirectory( LPCWSTR lpwszNewFolder )
{
	DWORD dwSize = ::GetCurrentDirectory( 0, NULL );
	if( dwSize != 0 )
		::GetCurrentDirectory( dwSize, m_strDirectory.GetBuffer( dwSize ) );
	m_strDirectory.ReleaseBuffer();
	if( lpwszNewFolder != NULL && lpwszNewFolder[0] != L'\0' )
		::SetCurrentDirectory( lpwszNewFolder );
}

CSfxCurrentDirectory::~CSfxCurrentDirectory()
{
	if( m_strDirectory.IsEmpty() == false )
		::SetCurrentDirectory( m_strDirectory );
}
#ifdef _SFX_USE_ENVIRONMENT_OLD_VARS
void SfxAddEnvironmentVarInternal( LPCWSTR lpwszName, LPCWSTR lpwszValue, BOOL fUseAlias )
#else
void SfxAddEnvironmentVar( LPCWSTR lpwszName, LPCWSTR lpwszValue )
#endif // _SFX_USE_ENVIRONMENT_OLD_VARS
{
	CTextConfigPair	var;
	var.ID = lpwszName;
	var.String = lpwszValue;
	Variables.Add( var );
#ifdef _SFX_USE_ENVIRONMENT_OLD_VARS
	if( fUseAlias != FALSE )
	{
		CSfxStringU strAliasName = L"7z";
		strAliasName += lpwszName;
		SfxAddEnvironmentVarInternal( (LPCWSTR)strAliasName, lpwszValue, FALSE );
	}
#endif // _SFX_USE_ENVIRONMENT_OLD_VARS
}

static bool SfxGetValidTempPath( CSfxStringU &path )
{
	DWORD dwSize = ::GetTempPath( 1, path.GetBuffer(2) );
	path.ReleaseBuffer( 0 );
	if( dwSize <= 0 )
		return false;
	::GetTempPath( dwSize + 1, path.GetBuffer(dwSize + 1) );
	path.ReleaseBuffer( dwSize );
	// %TEMP% must point to an existing directory
	DWORD attrs = ::GetFileAttributesW( (LPCWSTR)path );
	return ( attrs != (DWORD)-1 && ( attrs & FILE_ATTRIBUTE_DIRECTORY ) != 0 );
}

static CSfxStringU	g_sfxFallbackTempBase;

static bool SfxGetFallbackTempPath( CSfxStringU &path )
{
	static const int folderIds[] = { CSIDL_LOCAL_APPDATA, CSIDL_APPDATA, CSIDL_PROFILE };
	for( int i = 0; i < 3; i++ )
	{
		WCHAR s[MAX_PATH + 2];
		s[0] = 0;
		if( ::SHGetFolderPathW( NULL, folderIds[i] | CSIDL_FLAG_CREATE, NULL, 0, s ) == S_OK && s[0] != 0 )
		{
			CSfxStringU base = s;
			if( base.Len() > 0 && base[base.Len() - 1] != L'\\' )
				base += L'\\';
			base += L"7zSFX_Temp";
			if( ::CreateDirectoryW( (LPCWSTR)base, NULL ) || ::GetLastError() == ERROR_ALREADY_EXISTS )
			{
				g_sfxFallbackTempBase = (LPCWSTR)base; // without trailing slash
				base += L'\\';
				path = base;
				return true;
			}
		}
	}
	return false;
}

// Remove the fallback temp base folder if it is now empty.
void SfxCleanupFallbackTemp()
{
	if( g_sfxFallbackTempBase.IsEmpty() )
		return;
	// RemoveDirectory succeeds only if the directory is empty.
	if( ::RemoveDirectoryW( (LPCWSTR)g_sfxFallbackTempBase ) != FALSE )
		g_sfxFallbackTempBase.Empty();
}

// Append a number in base36 (0-9a-z) without leading zeros to *pos.
static void AppendBase36W( LPWSTR &pos, DWORD v )
{
	WCHAR rev[12];
	int n = 0;
	do {
		DWORD d = v % 36;
		rev[n++] = (WCHAR)( ( d < 10 ) ? ( L'0' + d ) : ( L'a' + d - 10 ) );
		v /= 36;
	} while( v );
	while( n > 0 )
		*pos++ = rev[--n];
}

CSfxStringU CreateTempName( LPCWSTR lpwszFormat )
{
	CSfxStringU path;
	if( SfxGetValidTempPath(path) == false )
		SfxGetFallbackTempPath(path);

	// Unique, short base: "base36(PID).base36(sequence)". base36 has no leading
	// zeros, so this is the smallest name that stays unique per process and per
	// call. Two concurrently running SFX instances therefore never resolve to
	// the same temporary folder/file, so cleanup performed by one can never
	// delete files the other still uses.
	static volatile DWORD s_seq = 0;
	DWORD dwPid = ::GetCurrentProcessId();
	DWORD dwSeq = ++s_seq & 0xFFFF;

	WCHAR pre[96];
	int k = 0;
	// TempPrefix= : optional user prefix, already sanitized in SetConfigVariables
	for( int i = 0; i < (int)strTempPrefix.Len() && k < 40; i++ )
		pre[k++] = strTempPrefix[i];
	DWORD v = dwPid; WCHAR rev[12]; int n = 0;
	do { DWORD d = v % 36; rev[n++] = (WCHAR)((d < 10) ? (L'0' + d) : (L'a' + d - 10)); v /= 36; } while( v );
	while( n > 0 && k < 90 ) pre[k++] = rev[--n];
	pre[k++] = L'.';
	v = dwSeq; n = 0;
	do { DWORD d = v % 36; rev[n++] = (WCHAR)((d < 10) ? (L'0' + d) : (L'a' + d - 10)); v /= 36; } while( v );
	while( n > 0 && k < 90 ) pre[k++] = rev[--n];
	pre[k] = 0;

	// Build "<base><sep><pid>.<seq>[.suffix]" via wsprintf and assign it with
	// operator= (reliable for CSfxStringU). The base from SfxGetValidTempPath
	// already ends with a backslash.
	WCHAR full[MAX_PATH + 96];
	WCHAR tail[96];
	int baseEnd = path.Len();
	int hasSep = ( baseEnd > 0 && (path[baseEnd-1] == L'\\' || path[baseEnd-1] == L'/') );
	if( lpwszFormat[0] == 0 )
		wsprintfW( tail, L"%s", pre );
	else
		wsprintfW( tail, L"%s.%s", pre, lpwszFormat );
	if( hasSep )
		wsprintfW( full, L"%s%s", (LPCWSTR)path, tail );
	else
		wsprintfW( full, L"%s\\%s", (LPCWSTR)path, tail );
	path = full;
	return path;
}

LPCWSTR IsSubString( LPCWSTR lpwszString, LPCWSTR lpwszSubString )
{
	int nLength = lstrlenW( lpwszSubString );
	if( lstrlenW( lpwszString ) >= nLength &&
		_wcsnicmp( lpwszString, lpwszSubString, nLength ) == 0 )
		return lpwszString + nLength;
	return NULL;
}

LPCWSTR LoadQuotedString( LPCWSTR lpwszSrc, CSfxStringU & result )
{
	if( *lpwszSrc == L'\"' )
	{
		lpwszSrc++;
		while( *lpwszSrc != L'\0' && *lpwszSrc != L'\"' )
		{
			result += *lpwszSrc;
			lpwszSrc++;
		}
		if( *lpwszSrc != L'\0' )
			lpwszSrc++;
	}
	else
	{
		while( *lpwszSrc != L'\0' && ((unsigned)*lpwszSrc) > L' ' )
		{
			result += *lpwszSrc;
			lpwszSrc++;
		}
	}

	SKIP_WHITESPACES_W( lpwszSrc );
	return lpwszSrc;
}


CSfxStringU SfxMultiByteToUnicodeString( const CSfxStringA &srcString, UINT codePage )
{
	CSfxStringU resultString;
	if( srcString.IsEmpty() == false )
	{
		int numChars = MultiByteToWideChar( codePage, 0, srcString, srcString.Len(),
											resultString.GetBuffer(srcString.Len()), 
											srcString.Len() + 1 );
		resultString.ReleaseBuffer(numChars);
	}
	return resultString;
}


CSfxStringA SfxUnicodeStringToMultiByte( const CSfxStringU &srcString, UINT codePage )
{
	CSfxStringA resultString;
	if( srcString.IsEmpty() == false )
	{
		int numRequiredBytes = srcString.Len() * 2;
		int numChars = WideCharToMultiByte(	codePage, 0, srcString, srcString.Len(),
											resultString.GetBuffer(numRequiredBytes), 
											numRequiredBytes + 1, NULL, NULL );
		resultString.ReleaseBuffer(numChars);
	}
	return resultString;
}

int DeleteUseOverwriteFlags( LPCWSTR lpwszPath )
{
	if( DeleteFileOrDirectoryAlways( lpwszPath ) == FALSE )
	{
		DWORD dwLastError = ::GetLastError();
		if( (dwLastError == ERROR_ACCESS_DENIED || dwLastError == ERROR_SHARING_VIOLATION) 
				&& (OverwriteFlags&OVERWRITE_FLAG_SKIP_LOCKED) != 0 )
		{
			return SFX_OM_SKIP;
		}
		return SFX_OM_ERROR;
	}
	return SFX_OM_OVERWRITE;
}

int GetOverwriteMode( LPCWSTR lpwszPath, FILETIME * fileTime )
{
	WIN32_FIND_DATA	fd;
	HANDLE hFind = ::FindFirstFile( lpwszPath, &fd );
	if( hFind == INVALID_HANDLE_VALUE )
		return SFX_OM_OVERWRITE;
	::FindClose( hFind );
	if( fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY )
	{
		::SetLastError( ERROR_CURRENT_DIRECTORY );
		return SFX_OM_ERROR;
	}
	if( OverwriteMode == OVERWRITE_MODE_ALL )
		return DeleteUseOverwriteFlags( lpwszPath );

	// OverwriteMode: none, older or confirm
	if( OverwriteMode == OVERWRITE_MODE_OLDER )
	{
		if( CompareFileTime( &fd.ftLastWriteTime, fileTime ) >= 0 )
				return SFX_OM_SKIP;
		return DeleteUseOverwriteFlags( lpwszPath );
	}
	// OverwriteMode: none or confirm
	return SFX_OM_SKIP;
}

BOOL SfxCreateDirectory( LPCWSTR lpwszPath )
{
	if( ::CreateDirectory( lpwszPath, NULL ) == FALSE )
	{
		DWORD dwLastError;
		if( (dwLastError = ::GetLastError()) != ERROR_ALREADY_EXISTS )
		{
			::SetLastError( dwLastError );
			return FALSE;
		}
		DWORD	dwAttributes = GetFileAttributes( lpwszPath );
		if( dwAttributes != (DWORD)-1 && (dwAttributes&FILE_ATTRIBUTE_DIRECTORY) == 0 )
		{
			::SetLastError( dwLastError );
			return FALSE;
		}
	}
	return TRUE;
}

void ExpandEnvironmentStrings( CSfxStringU & ustr )
{
	CSfxStringU	dst;

	DWORD dwSize = ::ExpandEnvironmentStrings( ustr, dst.GetBuffer(1), 1 );
	if( dwSize == 0 )
		return;
	::ExpandEnvironmentStrings( ustr, dst.GetBuffer(dwSize+1), dwSize+1 );
	dst.ReleaseBuffer();
	ustr = dst;
}


bool ReadConfig( IInStream * inStream, LPCSTR startID, LPCSTR endID, CSfxStringA &stringResult )
{
	inStream->Seek( 0, STREAM_SEEK_SET, NULL );
	stringResult.Empty();
	
	const int kBufferSize = (1 << 12);

	Byte buffer[kBufferSize];
	int signatureStartSize = lstrlenA(startID);
	int signatureEndSize = lstrlenA(endID);
  
	UInt32 numBytesPrev = 0;
	bool writeMode = false;
	UInt64 posTotal = 0;
	while( true )
	{
		if( posTotal > (1 << 20) )
			return ( stringResult.IsEmpty() == false );
		UInt32 numReadBytes = kBufferSize - numBytesPrev;
		UInt32 processedSize;
		if( inStream->Read(buffer + numBytesPrev, numReadBytes, &processedSize) != S_OK || processedSize == 0 )
			return false;
		UInt32 numBytesInBuffer = numBytesPrev + processedSize;
		UInt32 pos = 0;
		while( true )
		{ 
			if( writeMode != false )
			{
				if( (Int32)pos > (Int32)(numBytesInBuffer - signatureEndSize) )
					break;
				if( memcmp(buffer + pos, endID, signatureEndSize) == 0 )
					return true;
				char b = buffer[pos];
				if( b == 0 )
					return false;
				stringResult += b;
				pos++;
			}
			else
			{
				if( (Int32)pos > (Int32)(numBytesInBuffer - signatureStartSize) )
					break;
				if( memcmp(buffer + pos, startID, signatureStartSize) == 0 )
				{
					writeMode = true;
					pos += signatureStartSize;
				}
				else
					pos++;
			}
		}
		numBytesPrev = numBytesInBuffer - pos;
		posTotal += pos;
		memmove(buffer, buffer + pos, numBytesPrev);
	}
}

bool ReadFullConfig( IInStream * inStream, CSfxStringA &stringResult )
{
	inStream->Seek( 0, STREAM_SEEK_SET, NULL );
	stringResult.Empty();
	const UInt32 kLimit = 1 << 21;
	Byte * data = new Byte[ kLimit ];
	if( data == NULL )
		return false;
	UInt32 total = 0;
	while( total < kLimit )
	{
		UInt32 processed = 0;
		if( inStream->Read( data + total, kLimit - total, &processed ) != S_OK || processed == 0 )
			break;
		total += processed;
	}
	const UInt32 kStartLen = (UInt32)lstrlenA( kSignatureConfigStart ) - 1;
	const UInt32 kEndLen = (UInt32)lstrlenA( kSignatureConfigEnd ) - 1;
	UInt32 start = 0;
	bool foundStart = false;
	for( UInt32 i = 0; i + kStartLen <= total; ++i )
	{
		if( memcmp( data + i, kSignatureConfigStart, kStartLen ) == 0 )
		{
			start = i;
			foundStart = true;
			break;
		}
	}
	bool ok = false;
	UInt32 endPos = 0;
	if( foundStart != false )
	{
		UInt32 p = start;
		for( ;; )
		{
			UInt32 headerEnd = 0;
			for( UInt32 i = p + kStartLen; i < total && i < p + kStartLen + 120; ++i )
			{
				if( data[ i ] == '!' )
				{
					headerEnd = i + 1;
					break;
				}
			}
			if( headerEnd == 0 )
				break;
			UInt32 q = 0;
			for( UInt32 i = headerEnd; i + kEndLen <= total; ++i )
			{
				if( memcmp( data + i, kSignatureConfigEnd, kEndLen ) == 0 )
				{
					q = i;
					break;
				}
			}
			if( q == 0 )
				break;
			UInt32 markerEnd = 0;
			const UInt32 after = q + kEndLen;
			if( after < total && data[ after ] == '!' )
			{
				markerEnd = after + 1;
				if( markerEnd < total && data[ markerEnd ] == ':' )
				{
					for( UInt32 i = markerEnd + 1; i < total && i < markerEnd + 120; ++i )
					{
						if( data[ i ] == '!' )
						{
							markerEnd = i + 1;
							break;
						}
					}
				}
			}
			else if( after < total && data[ after ] == ':' )
			{
				for( UInt32 i = after + 1; i < total && i < after + 120; ++i )
				{
					if( data[ i ] == '!' )
					{
						markerEnd = i + 1;
						break;
					}
				}
			}
			if( markerEnd == 0 )
				break;
			endPos = markerEnd;
			UInt32 n = endPos;
			while( n < total && ( data[ n ] == '\r' || data[ n ] == '\n' || data[ n ] == ' ' || data[ n ] == '\t' ) )
				++n;
			if( n + kStartLen <= total && memcmp( data + n, kSignatureConfigStart, kStartLen ) == 0 )
			{
				p = n;
				continue;
			}
			break;
		}
		if( endPos > start )
		{
			while( endPos > start && ( data[ endPos - 1 ] == '\r' || data[ endPos - 1 ] == '\n' ||
					data[ endPos - 1 ] == ' ' || data[ endPos - 1 ] == '\t' ) )
				--endPos;
			stringResult.GetBuffer( endPos - start + 1 );
			for( UInt32 i = start; i < endPos; ++i )
				stringResult += (char)data[ i ];
			ok = stringResult.IsEmpty() == false;
		}
	}
	delete [] data;
	return ok;
}

static int nCfgLineNumber = 1;

static bool IsDelimitChar( char c )
{
	if( c == 0x0A )
	{
		nCfgLineNumber++;
		return true;
	}
	return( c == ' ' || c == 0x0D || c == '\0' || c == '\t' );
}

static CSfxStringA GetIDString( const char *string, int &finishPos )
{
	CSfxStringA result;
	for( finishPos = 0; true; finishPos++ )
	{
		char c = string[finishPos];
		if( IsDelimitChar(c) || c == '=' )
			return result;
		result += c;
	}
}


static bool WaitNextLine( const CSfxStringA &string, int &pos )
{
	for( ; pos < (int)string.Len(); pos++ )
		if( string[pos] == 0x0A )
		{
			nCfgLineNumber++;
			return true;
		}
	return false;
}

static bool SkipSpaces(const CSfxStringA &string, int &pos)
{
	for( ;pos < (int)string.Len(); pos++ )
	{
		char c = string[pos];
		if( !IsDelimitChar(c) )
		{
			if( c != ';' )
				return true;
			if( !WaitNextLine(string, pos) )
				return false;
		}
	}
	return false;
}

#ifdef _SFX_USE_TEST
	void WriteStdoutChar( WCHAR wc )
	{
		DWORD	dwWrited;
		char	buf[3];
		buf[0] = (char)wc; buf[1] = '\r'; buf[2] = '\n';
		::WriteFile( ::GetStdHandle(STD_OUTPUT_HANDLE), buf, 3, &dwWrited, NULL );
	}
#endif // _SFX_USE_TEST

bool ReportCfgError( const CSfxStringA &string, int pos, bool fromCmdLine )
{
#ifdef _SFX_USE_TEST
	if( nTestModeType == TMT_DIALOGS_TO_STDOUT )
	{
		WriteStdoutChar( TSD_ERROR );
		return false;
	}
#endif // _SFX_USE_TEST
	CSfxStringA messageUTF8;
	for( int i = pos; string[i] != '\0' && string[i] != 0x0A && string[i] != 0x0D; i++ )
		messageUTF8 += string[i];
	CSfxStringU messageUnicode = SfxMultiByteToUnicodeString( messageUTF8, CP_UTF8 );
	if( fromCmdLine == false )
		SfxErrorDialog( FALSE, ERR_CONFIG_DATA, nCfgLineNumber, (LPCWSTR)messageUnicode );
	else
		SfxErrorDialog( FALSE, ERR_CONFIG_CMDLINE, (LPCWSTR)messageUnicode );
	return false;
}

CTextConfigPair * GetConfigPair( LPCWSTR id, int * pFrom )
{
	int nFrom = (pFrom == NULL) ? 0: (*pFrom);
	for( int i = nFrom; i < (int)gConfig.Size(); i++ )
		if( lstrcmp( gConfig[i].ID, id ) == 0 )
		{
			if( pFrom != NULL )
				*pFrom = i;
			return (CTextConfigPair *)(&(gConfig[i]));
		}
		
	return NULL;
}

int GetHexChar( WCHAR sym )
{
	if( sym >= L'0' && sym <= L'9' )
		return sym-L'0';
	if( sym >= L'a' && sym <= L'z' )
		return sym-L'a'+10;
	if( sym >= L'A' && sym <= L'Z' )
		return sym-L'A'+10;
	return -1;
}

int GetHexSymbol( LPCWSTR lpszChars )
{
	int cc;
	if( (cc = GetHexChar(lpszChars[0])<<4) >= 0 && (cc |= GetHexChar(lpszChars[1])) >= 0 )
		return cc;
	return -1;
}

void ReplaceHexChars( CSfxStringU& str )
{
	CSfxStringU result;
	LPCWSTR src = str;
	int	c1, c2;
	while( *src != L'\0' )
	{
		if( src[0] == L'~' && src[1] == L'x' && (c1 = GetHexSymbol(src+2)) >= 0 )
		{
			// ANSI char
			CSfxStringA atmp = (CHAR)c1;
			CSfxStringU utmp;
			utmp = SfxMultiByteToUnicodeString( atmp, CP_ACP );
			result += utmp;
			src += 4;
		}
		else
			if( src[0] == L'~' && src[1] == L'X' &&
					(c1 = GetHexSymbol(src+2)) >= 0 && (c2 = GetHexSymbol(src+4)) >= 0 )
			{
				// Unicode char
				WCHAR	wc = (WCHAR)((c1<<8) | c2);
				result += wc;
				src += 6;
			}
			else
			{
				result += *src;
				src++;
			}
	}
	str = result;
}

void DeleteParams( LPCWSTR lpwszName  )
{
	for( int  i = 0; i < (int)gConfig.Size(); i++ )
	{
		if( lstrcmp( (LPCWSTR)(gConfig[i].ID), lpwszName ) == 0 )
		{
			gConfig.Delete( i );
			i--;
		}
	}
}

bool GetTextConfig( const CSfxStringA &string, bool fromCmdLine )
{
	static LPCWSTR MultipleParameters[] = {
		CFG_GUIFLAGS,
		CFG_MISCFLAGS,
		CFG_RUNPROGRAM,
		CFG_AUTOINSTALL,
		CFG_SHORTCUT,
		CFG_DELETE,
		CFG_EXECUTEFILE,
		CFG_SETENVIRONMENT,
		CFG_REGISTRY,
		CFG_REGISTRYCLEANUP,
		CFG_REGISTRYRESTORE,
		CFG_REGISTRYSAVE,
		CFG_ENV,
		CFG_ENVUNSET,
		CFG_INIWRITE,
		CFG_WAITPROCESS,
		CFG_LINKDIR,
		CFG_PATHRESTORE,
		CFG_REGISTRYIMPORT,
		CFG_REGISTRYEXPORT,
		CFG_REGISTRYDELTA,
#ifdef _SFX_USE_CONFIG_EARLY_EXECUTE
		CFG_EXECUTE_ON_LOAD,
		CFG_PREEXTRACT,
#endif // _SFX_USE_CONFIG_EARLY_EXECUTE
#ifdef _SFX_USE_EXTRACT_MASK
		CFG_EXTRACTMASK_INCLUDE,
		CFG_EXTRACTMASK_EXCLUDE,
#endif // _SFX_USE_EXTRACT_MASK
		NULL
	};

	int pos = 0;

	/////////////////////
	// read strings
	CSfxStringA message;
	while (true)
	{
		if( !SkipSpaces(string, pos) )
			break;
		CTextConfigPair pair;
		int startPos = pos;
		int finishPos;
		// ID name
		pair.ID = SfxMultiByteToUnicodeString( GetIDString( ((const char *)string) + pos, finishPos ), CP_UTF8 );
		if( finishPos == 0 )
			return ReportCfgError( string, startPos, fromCmdLine );
		pos += finishPos;
		if( !SkipSpaces(string, pos) )
			return ReportCfgError( string, startPos, fromCmdLine );
		if (string[pos] != '=')
			return ReportCfgError( string, startPos, fromCmdLine );
		pos++;
		if( !SkipSpaces(string, pos) )
			return ReportCfgError( string, startPos, fromCmdLine );
		if( string[pos] != '\"' )
		{
			if( string[pos] == '-' )
			{
				DeleteParams( pair.ID );
				pos++;
				continue;
			}
			return ReportCfgError( string, startPos, fromCmdLine );
		}
		pos++;
		message.Empty();
#ifdef _SFX_USE_RTF_CONTROL
Loc_RTF:
		if( strncmp( ((const char *)string)+pos, "{\\rtf", 5 ) == 0 )
		{
			while( string[pos] != '\0' && string[pos] != '\"' )
			{
				if( string[pos] == '\\' && string[pos+1] == '\"' )
					pos++;
				message += string[pos++];
			}
			if( string[pos] != '\0' )
				pos++;
		}
		else
#endif // _SFX_USE_RTF_CONTROL
		{
			while( true )
			{
#ifdef _SFX_USE_RTF_CONTROL
				if( strncmp( ((const char *)string)+pos, "{\\rtf", 5 ) == 0 )
					goto Loc_RTF;
#endif // _SFX_USE_RTF_CONTROL
				if( pos >= (int)string.Len() )
					return ReportCfgError( string, startPos, fromCmdLine );
				char c = string[pos++];
				if( c == '\"' )
					break;
				if( c == '\\' )
				{
					char c = string[pos++];
					switch(c)
					{
					case 'n':
						message += '\n';
						break;
					case 't':
						message += '\t';
						break;
					case '\\':
						message += '\\';
						break;
					case '\"':
						message += '\"';
						break;
					default:
						message += '\\';
						message += c;
						break;
					}
				}
				else
					message += c;
			}
		}
		pair.String = SfxMultiByteToUnicodeString( message, CP_UTF8 );
		ReplaceHexChars( pair.String );
		if( lstrcmp( pair.ID, CFG_SETENVIRONMENT ) == 0 )
		{
			if( pair.String.Find( L'=') <= 0 )
				return ReportCfgError( string, startPos, fromCmdLine );
		}
		LPCWSTR * mp = MultipleParameters;
		while( *mp != NULL )
		{
			if( wcsncmp( pair.ID, *mp, lstrlen(*mp) ) == 0 )
				break;
			mp++;
		}
		if( *mp != NULL )
		{
			// Multiple parameter, add to list
			gConfig.Add( pair );
		}
		else
		{
			// Single parameter
			CTextConfigPair * pPair;
			if( (pPair=GetConfigPair(pair.ID, NULL)) != NULL )
				pPair->String = (LPCWSTR)(pair.String);
			else
				gConfig.Add( pair );
		}
	}
	return true;
}


LPCWSTR GetTextConfigValue( LPCWSTR id, int * pFrom )
{
	CTextConfigPair * pPair = GetConfigPair( id, pFrom );
	if( pPair != NULL )
		return pPair->String;
	return NULL;
}

BOOL CreateFolderTree( LPCWSTR lpwszPath )
{
	CSfxStringU strLongPath = lpwszPath;
	SfxMakeLongPath( strLongPath );
	lpwszPath = strLongPath;
	int nLength = ::lstrlen( lpwszPath );
	CSfxStringU	Path2 = lpwszPath;
	LPWSTR lpwszPath2 = Path2.GetBuffer(0);
	if( lpwszPath[nLength-1] == L'\\' || lpwszPath[nLength-1] == '/' )
	{
		lpwszPath2[nLength-1] = L'\0';
		nLength--;
	}
	int i = nLength;
	while( TRUE )
	{
		if( SfxCreateDirectory( lpwszPath2 ) != FALSE )
			break;
		for( ; i > 0 && lpwszPath2[i] != L'/' && lpwszPath2[i] != L'\\'; i-- );
		if( i == 0 )
		{
			if( nLength == 2 &&
					(lpwszPath[0]|0x20) >= L'a' && (lpwszPath[0]|0x20) <= L'z' &&
						lpwszPath[1] == L':' )
				return TRUE;
			SfxErrorDialog( TRUE, ERR_CREATE_FOLDER, lpwszPath );
			return FALSE;
		}
		lpwszPath2[i] = L'\0';
	}
	
	FILETIME	ftTmp;
	::GetSystemTimeAsFileTime( &ftTmp );
	if( (GetFileAttributes(lpwszPath2)&FILE_ATTRIBUTE_DIRECTORY) == 0 &&
			GetOverwriteMode(lpwszPath2, &ftTmp ) != SFX_OM_OVERWRITE )
	{
		return FALSE;
	}
	
	if( SfxCreateDirectory( lpwszPath2 ) == FALSE )
	{
		SfxErrorDialog( TRUE, ERR_CREATE_FOLDER, lpwszPath2 );
		return FALSE;
	}
	
	while( i < nLength )
	{
		memcpy( lpwszPath2+i, lpwszPath+i, nLength-i+1 );
		if( lpwszPath2[i] != L'\0' )
			i++;
		while( lpwszPath2[i] != L'\0' && lpwszPath2[i] != L'\\' && lpwszPath2[i] != L'/' ) i++;
		lpwszPath2[i] = L'\0';
		if( SfxCreateDirectory( lpwszPath2 ) == FALSE )
		{
			SfxErrorDialog( TRUE, ERR_CREATE_FOLDER, lpwszPath2 );
			return FALSE;
		}
	}

	return TRUE;
}

// Same as CreateFolderTree, but never shows a dialog. The portable profile
// uses it: an unusable DataDir must degrade quietly instead of stopping the
// whole package with a message box nobody can see.
BOOL CreateFolderTreeQuiet( LPCWSTR lpwszPath )
{
	if( lpwszPath == NULL || lpwszPath[0] == L'\0' )
		return FALSE;
	CSfxStringU strLongPath = lpwszPath;
	SfxMakeLongPath( strLongPath );
	lpwszPath = strLongPath;
	int nLength = ::lstrlen( lpwszPath );
	if( nLength <= 0 )
		return FALSE;
	CSfxStringU Path2 = lpwszPath;
	LPWSTR lpwszPath2 = Path2.GetBuffer(0);
	if( lpwszPath2 == NULL )
		return FALSE;
	if( lpwszPath2[nLength-1] == L'\\' || lpwszPath2[nLength-1] == L'/' )
	{
		lpwszPath2[nLength-1] = L'\0';
		nLength--;
	}
	// an existing object that is not a folder blocks the whole tree
	DWORD dwAttr = ::GetFileAttributesW( lpwszPath2 );
	if( dwAttr != (DWORD)-1 && (dwAttr & FILE_ATTRIBUTE_DIRECTORY) == 0 )
		return FALSE;

	int i = nLength;
	while( TRUE )
	{
		if( SfxCreateDirectory( lpwszPath2 ) != FALSE )
			break;
		for( ; i > 0 && lpwszPath2[i] != L'/' && lpwszPath2[i] != L'\\'; i-- );
		if( i == 0 )
		{
			if( nLength == 2 &&
					(lpwszPath[0]|0x20) >= L'a' && (lpwszPath[0]|0x20) <= L'z' &&
						lpwszPath[1] == L':' )
				return TRUE;
			return FALSE;
		}
		lpwszPath2[i] = L'\0';
	}

	while( i < nLength )
	{
		memcpy( lpwszPath2+i, lpwszPath+i, nLength-i+1 );
		if( lpwszPath2[i] != L'\0' )
			i++;
		while( lpwszPath2[i] != L'\0' && lpwszPath2[i] != L'\\' && lpwszPath2[i] != L'/' ) i++;
		lpwszPath2[i] = L'\0';
		if( SfxCreateDirectory( lpwszPath2 ) == FALSE )
			return FALSE;
	}
	return TRUE;
}

// Returns TRUE if the file is currently open without FILE_SHARE_DELETE by
// another process (i.e. deleting it now would break that process), or cannot
// be opened for deletion at all. Used to avoid force-deleting files that a
// concurrently running copy of the installed program (or another SFX
// instance) is still using.
static BOOL SfxIsFileBusyForDelete( LPCWSTR lpwszPath )
{
	// Opening with DELETE access and no sharing succeeds only while no other
	// process holds the file open in an incompatible mode. If it succeeds, the
	// file is ``not busy'' for deletion.
	HANDLE hFile = ::CreateFileW( lpwszPath,
			DELETE,
			FILE_SHARE_READ | FILE_SHARE_WRITE,
			NULL,
			OPEN_EXISTING,
			FILE_ATTRIBUTE_NORMAL,
			NULL );
	if( hFile != INVALID_HANDLE_VALUE )
	{
		::CloseHandle( hFile );
		return FALSE;
	}
	return TRUE;
}

BOOL DeleteDirectoryWithSubitems( LPCWSTR path )
{
	WIN32_FIND_DATA	fd;
	HANDLE			hFind;
	CSfxStringU		path2 = path;
	path2 += L"\\*";
	if( (hFind = ::FindFirstFile( path2, &fd )) != INVALID_HANDLE_VALUE )
	{
		do {
			path2 = path; path2 += L'\\'; path2 += fd.cFileName;
			if( (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 )
			{
				// directory
				if( lstrcmp(fd.cFileName, L".") != 0 && lstrcmp(fd.cFileName, L"..") != 0 )
				{
					if( DeleteDirectoryWithSubitems( path2 ) == FALSE )
						return FALSE;
				}
			}
			else
			{
				// file: never force-delete a file that another process is still
				// using. Skip it (leave it behind) instead of corrupting the
				// running program. The directory removal below will then fail,
				// which is the correct outcome - the folder is not empty.
				if( SfxIsFileBusyForDelete( path2 ) != FALSE )
					continue;
				if( ::SetFileAttributes( path2, 0 ) == FALSE || ::DeleteFile( path2 ) == FALSE )
					return FALSE;
			}
		} while( ::FindNextFile( hFind, &fd ) != FALSE );
		::FindClose( hFind );
	}
	::SetCurrentDirectory( strSfxFolder );
	if( ::SetFileAttributes( path, 0 ) == FALSE || RemoveDirectory( path ) == FALSE )
		return FALSE;
	return TRUE;
}

BOOL DeleteFileOrDirectoryAlways( LPCWSTR lpwszPathName )
{
	CSfxStringU strLongPath = lpwszPathName;
	SfxMakeLongPath( strLongPath, strSfxFolder );
	lpwszPathName = strLongPath;
#ifdef _SFX_USE_TEST
	if( nTestModeType != 0 )
		return TRUE;
#endif // _SFX_USE_TEST

	// Bounded retry budget: a few short attempts instead of a long spin.
	// A locked file that is not released within ~1 second is treated as
	// permanently busy. Waiting 65 seconds only hides the failure from the
	// user: the window is already closed, and the folder is left half-deleted.
	const unsigned	nAttempts = 5;
	const DWORD		dwDelayMs = 200;

	for( unsigned i = 0; i < nAttempts; i++ )
	{
		WIN32_FIND_DATA	fd;
		HANDLE hFind = ::FindFirstFile( lpwszPathName, &fd );
		if( hFind == INVALID_HANDLE_VALUE )
			return TRUE;
		::FindClose( hFind );

		BOOL ok;
		if( (fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) == 0 )
		{
			// file: never force-delete a file another process is still using.
			if( SfxIsFileBusyForDelete( lpwszPathName ) != FALSE )
				ok = FALSE;
			else
			{
				// CleanMode bit 4: overwrite contents before delete (anti-recovery)
				if( nCleanMode & 4 )
					SfxOverwriteFileBeforeDelete( lpwszPathName );
				ok = ( ClearFileAttributes(lpwszPathName) != FALSE ) && ( ::DeleteFile( lpwszPathName ) != FALSE );
			}
		}
		else
		{
			// delete folder tree
			ok = DeleteDirectoryWithSubitems( lpwszPathName );
		}
		if( ok )
			return TRUE;
		if( i + 1 < nAttempts )
			::Sleep( dwDelayMs );
	}
	return FALSE;
}

// CleanMode bit 4: overwrite the file contents with zeros before deleting, so
// the data cannot be recovered from the disk. Reopens with write access (after
// ClearFileAttributes in the caller) and writes zeros in chunks.
void SfxOverwriteFileBeforeDelete( LPCWSTR lpwszPathName )
{
	HANDLE h = ::CreateFileW( lpwszPathName, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return;
	LARGE_INTEGER size;
	if( ::GetFileSizeEx( h, &size ) != FALSE && size.QuadPart > 0 )
	{
		const DWORD chunk = (1 << 16);
		Byte *zero = new Byte[chunk];
		if( zero != NULL )
		{
			::memset( zero, 0, chunk );
			__int64 left = size.QuadPart;
			while( left > 0 )
			{
				DWORD toWrite = ( left >= chunk ) ? chunk : (DWORD)left;
				DWORD wrote = 0;
				if( ::WriteFile( h, zero, toWrite, &wrote, NULL ) == FALSE || wrote == 0 )
					break;
				left -= wrote;
			}
			delete[] zero;
		}
	}
	::CloseHandle( h );
}

// Shortcut=<type>,<src_file>,<command_line>,<folder>,<description>,<name>,<working_folder>,<icon_file>,<icon_index>
LPCTSTR FetchShortcutSubstring( LPCWSTR src, CSfxStringU& result )
{
	result.Empty();
	while( *src != L'\0' && ((unsigned)(*src)) <= L' ' ) src++;
	if( *src == L',' ) src++;
	while( *src != L'{' )
	{
		if( *src == L'\0' || *src == L',' )
			return src;
		src++;
	}
	src++;
	while( *src != L'\0' )
	{
		switch( *src )
		{
		case L'{':
			if( src[1] == L'{' )
				src++;
			break;
		case L'}':
			if( src[1] == L'}' )
			{
				src++;
				break;
			}
			return ++src;
		}
		result += *src++;
	}
	return src;
}

BOOL CreateShortcut( LPCTSTR lpszShortcutData )
{
	int nFolder;

	BOOL fUserShortcut = ( (lpszShortcutData[1]|0x20) == L'u' ) ? TRUE : FALSE;
	if( g_fInstallScopeEnabled != false )
		fUserShortcut = ( g_fInstallMachine != false ) ? FALSE : TRUE;
if( *lpszShortcutData >= L'0' && *lpszShortcutData <= L'9' )
		nFolder = StringToLong( lpszShortcutData );
	else
	{
		switch( lpszShortcutData[0]|0x20 )
		{
		case 'd':
			// desktop
			if( fUserShortcut != FALSE )
				nFolder = CSIDL_DESKTOPDIRECTORY;
			else
				nFolder = CSIDL_COMMON_DESKTOPDIRECTORY;
			break;
		case 's':
			// "Start" menu
			if( fUserShortcut != FALSE )
				nFolder = CSIDL_STARTMENU;
			else
				nFolder = CSIDL_COMMON_STARTMENU;
			break;
		case 'p':
			// "Start"->"Programs"
			if( fUserShortcut != FALSE )
				nFolder = CSIDL_PROGRAMS;
			else
				nFolder = CSIDL_COMMON_PROGRAMS;
			break;
		case 't':
			// "Start"->"Startup"
			if( fUserShortcut != FALSE )
				nFolder = CSIDL_STARTUP;
			else
				nFolder = CSIDL_COMMON_STARTUP;
			break;
		default:
			return FALSE;
		}
	}
	if( g_fStartMenuFolderChecked == false &&
			( nFolder == CSIDL_PROGRAMS || nFolder == CSIDL_COMMON_PROGRAMS ||
			  nFolder == CSIDL_STARTMENU || nFolder == CSIDL_COMMON_STARTMENU ) )
		return TRUE;

	while( *lpszShortcutData != L',' )
	{
		if( *lpszShortcutData == L'\0' )
			return FALSE;
		lpszShortcutData++;
	}

	WCHAR wszPath[MAX_PATH+1];
	if( ::SHGetSpecialFolderPath(NULL,wszPath,nFolder,FALSE) == FALSE )
		return FALSE;

	// Work with the special folder's path (contained in szPath)
	CSfxStringU	shortcutPath = wszPath;
	CSfxStringU	srcFile;
	CSfxStringU	commandLine;
	CSfxStringU	dstFolder;
	CSfxStringU	description;
	CSfxStringU	shortcutName;
	CSfxStringU	workFolder;
	CSfxStringU iconLocation;
	CSfxStringU	iconIndex;

	lpszShortcutData = FetchShortcutSubstring( lpszShortcutData, srcFile );
	if( srcFile.IsEmpty() != false )
		return FALSE;
	lpszShortcutData = FetchShortcutSubstring( lpszShortcutData, commandLine );
	lpszShortcutData = FetchShortcutSubstring( lpszShortcutData, dstFolder );
	lpszShortcutData = FetchShortcutSubstring( lpszShortcutData, description );
	lpszShortcutData = FetchShortcutSubstring( lpszShortcutData, shortcutName );
	lpszShortcutData = FetchShortcutSubstring( lpszShortcutData, workFolder );
	lpszShortcutData = FetchShortcutSubstring( lpszShortcutData, iconLocation );
	FetchShortcutSubstring( lpszShortcutData, iconIndex );
	if( strStartMenuFolder.IsEmpty() == false )
	{
		if( dstFolder.IsEmpty() != false &&
				( nFolder == CSIDL_PROGRAMS || nFolder == CSIDL_COMMON_PROGRAMS ) )
			dstFolder = strStartMenuFolder;
		else
			dstFolder.Replace( L"%StartMenuFolder%", strStartMenuFolder );
	}
	long nIconIndex = StringToLong( iconIndex );
	if( shortcutName.IsEmpty() != false )
	{
		int nPos = GetDirectorySeparatorPos( srcFile ); // srcFile.ReverseFind( L'\\' );
		shortcutName = ((LPCTSTR)srcFile)+nPos+1;
		nPos = shortcutName.ReverseFind( L'.' );
		if( nPos >= 0 )
			shortcutName.ReleaseBuffer( nPos );
	}
	shortcutPath += L'\\';
	if( dstFolder.IsEmpty() == false )
	{
		shortcutPath += dstFolder; shortcutPath += L'\\';
	}
	SfxResolveRelativePath( shortcutPath, strSfxFolder );
	if( CreateFolderTree( (LPCWSTR)shortcutPath ) == FALSE )
		return FALSE;
	shortcutPath += shortcutName;
	shortcutPath += L".lnk";

	HRESULT hres;
	IShellLink * psl = NULL;
 
	// Get a pointer to the IShellLink interface.
	hres = CoCreateInstance( CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLink, (void **)&psl );
	if( SUCCEEDED(hres) )
	{
		IPersistFile *	ppf = NULL;
 
		// Set the path to the shortcut target
		psl->SetPath( srcFile );
		if( description.IsEmpty() == false )
			psl->SetDescription( description );
		if( commandLine.IsEmpty() == false )
			psl->SetArguments( commandLine );
		if( workFolder.IsEmpty() == false )
			psl->SetWorkingDirectory( workFolder );
		if( iconLocation.IsEmpty() == false )
			psl->SetIconLocation( iconLocation, nIconIndex );

 		// Query IShellLink for the IPersistFile interface for saving the shortcut in persistent storage. 
		hres = psl->QueryInterface( IID_IPersistFile, (void **)&ppf );
		if( SUCCEEDED(hres) )
		{
			// Save the link by calling IPersistFile::Save.
			hres = ppf->Save( shortcutPath, TRUE );
			ppf->Release();
		}
		psl->Release();
	}
	
	return FALSE;
}

void ReplaceWithExtractPath( CSfxStringU& str, CSfxStringU &extractPath ){
	CSfxStringU tmp;
	
	tmp = extractPath; tmp += L"\\"; str.Replace( L"%%T\\", tmp );
	tmp = extractPath; tmp += L"/"; str.Replace( L"%%T/", tmp );
	str.Replace( L"%%T", extractPath );
}

void ReplaceWithArchivePath( CSfxStringU& str, CSfxStringU &archivePath )
{
	CSfxStringU tmp;
	
	tmp = archivePath; tmp += L"\\"; str.Replace( L"%%S\\", tmp );
	tmp = archivePath; tmp += L"/"; str.Replace( L"%%S/", tmp );
	str.Replace( L"%%S", archivePath );
}

void ReplaceWithArchiveName( CSfxStringU& str, CSfxStringU &archiveName )
{
	CSfxStringU tmp;
	
	tmp = archiveName; tmp += L"\\"; str.Replace( L"%%M\\", tmp );
	tmp = archiveName; tmp += L"/"; str.Replace( L"%%M/", tmp );
	str.Replace( L"%%M", archiveName );
}

#ifdef _SFX_USE_PREFIX_PLATFORM
	void ReplaceWithPlatform( CSfxStringU& str )
	{
		str.Replace( L"%%P", strOSPlatform );
	}
#endif // _SFX_USE_PREFIX_PLATFORM

int MyStrincmp( LPCWSTR str1, LPCWSTR str2, int nLength )
{
	int j;
	for( j = 0; j < nLength && str1[j] != L'\0' && str2[j] != L'\0'; j++ )
	{
		if( MyCharUpper(str1[j]) != MyCharUpper(str2[j]) )
			return MyCharUpper(str1[j]) - MyCharUpper(str2[j]);
	}
	return (j == nLength) ? 0 : 1;
}

BOOL checkAlloc(size_t size)
{
	if (size == 0)
		return FALSE;
#ifdef _SFX_USE_CHECK_RAM
	MEMORYSTATUSEX	ms;
	ms.dwLength = sizeof(ms);
#ifdef _DEBUG
	if( size > 100*1024*1024 )
#else
	if( (MiscFlags&MISCFLAGS_NO_CHECK_RAM) == 0 &&
			::GlobalMemoryStatusEx(&ms) != FALSE && ms.ullAvailPhys < size )
#endif // _DEBUG
	{
		if( ShowSfxWarningDialog( GetLanguageString(STR_PHYSICAL_MEMORY) ) != IDOK )
		{
			MiscFlags = -1;
			return FALSE;
		}
		MiscFlags |= MISCFLAGS_NO_CHECK_RAM;
	}
#endif // _SFX_USE_CHECK_RAM
	return TRUE;
}

int GetDirectorySeparatorPos( CSfxStringU& ustrPath )
{
	int nPos1 = ustrPath.ReverseFind( L'\\' );
	int nPos2 = ustrPath.ReverseFind( L'/' );
	if( nPos2 > nPos1 ) nPos1 = nPos2;
	return nPos1;
}

HWND hwndDummyWnd = NULL;
void CreateDummyWindow()
{
	HWND hwnd = CreateWindowEx( WS_EX_TOOLWINDOW, L"tooltips_class32", L"sfx", 0,0,0,0,0, NULL, NULL, GetModuleHandle(NULL), NULL );
	RECT	rc;
	GetWindowRect( GetDesktopWindow(), &rc );
	SetWindowPos( hwnd, NULL, (rc.right-rc.left)/2, (rc.bottom-rc.top)/2, 0,0, SWP_NOZORDER );
	if( hwnd )
	{
		SetTimer( hwnd, 1, 1, NULL );
		MSG	msg;
		::GetMessage(&msg,NULL,0,0);
		::DispatchMessage( &msg );
		::KillTimer( hwnd, 1 );
		hwndDummyWnd = hwnd;
	}
}

// WaitWindow= : a translucent rounded card with a text, shown while external
// programs run. The text is drawn directly (word wrap, full height), the card
// is dragged by any free area and closed by the cross in the top right corner.
BOOL fSfxWaitWindowActive = FALSE;
static HWND s_hwndSfxWaitWnd = NULL;
static HFONT s_hfontSfxWait = NULL;
static CSfxStringU s_strSfxWaitText;
static int s_nSfxWaitTextW = 0;
static int s_nSfxWaitTextTop = 0;
static int s_nSfxWaitTitleH = 0;
static RECT s_rcSfxWaitClose;
static bool s_bSfxWaitCloseDown = false;
static bool s_bSfxWaitCloseHot = false;
static bool s_bSfxWaitTracking = false;
static int s_nSfxWaitTextH = 0;

static HFONT SfxWaitCreateFont()
{
	NONCLIENTMETRICSW ncm;
	memset( &ncm, 0, sizeof( ncm ) );
	ncm.cbSize = sizeof( ncm );
	if( ::SystemParametersInfoW( SPI_GETNONCLIENTMETRICS, sizeof( ncm ), &ncm, 0 ) != FALSE )
		return ::CreateFontIndirectW( &ncm.lfMessageFont );
	return (HFONT)::GetStockObject( DEFAULT_GUI_FONT );
}

static void SfxWaitPaint( HWND hwnd, HDC hdc )
{
	RECT rc;
	::GetClientRect( hwnd, &rc );
	if( rc.right <= 0 || rc.bottom <= 0 )
		return;

	BOOL fDark = SfxThemeIsDark();

	HBRUSH hbr = ::CreateSolidBrush( fDark != FALSE ? RGB( 32, 32, 32 ) : RGB( 250, 250, 250 ) );
	::FillRect( hdc, &rc, hbr );
	::DeleteObject( hbr );

	HPEN hpen = ::CreatePen( PS_SOLID, 1, fDark != FALSE ? RGB( 70, 70, 70 ) : RGB( 214, 214, 214 ) );
	HGDIOBJ hOldPen = ::SelectObject( hdc, hpen );
	HGDIOBJ hOldBrush = ::SelectObject( hdc, ::GetStockObject( NULL_BRUSH ) );
	::RoundRect( hdc, 0, 0, rc.right, rc.bottom, 20, 20 );
	::SelectObject( hdc, hOldBrush );
	::SelectObject( hdc, hOldPen );
	::DeleteObject( hpen );

	HGDIOBJ hOldFont = ::SelectObject( hdc, s_hfontSfxWait != NULL ? s_hfontSfxWait : ::GetStockObject( DEFAULT_GUI_FONT ) );
	::SetBkMode( hdc, TRANSPARENT );

	if( lpwszTitle != NULL && lpwszTitle[0] != L'\0' )
	{
		RECT rt;
		rt.left = 16; rt.top = 12;
		rt.right = rc.right - 40;
		rt.bottom = 12 + s_nSfxWaitTitleH;
		::SetTextColor( hdc, fDark != FALSE ? RGB( 170, 170, 170 ) : RGB( 120, 120, 120 ) );
		::DrawTextW( hdc, lpwszTitle, -1, &rt, DT_SINGLELINE | DT_NOPREFIX | DT_LEFT | DT_END_ELLIPSIS );
	}

	if( s_strSfxWaitText.IsEmpty() == false )
	{
		RECT rtt;
		rtt.left = 16; rtt.top = s_nSfxWaitTextTop;
		rtt.right = 16 + s_nSfxWaitTextW;
		rtt.bottom = rtt.top + s_nSfxWaitTextH + 8;
		if( rtt.bottom > rc.bottom - 8 )
			rtt.bottom = rc.bottom - 8;
		::SetTextColor( hdc, fDark != FALSE ? RGB( 240, 240, 240 ) : RGB( 32, 32, 32 ) );
		::DrawTextW( hdc, (LPCWSTR)s_strSfxWaitText, -1, &rtt, DT_WORDBREAK | DT_NOPREFIX | DT_LEFT );
	}

	{
		HPEN hCross = ::CreatePen( PS_SOLID, 1, s_bSfxWaitCloseHot ? RGB( 220, 50, 50 ) :
				( fDark != FALSE ? RGB( 170, 170, 170 ) : RGB( 110, 110, 110 ) ) );
		HGDIOBJ hOld = ::SelectObject( hdc, hCross );
		int cx = ( s_rcSfxWaitClose.left + s_rcSfxWaitClose.right ) / 2;
		int cy = ( s_rcSfxWaitClose.top + s_rcSfxWaitClose.bottom ) / 2;
		int d = 4;
		::MoveToEx( hdc, cx - d, cy - d, NULL );
		::LineTo( hdc, cx + d + 1, cy + d + 1 );
		::MoveToEx( hdc, cx + d, cy - d, NULL );
		::LineTo( hdc, cx - d - 1, cy + d + 1 );
		::SelectObject( hdc, hOld );
		::DeleteObject( hCross );
	}

	::SelectObject( hdc, hOldFont );
}

static LRESULT CALLBACK SfxWaitWndProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	switch( uMsg )
	{
	case WM_ERASEBKGND:
		return 1;
	case WM_PAINT:
		{
			PAINTSTRUCT ps;
			HDC hdc = ::BeginPaint( hwnd, &ps );
			SfxWaitPaint( hwnd, hdc );
			::EndPaint( hwnd, &ps );
		}
		return 0;
	case WM_CLOSE:
		::DestroyWindow( hwnd );
		return 0;
	case WM_DESTROY:
		if( hwnd == s_hwndSfxWaitWnd )
		{
			s_hwndSfxWaitWnd = NULL;
			fSfxWaitWindowActive = FALSE;
		}
		if( s_hfontSfxWait != NULL )
		{
			::DeleteObject( s_hfontSfxWait );
			s_hfontSfxWait = NULL;
		}
		return 0;
	case WM_MOUSEMOVE:
		{
			POINT pt;
			pt.x = (short)LOWORD( lParam ); pt.y = (short)HIWORD( lParam );
			bool bHot = ::PtInRect( &s_rcSfxWaitClose, pt ) != FALSE;
			if( bHot != s_bSfxWaitCloseHot )
			{
				s_bSfxWaitCloseHot = bHot;
				::InvalidateRect( hwnd, NULL, FALSE );
			}
			if( s_bSfxWaitTracking == false )
			{
				TRACKMOUSEEVENT tme;
				tme.cbSize = sizeof( tme );
				tme.dwFlags = TME_LEAVE;
				tme.hwndTrack = hwnd;
				tme.dwHoverTime = HOVER_DEFAULT;
				::TrackMouseEvent( &tme );
				s_bSfxWaitTracking = true;
			}
		}
		return 0;
	case WM_MOUSELEAVE:
		s_bSfxWaitTracking = false;
		if( s_bSfxWaitCloseHot != false )
		{
			s_bSfxWaitCloseHot = false;
			::InvalidateRect( hwnd, NULL, FALSE );
		}
		return 0;
	case WM_LBUTTONDOWN:
		{
			POINT pt;
			pt.x = (short)LOWORD( lParam ); pt.y = (short)HIWORD( lParam );
			if( ::PtInRect( &s_rcSfxWaitClose, pt ) != FALSE )
			{
				s_bSfxWaitCloseDown = true;
				::SetCapture( hwnd );
			}
			else
			{
				::ReleaseCapture();
				::SendMessage( hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0 );
			}
		}
		return 0;
	case WM_LBUTTONUP:
		if( s_bSfxWaitCloseDown != false )
		{
			s_bSfxWaitCloseDown = false;
			::ReleaseCapture();
			POINT pt;
			pt.x = (short)LOWORD( lParam ); pt.y = (short)HIWORD( lParam );
			if( ::PtInRect( &s_rcSfxWaitClose, pt ) != FALSE )
				::DestroyWindow( hwnd );
		}
		return 0;
	}
	return ::DefWindowProc( hwnd, uMsg, wParam, lParam );
}

void SfxWaitWindowShow( LPCWSTR lpwszText )
{
	if( s_hwndSfxWaitWnd != NULL || lpwszText == NULL || lpwszText[0] == L'\0' )
		return;

	HINSTANCE hInst = ::GetModuleHandle( NULL );
	WNDCLASSW wc;
	memset( &wc, 0, sizeof( wc ) );
	wc.lpfnWndProc = SfxWaitWndProc;
	wc.hInstance = hInst;
	wc.hCursor = ::LoadCursor( NULL, IDC_ARROW );
	wc.lpszClassName = L"SfxWaitWindow";
	::RegisterClassW( &wc );

	s_hfontSfxWait = SfxWaitCreateFont();
	s_strSfxWaitText = lpwszText;

	const int nPad = 16;
	const int nMaxTextW = 320;
	const int nBtn = 20;

	HDC hdc = ::GetDC( NULL );
	HGDIOBJ hOld = ::SelectObject( hdc, s_hfontSfxWait );

	// title line (small grey), then the text itself
	s_nSfxWaitTitleH = 0;
	if( lpwszTitle != NULL && lpwszTitle[0] != L'\0' )
	{
		RECT rt;
		rt.left = 0; rt.top = 0; rt.right = 0; rt.bottom = 0;
		::DrawTextW( hdc, lpwszTitle, -1, &rt, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX );
		s_nSfxWaitTitleH = rt.bottom - rt.top;
		if( s_nSfxWaitTitleH < 12 ) s_nSfxWaitTitleH = 12;
	}

	SIZE sz;
	sz.cx = 0; sz.cy = 0;
	::GetTextExtentPoint32W( hdc, lpwszText, lstrlenW( lpwszText ), &sz );
	int nTextW = sz.cx;
	if( nTextW > nMaxTextW ) nTextW = nMaxTextW;
	if( nTextW < 120 ) nTextW = 120;
	RECT rcText;
	rcText.left = 0; rcText.top = 0; rcText.right = nTextW; rcText.bottom = 0;
	::DrawTextW( hdc, lpwszText, -1, &rcText, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX );
	int nTextH = rcText.bottom - rcText.top + 2;
	if( nTextH < 16 ) nTextH = 16;
	::SelectObject( hdc, hOld );
	::ReleaseDC( NULL, hdc );

	s_nSfxWaitTextW = nTextW;
	s_nSfxWaitTextH = nTextH;
	s_nSfxWaitTextTop = 12;
	if( s_nSfxWaitTitleH > 0 )
		s_nSfxWaitTextTop += s_nSfxWaitTitleH + 6;

	int cxClient = nTextW + nPad + nBtn + 14 + 8;
	if( cxClient < 220 ) cxClient = 220;
	int cyClient = s_nSfxWaitTextTop + nTextH + nPad;
	if( cyClient < 64 ) cyClient = 64;

	RECT rcWork;
	::SystemParametersInfo( SPI_GETWORKAREA, 0, &rcWork, 0 );
	int nWorkH = rcWork.bottom - rcWork.top;
	if( nWorkH > 120 && cyClient > nWorkH - 120 )
		cyClient = nWorkH - 120;

	s_rcSfxWaitClose.left = cxClient - 8 - nBtn;
	s_rcSfxWaitClose.top = 10;
	s_rcSfxWaitClose.right = s_rcSfxWaitClose.left + nBtn;
	s_rcSfxWaitClose.bottom = s_rcSfxWaitClose.top + nBtn;

	int x = rcWork.left + ((rcWork.right - rcWork.left) - cxClient) / 2;
	int y = rcWork.top + ((rcWork.bottom - rcWork.top) - cyClient) / 2;
	if( y < rcWork.top ) y = rcWork.top;

	s_hwndSfxWaitWnd = ::CreateWindowExW( WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
			L"SfxWaitWindow", lpwszTitle, WS_POPUP,
			x, y, cxClient, cyClient, NULL, NULL, hInst, NULL );
	if( s_hwndSfxWaitWnd == NULL )
		return;

	HRGN hRgn = ::CreateRoundRectRgn( 0, 0, cxClient + 1, cyClient + 1, 20, 20 );
	if( hRgn != NULL )
	{
		::SetWindowRgn( s_hwndSfxWaitWnd, hRgn, TRUE );
	}
	::SetLayeredWindowAttributes( s_hwndSfxWaitWnd, 0, 240, LWA_ALPHA );

	::ShowWindow( s_hwndSfxWaitWnd, SW_SHOWNOACTIVATE );
	::UpdateWindow( s_hwndSfxWaitWnd );
	fSfxWaitWindowActive = TRUE;
}

void SfxWaitWindowHide()
{
	fSfxWaitWindowActive = FALSE;
	if( s_hwndSfxWaitWnd != NULL )
	{
		::DestroyWindow( s_hwndSfxWaitWnd );
		s_hwndSfxWaitWnd = NULL;
	}
}

CSfxStringU GetWindowStringU( HWND hwnd )
{
	CSfxStringU result;
	int nLength = GetWindowTextLength( hwnd );
	if( nLength > 0 )
	{
		GetWindowText( hwnd, result.GetBuffer(nLength+1), nLength+1 );
		result.ReleaseBuffer( nLength );
	}
	return result;
}

BOOL GetChildRect( HWND hwnd, LPRECT rc )
{
	HWND hwndParent =  GetParent( hwnd );
	if( hwndParent == NULL )
		return FALSE;
	::GetWindowRect( hwnd, rc );
	::ScreenToClient( hwndParent, (LPPOINT)&(rc->left) );
	::ScreenToClient( hwndParent, (LPPOINT)&(rc->right) );
	return TRUE;
}

BOOL ReplaceVariablesInWindow( HWND hwnd )
{
	CSfxStringU	ustrText = GetWindowStringU( hwnd );
	ReplaceVariablesEx( ustrText );
	// dialog templates carry %sfx_homepage%; configs may define it with
	// SetEnvironment, otherwise show the project site instead of a raw placeholder
	if( ustrText.Find( L"%sfx_homepage%" ) >= 0 )
		ustrText.Replace( L"%sfx_homepage%", L"http://7zsfx.info" );
	ustrText.Replace( L"%^", L"%" );
	return ::SetWindowText( hwnd, (LPCWSTR)ustrText );
}

#ifdef _SFX_USE_RTF_CONTROL

/*--------------------------------------------------------------------------*/
// Clicking the homepage footer opens the link in the default browser
/*--------------------------------------------------------------------------*/
static bool SfxFindUrlInText( LPCWSTR lpwszText, LPCWSTR * lplpwszUrl, int * pnLen )
{
	if( lpwszText == NULL )
		return false;
	for( LPCWSTR p = lpwszText; *p != L'\0'; p++ )
	{
		if( (p[0]|0x20) != L'h' || (p[1]|0x20) != L't' ||
				(p[2]|0x20) != L't' || (p[3]|0x20) != L'p' )
			continue;
		int n = 0;
		while( p[n] != L'\0' && n < 1024 && p[n] != L' ' && p[n] != L'\t' &&
				p[n] != L'\r' && p[n] != L'\n' && p[n] != L'}' && p[n] != L'\"' && p[n] != L'\\' )
			n++;
		if( n > 7 )
		{
			*lplpwszUrl = p;
			*pnLen = n;
			return true;
		}
	}
	return false;
}

BOOL SfxOpenUrl( LPCWSTR lpwszUrl )
{
	if( lpwszUrl == NULL || lpwszUrl[0] == L'\0' )
		return FALSE;
	CSfxStringU strLog = L"[link] open: ";
	strLog += lpwszUrl;
	SfxLogAppend( (LPCWSTR)strLog );
	::ShellExecuteW( NULL, L"open", lpwszUrl, NULL, NULL, SW_SHOWNORMAL );
	return TRUE;
}

BOOL SfxOpenUrlFromWindow( HWND hwnd )
{
	WCHAR wszText[2048];
	::GetWindowTextW( hwnd, wszText, 2048 );
	LPCWSTR lpwszUrl = NULL;
	int nLen = 0;
	if( SfxFindUrlInText( wszText, &lpwszUrl, &nLen ) == false )
		return FALSE;
	if( nLen > 1000 )
		nLen = 1000;
	WCHAR wszUrl[1024];
	memcpy( wszUrl, lpwszUrl, nLen * sizeof(WCHAR) );
	wszUrl[ nLen ] = L'\0';
	return SfxOpenUrl( wszUrl );
}

// the footer is a link, not an editor: a click opens it, no selection
static LRESULT CALLBACK SfxLinkWindowProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	WNDPROC pfnOld = (WNDPROC)::GetWindowLongPtrW( hwnd, GWLP_USERDATA );
	switch( uMsg )
	{
	case WM_LBUTTONDOWN:
		return 0;
	case WM_LBUTTONUP:
		{
			// HomePageUrl= : open the configured target, otherwise the URL from the text
			LPCWSTR lpwszUrl = GetTextConfigValue( CFG_HOMEPAGEURL );
			if( lpwszUrl != NULL && lpwszUrl[0] != L'\0' )
				SfxOpenUrl( lpwszUrl );
			else
				SfxOpenUrlFromWindow( hwnd );
		}
		return 0;
	case WM_SETCURSOR:
		::SetCursor( ::LoadCursor( NULL, IDC_HAND ) );
		return TRUE;
	}
	return ::CallWindowProc( pfnOld, hwnd, uMsg, wParam, lParam );
}

/*--------------------------------------------------------------------------*/
// HomePageUrl= : the footer is a link - blue text, hand cursor, hover shade
/*--------------------------------------------------------------------------*/
#define SFX_LINK_COLOR			RGB( 0x00, 0x66, 0xCC )	// standard hyperlink blue
#define SFX_LINK_HOVER_COLOR	RGB( 0x33, 0x99, 0xFF )	// the same, a bit lighter

static const WCHAR kSfxLinkOldProc[] = L"sfxLinkOldProc";
static const WCHAR kSfxLinkHover[] = L"sfxLinkHover";

void SfxLinkSetHover( HWND hwnd, BOOL fHover )
{
	if( hwnd == NULL )
		return;
	BOOL fWas = ( ::GetPropW( hwnd, kSfxLinkHover ) != NULL ) ? TRUE : FALSE;
	if( fWas == ( fHover != FALSE ? TRUE : FALSE ) )
		return;
	if( fHover != FALSE )
		::SetPropW( hwnd, kSfxLinkHover, (HANDLE)1 );
	else
		::RemovePropW( hwnd, kSfxLinkHover );
	::InvalidateRect( hwnd, NULL, TRUE );
}

static LRESULT CALLBACK SfxLinkStaticProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	WNDPROC pfnOld = (WNDPROC)::GetPropW( hwnd, kSfxLinkOldProc );
	switch( uMsg )
	{
	case WM_MOUSEMOVE:
		SfxLinkSetHover( hwnd, TRUE );
		break;
	case WM_MOUSELEAVE:
		SfxLinkSetHover( hwnd, FALSE );
		break;
	case WM_SETCURSOR:
		::SetCursor( ::LoadCursor( NULL, IDC_HAND ) );
		return TRUE;
	case WM_LBUTTONUP:
		{
			LPCWSTR lpwszUrl = GetTextConfigValue( CFG_HOMEPAGEURL );
			if( lpwszUrl != NULL && lpwszUrl[0] != L'\0' )
				SfxOpenUrl( lpwszUrl );
			else
				SfxOpenUrlFromWindow( hwnd );
		}
		return 0;
	}
	return ::CallWindowProc( pfnOld, hwnd, uMsg, wParam, lParam );
}

BOOL SfxLinkAttach( HWND hwnd )
{
	if( hwnd == NULL )
		return FALSE;
	if( ::GetPropW( hwnd, kSfxLinkOldProc ) != NULL )
		return TRUE;
	WNDPROC pfnOld = (WNDPROC)::SetWindowLongPtrW( hwnd, GWLP_WNDPROC, (LONG_PTR)SfxLinkStaticProc );
	::SetPropW( hwnd, kSfxLinkOldProc, (HANDLE)pfnOld );
	return TRUE;
}

BOOL SfxLinkIsAttached( HWND hwnd )
{
	return ( hwnd != NULL && ::GetPropW( hwnd, kSfxLinkOldProc ) != NULL ) ? TRUE : FALSE;
}

COLORREF SfxLinkColor( HWND hwnd )
{
	return ( hwnd != NULL && ::GetPropW( hwnd, kSfxLinkHover ) != NULL ) ?
		SFX_LINK_HOVER_COLOR : SFX_LINK_COLOR;
}

CSfxStringU SfxInstallDefaultDir( bool fMachine )
{
	CSfxStringU strDir = ( fMachine != false ) ?
			L"%ProgramFiles%\\" : L"%LOCALAPPDATA%\\Programs\\";
	if( lpwszTitle != NULL && lpwszTitle[0] != L'\0' )
		strDir += lpwszTitle;
	ReplaceVariables( strDir );
	return strDir;
}

struct SfxRtfStreamInData { const char* data; size_t size; size_t pos; };

static DWORD CALLBACK SfxRtfStreamInCb( DWORD_PTR dwCookie, LPBYTE pbBuff, LONG cb, LONG* pcb )
{
	SfxRtfStreamInData* in = (SfxRtfStreamInData*)dwCookie;
	if( in == NULL || cb <= 0 ) { if( pcb ) *pcb = 0; return 0; }
	const size_t remain = in->size - in->pos;
	const size_t n = remain < (size_t)cb ? remain : (size_t)cb;
	if( n > 0 ) memcpy( pbBuff, in->data + in->pos, n );
	in->pos += n;
	if( pcb ) *pcb = (LONG)n;
	return 0;
}

void SfxWizardLoadRtf( HWND hRich, LPCWSTR lpwszText )
{
	if( hRich == NULL || lpwszText == NULL )
		return;
	// Raw Unicode characters inside RTF (e.g. a project stored as UTF-8)
	// cannot be passed through the RTF ANSI parser as-is; escape them.
	CSfxStringU safeRtf;
	for( LPCWSTR p = lpwszText; *p != L'\0'; ++p )
	{
		if( (unsigned)*p < 0x80 )
		{
			safeRtf += *p;
		}
		else
		{
			int v = (int)(unsigned short)*p;
			if( v > 32767 ) v -= 65536;
			WCHAR buf[16];
			wsprintfW( buf, L"\\u%d?", v );
			safeRtf += buf;
		}
	}
	CSfxStringA utf8Text = SfxUnicodeStringToMultiByte( safeRtf, CP_UTF8 );
	SfxRtfStreamInData in;
	in.data = (LPCSTR)utf8Text;
	in.size = (size_t)utf8Text.Length();
	in.pos = 0;
	EDITSTREAM es;
	::ZeroMemory( &es, sizeof( es ) );
	es.dwCookie = (DWORD_PTR)&in;
	es.pfnCallback = SfxRtfStreamInCb;
	::SendMessageW( hRich, EM_STREAMIN, SF_RTF, (LPARAM)&es );
}

HWND RecreateAsRichEdit( HWND hwndStatic )
{
	char szClassName[64];
	if( GetClassNameA(hwndStatic,szClassName,64) == 0 || lstrcmpiA(szClassName,"STATIC") != 0 )
		return NULL;
	if( (GetWindowLong(hwndStatic,GWL_STYLE)&SS_BITMAP) != 0 )
		return NULL;

	CSfxStringU wndText = GetWindowStringU( hwndStatic );
	if( MyStrincmp(wndText,L"{\\rtf",5 ) != 0 )
		return NULL;

	HWND hwndParent =  GetParent( hwndStatic );
	if( hwndParent == NULL )
		return NULL;
	LoadLibraryA( "riched20" );
	RECT rcClient;
	GetChildRect( hwndStatic, &rcClient );
	HMENU hMenu = GetMenu( hwndStatic );
	SetThreadLocale( 1049 );
	HWND hwndRichEdit = ::CreateWindowExW( 0, RICHEDIT_CLASSW, L"",WS_VISIBLE|WS_CHILD|ES_READONLY|ES_MULTILINE,
		rcClient.left, rcClient.top, rcClient.right-rcClient.left, rcClient.bottom-rcClient.top,
		hwndParent, hMenu, NULL, NULL );
	if( hwndRichEdit == NULL )
		return NULL;
	::DestroyWindow( hwndStatic );
	::SendMessage( hwndRichEdit, EM_SETTEXTMODE, TM_RICHTEXT|TM_MULTICODEPAGE, 0 );
	::SendMessage( hwndRichEdit, EM_SETBKGNDCOLOR, 0, GetSysColor(COLOR_3DFACE) );
	SfxWizardLoadRtf( hwndRichEdit, (LPCWSTR)wndText );
	WNDPROC pfnOld = (WNDPROC)::SetWindowLongPtrW( hwndRichEdit, GWLP_WNDPROC, (LONG_PTR)SfxLinkWindowProc );
	::SetWindowLongPtrW( hwndRichEdit, GWLP_USERDATA, (LONG_PTR)pfnOld );
	return hwndRichEdit;
}

#endif // _SFX_USE_RTF_CONTROL

CSfxStringU MyGetEnvironmentVariable( LPCWSTR lpwszName )
{
	TCHAR tmp[2];
	DWORD dwChars = GetEnvironmentVariableW( lpwszName, tmp, 1 );
	CSfxStringU	result;
	result.GetBuffer( dwChars+2 );
	GetEnvironmentVariableW( lpwszName, result.GetBuffer( dwChars+2 ), dwChars+1 );
	result.ReleaseBuffer();
	return result;
}

// Languages part
LANGID idSfxLang = 0;

#ifdef _SFX_USE_LANG

LPVOID LoadInterfaceResource( LPCSTR lpType, LPCSTR lpName, size_t * lpSize )
{
	static BOOL fLangIdSetted = FALSE;
	HMODULE hModule = ::GetModuleHandle( NULL );
	HRSRC hRsrc = ::FindResourceExA( hModule, lpType, lpName, (WORD)idSfxLang );
	if( hRsrc == NULL )
		hRsrc = ::FindResourceExA( hModule, lpType, lpName, MAKELANGID(LANG_ENGLISH,SUBLANG_DEFAULT) );
	if( hRsrc != NULL )
	{
		if( lpSize != NULL )
			*lpSize = SizeofResource( hModule, hRsrc );
		HGLOBAL hGlobal = ::LoadResource( hModule, hRsrc );
		if( hGlobal != NULL )
			return ::LockResource( hGlobal );
	}
	if( fLangIdSetted == FALSE )
	{
		fLangIdSetted = TRUE;
		typedef BOOL (WINAPI * SET_PREFERRED_UI_LANGUAGES_PROTOTYPE ) ( DWORD, PCWSTR, PULONG );

		WCHAR wszLanguages[32];
		SET_PREFERRED_UI_LANGUAGES_PROTOTYPE pLangProc = (SET_PREFERRED_UI_LANGUAGES_PROTOTYPE)GetProcAddress( hKernel32, "SetProcessPreferredUILanguages" );
		wsprintfW( wszLanguages, L"%04X%c%04X%c", idSfxLang, 0, MAKELANGID(LANG_ENGLISH,SUBLANG_DEFAULT), 0 );
		if( pLangProc == NULL )
			pLangProc = (SET_PREFERRED_UI_LANGUAGES_PROTOTYPE)GetProcAddress( hKernel32, "SetThreadPreferredUILanguages" );
		if( pLangProc != NULL )
			pLangProc( MUI_LANGUAGE_ID, wszLanguages, NULL );

	}
	return NULL;
}

#endif // _SFX_USE_LANG

#ifdef _SFX_USE_IMAGES

HBITMAP CopyResizeBmp( HBITMAP hBmp )
{
	BITMAP	bmp;
	HDC hDC = GetWindowDC(NULL);
	int	dpix = GetDeviceCaps( hDC, LOGPIXELSX );
	int	aspectratioMul = 1;
	int aspectratioDiv = 1;

	if( dpix < 1 ) dpix = 96;
	int percent = MulDiv( dpix, 100, 96 );
	if( percent >= 118 && percent <= 145 )
	{
		aspectratioMul = 4;
		aspectratioDiv = 3;
	}
	else
		if ( percent > 145 )
		{
			aspectratioMul = 3;
			aspectratioDiv = 2;
		}
		if( aspectratioMul != 1 )
		{
			GetObject( hBmp,sizeof(BITMAP),&bmp );
			int newcx = MulDiv( bmp.bmWidth, aspectratioMul, aspectratioDiv );
			int newcy = MulDiv( bmp.bmHeight, aspectratioMul, aspectratioDiv );
			HDC hdcSrc = CreateCompatibleDC( hDC );
			HDC hdcDst = CreateCompatibleDC( hDC );
			HBITMAP hOldSrcBmp = (HBITMAP)SelectObject( hdcSrc, hBmp );
			HBITMAP hNewBmp = CreateCompatibleBitmap( hDC, newcx, newcy );
			HBITMAP hOldDstBmp = (HBITMAP)SelectObject( hdcDst, hNewBmp );
			SetStretchBltMode( hdcDst, HALFTONE );
			StretchBlt( hdcDst, 0,0, newcx, newcy, hdcSrc,0,0,bmp.bmWidth,bmp.bmHeight,SRCCOPY );
			hNewBmp = (HBITMAP)GetCurrentObject( hdcDst, OBJ_BITMAP );
			SelectObject( hdcSrc, hOldSrcBmp );
			SelectObject( hdcDst, hOldDstBmp );
			DeleteDC( hdcSrc );
			DeleteDC( hdcDst );
			ReleaseDC( NULL, hDC );
			return hNewBmp;
		}
		ReleaseDC( NULL, hDC );
		return (HBITMAP)CopyImage( hBmp,IMAGE_BITMAP,0,0,0 );
}

BOOL SetDlgControlImage( HWND hwndControl )
{
	// Use IPicture stuff to use JPG / GIF files
	IPicture *	p;
	IStream *	s;
	HBITMAP		hbm;

	char szClassName[64];
	if( GetClassNameA(hwndControl,szClassName,64) == 0 || lstrcmpiA(szClassName,"STATIC") != 0 )
		return FALSE;
	if( (GetWindowLong(hwndControl,GWL_STYLE)&SS_BITMAP) == 0 )
		return FALSE;

	void * data;
	size_t sz;
#ifdef _SFX_USE_LANG
	data = LoadInterfaceResource( "IMAGES", (LPCSTR)GetMenu(hwndControl), &sz );
#else
	HRSRC res = FindResourceA(GetModuleHandle(NULL),MAKEINTRESOURCEA(GetMenu(hwndControl)),"IMAGES");
	if( res == NULL )
		return FALSE;
	sz = SizeofResource( GetModuleHandle(NULL), res );
	HGLOBAL mem = LoadResource( GetModuleHandle(NULL), res );
	if( mem == NULL )
		return FALSE;
	data = LockResource( mem );
#endif // _SFX_USE_LANG
	if( data == NULL || sz < 16 )
		return FALSE;

	HGLOBAL hGlobal = GlobalAlloc(GPTR, sz);
	if (hGlobal == NULL)
		return FALSE;

	memcpy((void *)hGlobal,data,sz);
	HRESULT hrCo = ::CoInitialize(NULL);
	BOOL fCoInit = SUCCEEDED(hrCo) ? TRUE : FALSE;
	if( ::CreateStreamOnHGlobal( hGlobal, FALSE, &s ) != S_OK || s == NULL )
	{
		::GlobalFree( hGlobal );
		if( fCoInit != FALSE )
			::CoUninitialize();
		return FALSE;
	}

	::OleLoadPicture( s, 0, FALSE, IID_IPicture, (void**)&p );
	s->Release();
	::GlobalFree( hGlobal );

	if( p == NULL )
	{
		if( fCoInit != FALSE )
			::CoUninitialize();
		return FALSE;
	}

	hbm = NULL;
	p->get_Handle( (OLE_HANDLE *)(&hbm) );
	if( hbm != NULL )
	{
		hbm = CopyResizeBmp( hbm );
		BITMAP	bmp;
		GetObject( hbm,sizeof(BITMAP),&bmp );
		SetWindowPos( hwndControl, NULL, 0,0, bmp.bmWidth,bmp.bmHeight, SWP_NOMOVE|SWP_NOZORDER );
		SendMessage( hwndControl, STM_SETIMAGE, IMAGE_BITMAP, (LPARAM)hbm );
	}
	p->Release();
	if( fCoInit != FALSE )
		::CoUninitialize();

	return TRUE;
}

#endif // _SFX_USE_IMAGES

UINT GetUILanguage()
{
	if( idSfxLang == 0 )
	{
		idSfxLang = GetUserDefaultUILanguage();

		if( PRIMARYLANGID(idSfxLang) != LANG_ENGLISH /* not english */ )
			return idSfxLang;
		if( GetSystemDefaultUILanguage() == MAKELANGID(LANG_ENGLISH,SUBLANG_DEFAULT) /* english */ &&
				GetSystemDefaultLCID() == SfxSecondaryLangId )
		{
			idSfxLang = SfxSecondaryLangId;
		}
	}

	return idSfxLang;
}

LPCWSTR GetLanguageString( UINT id )
{
	UINT i;
	WCHAR	wszEnvName[sizeof(SFX_STRING_FORMAT)/sizeof(WCHAR)+32];
	LPWSTR	lpwszEnvValue;

	for( i = 0; SfxLangStrings[i].id != 0; i++ )
	{
		if( SfxLangStrings[i].id == id )
			break;
	}
	if( SfxLangStrings[i].id == 0 )
		return L"";

	DWORD dwCurrentLastError = ::GetLastError();
	wsprintf( wszEnvName, SFX_STRING_FORMAT, id );
	DWORD dwSize = GetEnvironmentVariable( wszEnvName, NULL, 0 );
	if( GetLastError() == NO_ERROR )
	{
		// use environment value
		lpwszEnvValue = new WCHAR[dwSize+2];
		if( GetEnvironmentVariable( wszEnvName, lpwszEnvValue, dwSize+1 ) <= dwSize && GetLastError() == NO_ERROR )
		{
			if( SfxLangStrings[i].lpszUnicode != NULL )
			{
				if( lstrcmpi(SfxLangStrings[i].lpszUnicode,lpwszEnvValue) != 0 )
				{
					delete[] SfxLangStrings[i].lpszUnicode;
					SfxLangStrings[i].lpszUnicode = lpwszEnvValue;
				}
				else
				{
					delete[] lpwszEnvValue;
				}
			}
			else
				SfxLangStrings[i].lpszUnicode = lpwszEnvValue;
		}
		else
			delete[] lpwszEnvValue;
	}
	::SetLastError( dwCurrentLastError );

	if( SfxLangStrings[i].lpszUnicode != NULL )
		return SfxLangStrings[i].lpszUnicode;
	
	LPCSTR	lpszReturn = SfxLangStrings[i].strPrimary;
	
	if( SfxLangStrings[i].strSecondary != NULL && GetUILanguage() == SfxSecondaryLangId )
		lpszReturn = SfxLangStrings[i].strSecondary;
	
	int nLength = lstrlenA(lpszReturn)+1;
	SfxLangStrings[i].lpszUnicode = new WCHAR[nLength+2];
	static UINT uACP = (UINT)-1;
	if( uACP == (UINT)-1 )
	{
		WCHAR acp_text[32];
		uACP = CP_ACP;
		if( GetLocaleInfo( idSfxLang, LOCALE_IDEFAULTANSICODEPAGE, acp_text, (sizeof(acp_text)/sizeof(acp_text[0]))-1 ) > 0 )
			uACP = StringToLong( acp_text );
	}
	::MultiByteToWideChar( uACP, 0, lpszReturn, nLength, SfxLangStrings[i].lpszUnicode, nLength+1 );
	
	return SfxLangStrings[i].lpszUnicode;
}

void FreeLanguageStrings()
{
	LANGSTRING * p = SfxLangStrings;
	while( p->id != 0 )
	{
		if( p->lpszUnicode != NULL )
		{
			delete[] p->lpszUnicode;
			p->lpszUnicode = NULL;
		}
		p++;
	}
}

class CLangStrings
{
public:
	~CLangStrings() { FreeLanguageStrings(); };
};

static CLangStrings __lsf;

#if defined(_SFX_USE_PREFIX_PLATFORM) || defined(_SFX_USE_CONFIG_PLATFORM)
	DWORD GetPlatform()
	{
		typedef void (WINAPI * GetNativeSystemInfo_Proc)( __out  LPSYSTEM_INFO lpSystemInfo );
		GetNativeSystemInfo_Proc pfnGetNativeSystemInfo;
		if( (pfnGetNativeSystemInfo = (GetNativeSystemInfo_Proc)::GetProcAddress(hKernel32, "GetNativeSystemInfo" )) != NULL )
		{
			SYSTEM_INFO si;
			pfnGetNativeSystemInfo( &si );
			return si.wProcessorArchitecture;
		}
		return PROCESSOR_ARCHITECTURE_INTEL;
	}
	LPCWSTR GetPlatformName()
	{
		switch( GetPlatform() )
		{
		case PROCESSOR_ARCHITECTURE_AMD64:
			return L"x64";
		default:
			return L"x86";
		}
	}
	LPCWSTR IsPrefixCurrentPlatform( LPCWSTR lpwszString )
	{
		LPCWSTR lpwszReturn;
		DWORD dwPlatform = GetPlatform();
		if( IsPrefixPlatformAmd64(lpwszString) == NULL && IsPrefixPlatformI386(lpwszString) == NULL )
			return lpwszString;
		if( (lpwszReturn = IsPrefixPlatformAmd64(lpwszString)) != NULL && dwPlatform == PROCESSOR_ARCHITECTURE_AMD64 )
			return lpwszReturn;
		if( (lpwszReturn = IsPrefixPlatformI386(lpwszString)) != NULL && dwPlatform == PROCESSOR_ARCHITECTURE_INTEL )
			return lpwszReturn;
		return NULL;
	}
#endif // defined(_SFX_USE_PREFIX_PLATFORM) || defined(_SFX_USE_CONFIG_PLATFORM)

#ifdef _SFX_USE_ELEVATION
	BOOL IsRunAsAdmin()
	{
		BOOL fIsRunAsAdmin = FALSE;
		PSID pAdministratorsGroup = NULL;

		// Allocate and initialize a SID of the administrators group.
		SID_IDENTIFIER_AUTHORITY NtAuthority = SECURITY_NT_AUTHORITY;
		if( !AllocateAndInitializeSid( &NtAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
										0, 0, 0, 0, 0, 0, &pAdministratorsGroup) )
		{
			return FALSE;
		}

		// Determine whether the SID of administrators group is enabled in the primary access token of the process.
		CheckTokenMembership( NULL, pAdministratorsGroup, &fIsRunAsAdmin );

		FreeSid( pAdministratorsGroup );
		return fIsRunAsAdmin;
	}
#endif // _SFX_USE_ELEVATION

#if defined(_SFX_USE_CONFIG_PLATFORM) || defined(_SFX_USE_LANG)
void CreateConfigSignature(
#ifdef _SFX_USE_LANG
						   DWORD dwLangId,
#endif // _SFX_USE_LANG
#ifdef _SFX_USE_CONFIG_PLATFORM
						   LPCSTR lpszPlatformName,
#endif // _SFX_USE_CONFIG_PLATFORM
						   CSfxStringA& strBegin, CSfxStringA& strEnd )
{
	strBegin = kSignatureConfigStart;
	strEnd = kSignatureConfigEnd;
	strBegin = strBegin.Left( strBegin.Len()-1 );
	strEnd = strEnd.Left( strEnd.Len()-1 );

	CHAR Buf[100];

#ifdef _SFX_USE_CONFIG_PLATFORM
	if( lpszPlatformName != NULL && *lpszPlatformName != 0 )
	{
		wsprintfA( Buf, ":%hs", lpszPlatformName );
		strBegin += Buf;
		strEnd += Buf;
	}
#endif // _SFX_USE_CONFIG_PLATFORM

#ifdef _SFX_USE_LANG
	if( dwLangId != 0 )
	{
		wsprintfA( Buf, ":Language:%u", dwLangId );
		strBegin += Buf;
		strEnd += Buf;
	}
#endif // _SFX_USE_LANG

	strBegin += "!";
	strEnd += "!";
}

bool LoadConfigs( IInStream * inStream, CSfxStringA& result )
{
#ifdef _SFX_USE_CONFIG_PLATFORM
	LPCSTR pPlatforms[3];
	#if defined(_WIN64) && defined(_M_X64)
		pPlatforms[0] = "x64";
		pPlatforms[1] = "amd64";
		pPlatforms[2] = NULL;
	#elif defined(_WIN32) && defined(_M_IX86)
		DWORD dwPlatform = GetPlatform();
		switch( dwPlatform )
		{
		case PROCESSOR_ARCHITECTURE_INTEL:
			pPlatforms[0] = "x86";
			pPlatforms[1] = "i386";
			pPlatforms[2] = NULL;
			break;
		case PROCESSOR_ARCHITECTURE_AMD64:
			pPlatforms[0] = "x64";
			pPlatforms[1] = "amd64";
			pPlatforms[2] = NULL;
			break;
		default:
			pPlatforms[0] = NULL;
		}
	#else
		#error "Unknown platform"
	#endif // Win32/Win64
#endif // _SFX_USE_CONFIG_PLATFORM

	CSfxStringA sigBegin;
	CSfxStringA sigEnd;
	CSfxStringA config;
	bool		fResult = false;

	// Load default config
	CreateConfigSignature(
#ifdef _SFX_USE_LANG
		0,
#endif // _SFX_USE_LANG
#ifdef _SFX_USE_CONFIG_PLATFORM
		NULL,
#endif // _SFX_USE_CONFIG_PLATFORM
		sigBegin, sigEnd );
	if( ReadConfig( inStream, sigBegin, sigEnd, config ) != false )
		fResult = true;
	result = config;

#ifdef _SFX_USE_CONFIG_PLATFORM
	LPCSTR * platform = pPlatforms;
	while( *platform != NULL )
	{
		CreateConfigSignature(
#ifdef _SFX_USE_LANG
			0,
#endif // _SFX_USE_LANG
			*platform, sigBegin, sigEnd );
		if( ReadConfig( inStream, sigBegin, sigEnd, config ) != false )
		{
			if( result.Len() != 0 )
				result += "\r\n";
			result += config;
			fResult = true;
		}
		platform++;
	}
#endif // _SFX_USE_CONFIG_PLATFORM

#ifdef _SFX_USE_LANG
	// Selected language, all platforms
	CreateConfigSignature(
		idSfxLang,
	#ifdef _SFX_USE_CONFIG_PLATFORM
		NULL,
	#endif // _SFX_USE_CONFIG_PLATFORM
		sigBegin, sigEnd );
	if( ReadConfig( inStream, sigBegin, sigEnd, config ) != false )
		fResult = true;
	result += config;

	#ifdef _SFX_USE_CONFIG_PLATFORM
		platform = pPlatforms;
		while( *platform != NULL )
		{
			CreateConfigSignature( idSfxLang, *platform, sigBegin, sigEnd );
			if( ReadConfig( inStream, sigBegin, sigEnd, config ) != false )
			{
				if( result.Len() != 0 )
					result += "\r\n";
				result += config;
				fResult = true;
			}
			platform++;
		}
	#endif // _SFX_USE_CONFIG_PLATFORM
#endif // _SFX_USE_LANG

	return fResult;
}
#endif // defined(_SFX_USE_CONFIG_PLATFORM) || defined(_SFX_USE_LANG)

int LoadAndParseConfig( IInStream * inStream, bool compressed, CSfxStringA * data )
{
	CSfxStringA	config;
	inStream->Seek( 0, STREAM_SEEK_SET, NULL );
#if defined(_SFX_USE_CONFIG_PLATFORM) || defined(_SFX_USE_LANG)
	if( LoadConfigs( inStream, config ) == false && compressed == false )
#else
	if( ReadConfig( inStream, kSignatureConfigStart, kSignatureConfigEnd, config ) == false )
#endif // defined(_SFX_USE_CONFIG_PLATFORM) || defined(_SFX_USE_LANG)
	{
		SfxErrorDialog( FALSE, ERR_READ_CONFIG );
		return ERRC_READ_CONFIG;
	}

	if( !config.IsEmpty() )
	{
		// Split SFX config into pairs
		if( GetTextConfig(config,false) == false )
			return ERRC_CONFIG_DATA;
	}

	if( data != NULL )
		*data = config;

	return 0;
}

LPCWSTR CheckPrefix( LPCWSTR lpwszString, LPCWSTR lpwszPrefix, BOOL nCPFlags )
{
	LPCWSTR p = IsSubString( lpwszString, lpwszPrefix );
	if( p == NULL )
		return NULL;
	switch( nCPFlags )
	{
	case CPF_DIGIT:
		if( *p >= L'0' && *p <= L'9' && p[1] == L':' )
			return p+2;
		break;
	case CPF_NUMBER:
		if( *p >= L'0' && *p <= L'9' )
		{
			while( *p >= L'0' && *p <= L'9' ) p++;
			if( *p == L':' )
				return p+1;
		}
		break;
	case CPF_SFX_INDEX:
		if( p[1] == ':' )
		{
			if( (*p >= L'0' && *p <= L'9') ||
				(*p >= L'a' && *p <= L'z') ||
				(*p >= L'A' && *p <= L'Z') )
			{
				return p+2;
			}
		}
		break;
	default:
		if( *p == L':' )
			return p+1;
	}
	return NULL;
}

#ifdef _SFX_USE_PREFIX_PLATFORM
LPCWSTR IsPrefixPlatformI386( LPCWSTR lpwszString )
{
	LPCWSTR lpwszReturn;
	if( (lpwszReturn = CheckPrefix(lpwszString,L"x86",CPF_NONE)) != NULL ||
		(lpwszReturn= CheckPrefix( lpwszString,L"i386",CPF_NONE)) != NULL ||
		(lpwszReturn= CheckPrefix( lpwszString,L"win32",CPF_NONE)) != NULL )
	{
		return lpwszReturn;
	}
	return NULL;
}

LPCWSTR IsPrefixPlatformAmd64( LPCWSTR lpwszString )
{
	LPCWSTR lpwszReturn;
	if( (lpwszReturn = CheckPrefix(lpwszString,L"x64",CPF_NONE)) != NULL ||
		(lpwszReturn= CheckPrefix( lpwszString,L"amd64",CPF_NONE)) != NULL ||
		(lpwszReturn= CheckPrefix( lpwszString,L"win64",CPF_NONE)) != NULL )
	{
		return lpwszReturn;
	}
	return NULL;
}
#endif // _SFX_USE_PREFIX_PLATFORM

#ifdef _SFX_USE_SINGLEINSTANCE
/*---------------------------------------------------------------------------*/
/* Single-instance guard and activation                                      */
/*---------------------------------------------------------------------------*/
static HANDLE	s_hInstanceMutex = NULL;
static HANDLE	s_hActivateEvent = NULL;

#ifndef ASFW_ANY
	#define ASFW_ANY	((DWORD)-1)
#endif

static DWORD SfxInstanceKeyHash( LPCWSTR lpwszKey )
{
	DWORD dwHash = 2166136261u;
	for( ; lpwszKey != NULL && *lpwszKey != 0; lpwszKey++ )
	{
		WCHAR c = *lpwszKey;
		if( c >= L'A' && c <= L'Z' )
			c = (WCHAR)( c + ( L'a' - L'A' ) );
		dwHash ^= (DWORD)(unsigned short)c;
		dwHash *= 16777619u;
	}
	return dwHash;
}

static void SfxInstanceObjectName( LPCWSTR lpwszPrefix, LPCWSTR lpwszKey, LPWSTR lpwszName )
{
	wsprintf( lpwszName, L"Local\\%s_%08X", lpwszPrefix, (unsigned)SfxInstanceKeyHash( lpwszKey ) );
}

bool SfxTryAcquireSingleInstance( LPCWSTR lpwszKey )
{
	if( s_hInstanceMutex != NULL )
		return true;
	WCHAR wszName[64];
	SfxInstanceObjectName( L"7zSfxInst", lpwszKey, wszName );
	HANDLE hMutex = ::CreateMutexW( NULL, FALSE, wszName );
	DWORD dwError = ::GetLastError();
	if( hMutex == NULL )
		return true;			// cannot create the guard, do not block startup
	if( dwError == ERROR_ALREADY_EXISTS )
	{
		::CloseHandle( hMutex );
		return false;
	}
	s_hInstanceMutex = hMutex;
	return true;
}

typedef struct tagSFXACTCTX
{
	DWORD	dwPid;
	HWND	hwndDialog;
	HWND	hwndAny;
} SFXACTCTX;

static BOOL CALLBACK SfxActivateEnumProc( HWND hwnd, LPARAM lParam )
{
	SFXACTCTX * ctx = (SFXACTCTX *)lParam;
	DWORD dwPid = 0;
	WCHAR wszClass[64];
	::GetWindowThreadProcessId( hwnd, &dwPid );
	if( dwPid != ctx->dwPid )
		return TRUE;
	if( ::IsWindowVisible( hwnd ) == FALSE )
		return TRUE;
	if( ::GetWindow( hwnd, GW_OWNER ) != NULL )
		return TRUE;
	wszClass[0] = 0;
	::GetClassNameW( hwnd, wszClass, 64 );
	if( lstrcmpiW( wszClass, L"#32770" ) == 0 )
	{
		ctx->hwndDialog = hwnd;
		return FALSE;	// dialog found, stop enumeration
	}
	if( ctx->hwndAny == NULL )
		ctx->hwndAny = hwnd;
	return TRUE;
}

static void SfxBringOwnWindowToFront()
{
	SFXACTCTX ctx;
	ctx.dwPid = ::GetCurrentProcessId();
	ctx.hwndDialog = NULL;
	ctx.hwndAny = NULL;
	::EnumWindows( SfxActivateEnumProc, (LPARAM)&ctx );
	HWND hwnd = ctx.hwndDialog != NULL ? ctx.hwndDialog : ctx.hwndAny;
	if( hwnd == NULL )
		return;
	if( ::IsIconic( hwnd ) != FALSE )
		::ShowWindow( hwnd, SW_RESTORE );
	::BringWindowToTop( hwnd );
	::SetForegroundWindow( hwnd );
	FLASHWINFO fi;
	fi.cbSize = sizeof( fi );
	fi.hwnd = hwnd;
	fi.dwFlags = FLASHW_ALL;
	fi.uCount = 3;
	fi.dwTimeout = 0;
	::FlashWindowEx( &fi );
}

static DWORD WINAPI SfxInstanceWatcherProc( LPVOID lpParam )
{
	HANDLE hEvent = (HANDLE)lpParam;
	for(;;)
	{
		if( ::WaitForSingleObject( hEvent, INFINITE ) != WAIT_OBJECT_0 )
			break;
		SfxBringOwnWindowToFront();
	}
	return 0;
}

void SfxStartInstanceWatcher( LPCWSTR lpwszKey )
{
	if( s_hActivateEvent != NULL )
		return;
	WCHAR wszName[64];
	SfxInstanceObjectName( L"7zSfxAct", lpwszKey, wszName );
	s_hActivateEvent = ::CreateEventW( NULL, FALSE, FALSE, wszName );
	if( s_hActivateEvent == NULL )
		return;
	HANDLE hThread = ::CreateThread( NULL, 0, SfxInstanceWatcherProc, s_hActivateEvent, 0, NULL );
	if( hThread != NULL )
		::CloseHandle( hThread );
}

bool SfxActivateRunningInstance( LPCWSTR lpwszKey )
{
	WCHAR wszName[64];
	SfxInstanceObjectName( L"7zSfxAct", lpwszKey, wszName );
	HANDLE hEvent = ::OpenEventW( EVENT_MODIFY_STATE, FALSE, wszName );
	if( hEvent == NULL )
		return false;
	::AllowSetForegroundWindow( ASFW_ANY );
	BOOL bResult = ::SetEvent( hEvent );
	::CloseHandle( hEvent );
	return bResult != FALSE;
}
#endif // _SFX_USE_SINGLEINSTANCE

#ifdef _SFX_USE_EXTRACT_MASK
int SfxComponentsLoad()
{
	gSfxComponents.Clear();
	LPCWSTR lpwszShow = GetTextConfigValue( CFG_SHOWCOMPONENTS );
	if( lpwszShow == NULL || lpwszShow[0] != L'1' )
		return 0;
	for( int idx = 1; idx <= SDC_COMPONENT_MAX; idx++ )
	{
		WCHAR wszNum[16];
		wsprintfW( wszNum, L"%d", idx );
		CSfxStringU strID = CFG_COMPONENT;
		strID += wszNum;
		LPCWSTR lpwszValue = GetTextConfigValue( (LPCWSTR)strID );
		if( lpwszValue == NULL )
			break;
		CSfxStringU fields[4];
		int nField = 0;
		for( LPCWSTR p = lpwszValue; *p != L'\0'; p++ )
		{
			if( *p == L'|' && nField < 3 )
				nField++;
			else
				fields[nField] += *p;
		}
		fields[0].Trim();
		fields[1].Trim();
		fields[2].Trim();
		fields[3].Trim();
		if( fields[0].IsEmpty() != false || fields[1].IsEmpty() != false )
			continue;
		SfxComponentItem item;
		item.Label = fields[0];
		item.Masks = fields[1];
		item.Conditions = fields[3];
		item.DefaultChecked = TRUE;
		if( nField >= 2 && fields[2].IsEmpty() == false )
		{
			if( fields[2][0] == L'0' || fields[2][0] == L'n' || fields[2][0] == L'N' )
				item.DefaultChecked = FALSE;
		}
		item.Checked = item.DefaultChecked;
		item.PrevChecked = item.Checked;
		item.Disabled = FALSE;
		gSfxComponents.Add( item );
	}
	SfxComponentsRefreshDependencies();
	return (int)gSfxComponents.Size();
}

static bool SfxComponentConditionSingle( LPCWSTR lpwszCondition )
{
	CSfxStringU cond = lpwszCondition;
	cond.Trim();
	if( cond.IsEmpty() != false )
		return true;
	BOOL fNegate = FALSE;
	if( cond[0] == L'!' )
	{
		fNegate = TRUE;
		cond = cond.Mid( 1, cond.Len() - 1 );
		cond.Trim();
	}
	bool fResult = true;
	if( lstrcmpiW( (LPCWSTR)cond, L"admin" ) == 0 )
		fResult = SfxEnvIsElevated() != FALSE;
	else if( lstrcmpiW( (LPCWSTR)cond, L"online" ) == 0 )
		fResult = SfxEnvHasInternet() != FALSE;
	else if( lstrcmpiW( (LPCWSTR)cond, L"dotnet" ) == 0 )
		fResult = SfxEnvHasDotNet4() != FALSE;
	else if( lstrcmpiW( (LPCWSTR)cond, L"java" ) == 0 )
		fResult = SfxEnvHasJava() != FALSE;
	else if( wcsncmp( (LPCWSTR)cond, L"os:", 3 ) == 0 )
	{
		int nMajor = 0, nMinor = 0;
		LPCWSTR p = (LPCWSTR)cond + 3;
		while( *p >= L'0' && *p <= L'9' ) { nMajor = nMajor * 10 + ( *p - L'0' ); p++; }
		if( *p == L'.' )
		{
			p++;
			while( *p >= L'0' && *p <= L'9' ) { nMinor = nMinor * 10 + ( *p - L'0' ); p++; }
		}
		fResult = SfxEnvOsAtLeast( nMajor, nMinor ) != FALSE;
	}
	else if( wcsncmp( (LPCWSTR)cond, L"comp:", 5 ) == 0 )
	{
		LPCWSTR p = (LPCWSTR)cond + 5;
		int nIndex = -1;
		if( *p >= L'0' && *p <= L'9' )
		{
			int nValue = 0;
			while( *p >= L'0' && *p <= L'9' ) { nValue = nValue * 10 + ( *p - L'0' ); p++; }
			if( nValue >= 1 && nValue <= (int)gSfxComponents.Size() )
				nIndex = nValue - 1;
		}
		else
		{
			for( int i = 0; i < (int)gSfxComponents.Size(); i++ )
			{
				if( lstrcmpiW( (LPCWSTR)gSfxComponents[i].Label, p ) == 0 )
				{
					nIndex = i;
					break;
				}
			}
		}
		fResult = ( nIndex >= 0 && gSfxComponents[nIndex].Checked != FALSE && gSfxComponents[nIndex].Disabled == FALSE ) ? true : false;
	}
	if( fNegate != FALSE )
		fResult = !fResult;
	return fResult;
}

bool SfxComponentConditionMet( LPCWSTR lpwszCondition )
{
	if( lpwszCondition == NULL || lpwszCondition[0] == L'\0' )
		return true;
	CSfxStringU cond = lpwszCondition;
	for( int i = 0; i <= cond.Len(); i++ )
	{
		CSfxStringU part;
		int start = i;
		while( i < cond.Len() && cond[i] != L';' )
			i++;
		part = cond.Mid( start, i - start );
		part.Trim();
		if( part.IsEmpty() == false && SfxComponentConditionSingle( (LPCWSTR)part ) == false )
			return false;
	}
	return true;
}

void SfxComponentsRefreshDependencies()
{
	int nCount = (int)gSfxComponents.Size();
	for( int nPass = 0; nPass < nCount + 1; nPass++ )
	{
		bool fChanged = false;
		for( int i = 0; i < nCount; i++ )
		{
			SfxComponentItem & item = gSfxComponents[i];
			bool fMet = SfxComponentConditionMet( (LPCWSTR)item.Conditions );
			if( fMet == false )
			{
				if( item.Disabled == FALSE )
				{
					item.PrevChecked = item.Checked;
					item.Disabled = TRUE;
					fChanged = true;
				}
				if( item.Checked != FALSE )
				{
					item.Checked = FALSE;
					fChanged = true;
				}
			}
			else if( item.Disabled != FALSE )
			{
				item.Disabled = FALSE;
				item.Checked = item.PrevChecked;
				fChanged = true;
			}
		}
		if( fChanged == false )
			break;
	}
}

bool SfxComponentsPathSelected( LPCWSTR lpwszRelPath )
{
	if( gSfxComponents.Size() == 0 )
		return true;
	CSfxStringU relPath = lpwszRelPath;
	for( int i = 0; i < (int)gSfxComponents.Size(); i++ )
	{
		SfxComponentItem & item = gSfxComponents[i];
		if( item.Checked != FALSE )
			continue;
		CSfxStringU mask;
		for( int j = 0; j <= item.Masks.Len(); j++ )
		{
			WCHAR c = ( j < item.Masks.Len() ) ? item.Masks[j] : L';';
			if( c == L';' )
			{
				mask.Trim();
				if( mask.IsEmpty() == false )
				{
					bool fMatch = DoesWildcardMatchName( CSfxStringU( (LPCWSTR)mask ), relPath ) != false;
					int nMaskLen = mask.Len();
					if( fMatch == false && nMaskLen >= 2 && mask[nMaskLen-1] == L'*' &&
							( mask[nMaskLen-2] == L'\\' || mask[nMaskLen-2] == L'/' ) )
					{
						CSfxStringU prefix = mask.Left( nMaskLen - 2 );
						if( prefix.IsEmpty() == false &&
								DoesWildcardMatchName( prefix, relPath ) != false )
							fMatch = true;
					}
					if( fMatch != false )
						return false;
				}
				mask.Empty();
			}
			else
				mask += c;
		}
	}
	return true;
}
#endif // _SFX_USE_EXTRACT_MASK

static BOOL SfxConfigIsKnownParam( LPCWSTR lpwszName )
{
	static LPCWSTR KnownParams[] = {
		L"Title", L"ErrorTitle", L"WarningTitle", L"GUIMode", L"UIStyle", L"GUIFlags",
		L"MiscFlags", L"BeginPrompt", L"InstallPath", L"SingleInstance", L"Archive",
		L"ExtractOnly", L"ExtractOnlyList", L"SfxAuthor", L"ExtractTitle", L"ExtractCancelText",
		L"ExtractDialogText", L"ExtractDialogWidth", L"RunProgram", L"AutoInstall", L"Shortcut",
		L"Delete", L"SelfDelete", L"ExtractPathTitle", L"ExtractPathText", L"HelpText",
		L"OverwriteMode", L"CancelPrompt", L"ExtractPathWidth", L"FinishMessage", L"ExecuteFile",
		L"ExecuteParameters", L"Directory", L"Progress", L"SetEnvironment", L"BeginPromptTimeout",
		L"LogFile", L"RetryAttempts", L"Language", L"PayloadCRC", L"CleanMode", L"TempPrefix",
		L"CheckExitCode", L"RunAfter", L"RunOnFinish", L"RunOnFinishText", L"RunOnFinishChecked",
		L"HomePageText", L"HomePageUrl", L"LicenseText", L"LicenseTitle", L"LicenseAcceptText",
		L"LicenseRequired", L"ShowContents", L"ContentsTitle", L"ContentsText", L"ShowComponents",
		L"ComponentsTitle", L"ComponentsText", L"Component", L"ShowLanguage", L"LanguageList",
		L"LanguageTitle", L"LanguageText", L"ShowStartMenu", L"StartMenuTitle", L"StartMenuText",
		L"StartMenuFolder", L"ReadMe", L"ReadMeText", L"ReadMeChecked", L"Reboot", L"RebootText",
		L"DesktopShortcut", L"DesktopShortcutText", L"DesktopShortcutChecked",
		L"StartMenuFolderChecked", L"StartMenuFolderCheckText", L"VisitSiteChecked", L"VisitSiteText",
		L"VisitSiteRequired", L"WaitWindow", L"PayloadSHA256", L"Password", L"PasswordTitle",
		L"PasswordText", L"PasswordWrongText", L"VolumeNameStyle", L"ExecuteOnLoad", L"PreExtract",
		L"ExtractMaskInclude", L"ExtractMaskExclude", L"Move", L"Copy", L"KillProcess",
		L"Registry", L"RegistryCleanup", L"RegistryRestore", L"RegistrySave", L"Portable",
		L"KeepOnError", L"DataDir", L"PortableFallback", L"PortableApp", L"RegistryRestorePersist", L"LiveMode",
		L"PortableProfile", L"PortableExclude", L"PathRestore", L"LinkDir", L"RequireAdmin", L"InstallScope", L"ShowInstallScope", L"InstallScopeTitle", L"InstallScopeText",
		L"RequireOS", L"RequireOnline", L"RequireDotNet", L"RequireJava", L"WaitProcess",
		L"IniWrite", L"SystemRefresh", L"RegistryImport", L"RegistryExport", L"RegistryApply",
		L"RegistryRestoreScope", L"Env", L"EnvUnset", L"TempDir", L"RegistryDelta", L"LockTimeout",
		L"Uninstall", L"UninstallKeepData", L"UninstallName", L"UninstallControlPanel",
		L"UninstallDisplayName", L"UninstallVersion", L"UninstallPublisher", L"UninstallIcon",
		L"UninstallKey", NULL
	};
	static LPCWSTR MultiplePrefixes[] = {
		L"GUIFlags", L"MiscFlags", L"RunProgram", L"AutoInstall", L"Shortcut", L"Delete",
		L"ExecuteFile", L"SetEnvironment", L"Registry", L"RegistryCleanup", L"RegistryRestore",
		L"RegistrySave", L"Env", L"EnvUnset", L"IniWrite", L"WaitProcess", L"LinkDir",
		L"PathRestore", L"RegistryImport", L"RegistryExport", L"RegistryDelta",
		L"ExecuteOnLoad", L"PreExtract", L"ExtractMaskInclude", L"ExtractMaskExclude",
		L"Component", NULL
	};
	for( int i = 0; KnownParams[i] != NULL; i++ )
	{
		if( lstrcmpW( KnownParams[i], lpwszName ) == 0 )
			return TRUE;
	}
	for( int i = 0; MultiplePrefixes[i] != NULL; i++ )
	{
		int nLen = lstrlenW( MultiplePrefixes[i] );
		if( wcsncmp( lpwszName, MultiplePrefixes[i], nLen ) == 0 && lpwszName[nLen] != L'\0' )
		{
			LPCWSTR p = lpwszName + nLen;
			while( *p >= L'0' && *p <= L'9' )
				p++;
			if( *p == L'\0' )
				return TRUE;
		}
	}
	return FALSE;
}

static BOOL SfxConfigHasComponent()
{
	for( int i = 1; i <= SDC_COMPONENT_MAX; i++ )
	{
		WCHAR wszNum[16];
		wsprintfW( wszNum, L"%d", i );
		CSfxStringU strID = CFG_COMPONENT;
		strID += wszNum;
		if( GetTextConfigValue( (LPCWSTR)strID ) != NULL )
			return TRUE;
	}
	return FALSE;
}

void SfxConfigValidate()
{
	if( SfxLogReady() == false )
		return;
	int nWarnings = 0;
	SfxLogAppend( L"[config] validation start" );
	for( int i = 0; i < (int)gConfig.Size(); i++ )
	{
		LPCWSTR lpwszID = gConfig[i].ID;
		if( lpwszID == NULL || lpwszID[0] == L'\0' )
			continue;
		if( SfxConfigIsKnownParam( lpwszID ) == FALSE )
		{
			CSfxStringU line = L"[config] warning: unknown parameter: ";
			line += lpwszID;
			SfxLogAppend( (LPCWSTR)line );
			nWarnings++;
		}
	}
	LPCWSTR lpwszMode = GetTextConfigValue( CFG_GUIMODE );
	if( lpwszMode != NULL && lpwszMode[0] != L'\0' )
	{
		long nMode = StringToLong( lpwszMode );
		if( lstrcmpW( lpwszMode, L"0" ) != 0 && lstrcmpW( lpwszMode, L"1" ) != 0 &&
				lstrcmpW( lpwszMode, L"2" ) != 0 )
		{
			CSfxStringU line = L"[config] warning: invalid GUIMode value: ";
			line += lpwszMode;
			SfxLogAppend( (LPCWSTR)line );
			nWarnings++;
		}
		if( nMode == GUIMODE_HIDDEN )
		{
			static LPCWSTR DialogParams[] = {
				CFG_BEGINPROMPT, CFG_LICENSETEXT, CFG_SHOWLANGUAGE,
				CFG_SHOWCONTENTS, CFG_SHOWCOMPONENTS, CFG_SHOWSTARTMENU, NULL
			};
			for( int i = 0; DialogParams[i] != NULL; i++ )
			{
				LPCWSTR v = GetTextConfigValue( DialogParams[i] );
				if( v != NULL && v[0] != L'\0' && lstrcmpW( v, L"0" ) != 0 )
				{
					CSfxStringU line = L"[config] warning: conflict: GUIMode=2 (hidden) suppresses ";
					line += DialogParams[i];
					SfxLogAppend( (LPCWSTR)line );
					nWarnings++;
				}
			}
		}
	}
	LPCWSTR lpwszStyle = GetTextConfigValue( CFG_UISTYLE );
	if( lpwszStyle != NULL && lpwszStyle[0] != L'\0' &&
			lstrcmpiW( lpwszStyle, L"Wizard" ) != 0 &&
			lstrcmpiW( lpwszStyle, L"Classic" ) != 0 &&
			lstrcmpW( lpwszStyle, L"0" ) != 0 && lstrcmpW( lpwszStyle, L"1" ) != 0 )
	{
		CSfxStringU line = L"[config] warning: invalid UIStyle value: ";
		line += lpwszStyle;
		SfxLogAppend( (LPCWSTR)line );
		nWarnings++;
	}
	LPCWSTR lpwszOverwrite = GetTextConfigValue( CFG_OVERWRITE_MODE );
	if( lpwszOverwrite != NULL && lpwszOverwrite[0] != L'\0' )
	{
		long nOverwrite = StringToLong( lpwszOverwrite );
		if( nOverwrite < 0 || nOverwrite > OVERWRITE_MODE_MAX )
		{
			CSfxStringU line = L"[config] warning: invalid OverwriteMode value: ";
			line += lpwszOverwrite;
			SfxLogAppend( (LPCWSTR)line );
			nWarnings++;
		}
	}
	LPCWSTR lpwszExtractOnly = GetTextConfigValue( CFG_EXTRACTONLY );
	if( lpwszExtractOnly != NULL && lpwszExtractOnly[0] == L'1' )
	{
		static LPCWSTR Ignored[] = { CFG_RUNPROGRAM, CFG_AUTOINSTALL, CFG_EXECUTEFILE, CFG_RUNAFTER, NULL };
		for( int i = 0; Ignored[i] != NULL; i++ )
		{
			if( GetTextConfigValue( Ignored[i] ) != NULL )
			{
				CSfxStringU line = L"[config] warning: conflict: ExtractOnly=1 with ";
				line += Ignored[i];
				SfxLogAppend( (LPCWSTR)line );
				nWarnings++;
			}
		}
	}
	LPCWSTR lpwszShowComp = GetTextConfigValue( CFG_SHOWCOMPONENTS );
	BOOL fShowComponents = ( lpwszShowComp != NULL && lpwszShowComp[0] == L'1' ) ? TRUE : FALSE;
	BOOL fHasComponents = SfxConfigHasComponent();
	if( fShowComponents != FALSE && fHasComponents == FALSE )
	{
		SfxLogAppend( L"[config] warning: conflict: ShowComponents=1 without any ComponentN" );
		nWarnings++;
	}
	if( fShowComponents == FALSE && fHasComponents != FALSE )
	{
		SfxLogAppend( L"[config] warning: conflict: ComponentN is ignored because ShowComponents is not 1" );
		nWarnings++;
	}
	CSfxStringU summary = L"[config] validation done: warnings=";
	WCHAR wszNum[16];
	wsprintfW( wszNum, L"%d", nWarnings );
	summary += wszNum;
	SfxLogAppend( (LPCWSTR)summary );
}

BOOL SfxRequestReboot()
{
	HANDLE hToken = NULL;
	if( ::OpenProcessToken( ::GetCurrentProcess(),
			TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken ) != FALSE )
	{
		LUID luid;
		if( ::LookupPrivilegeValueW( NULL, SE_SHUTDOWN_NAME, &luid ) != FALSE )
		{
			TOKEN_PRIVILEGES tp;
			::ZeroMemory( &tp, sizeof( tp ) );
			tp.PrivilegeCount = 1;
			tp.Privileges[0].Luid = luid;
			tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
			::AdjustTokenPrivileges( hToken, FALSE, &tp, sizeof( tp ), NULL, NULL );
		}
		::CloseHandle( hToken );
	}
	return ( ::ExitWindowsEx( EWX_REBOOT | EWX_FORCEIFHUNG, 0 ) != FALSE ) ? TRUE : FALSE;
}