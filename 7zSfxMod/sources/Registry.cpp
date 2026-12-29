/*---------------------------------------------------------------------------*/
/* File:        Registry.cpp                                                 */
/* Description: Registry=, RegistryCleanup=, RegistryRestore=, RegistrySave= */
/*              and the -RegistryRemove portable mode                        */
/*---------------------------------------------------------------------------*/
#include "stdafx.h"
#include "7zSfxModInt.h"

#pragma comment(lib, "advapi32.lib")

#ifndef ERRC_REGISTRY
	#define ERRC_REGISTRY 13
#endif

int			nPortableMode = 0;
int			nKeepOnError = 0;
CSfxStringU	strDataDir;
bool		fRegistryRemove = false;
bool		fPortableReset = false;
CSfxStringU	strRegistryRemoveList;
CSfxStringU	strPortableAppRoot;		// PortableApp= : derived HKCU\Software\<Vendor\App>

/*---------------------------------------------------------------------------*/
// Small helpers
/*---------------------------------------------------------------------------*/
static CSfxStringU SfxRegHexFromBytes( const BYTE * data, DWORD size )
{
	static const WCHAR hex[] = L"0123456789ABCDEF";
	CSfxStringU out;
	for( DWORD i = 0; i < size; i++ )
	{
		out += hex[ (data[i] >> 4) & 0x0F ];
		out += hex[ data[i] & 0x0F ];
	}
	return out;
}

static bool SfxRegBytesFromHex( LPCWSTR lpwszHex, CSfxStringU & error, BYTE ** ppData, DWORD * pSize )
{
	*ppData = NULL;
	*pSize = 0;
	int nLen = ::lstrlenW( lpwszHex );
	BYTE * p = new BYTE[ (nLen / 2) + 1 ];
	DWORD nOut = 0;
	WCHAR hi = 0;
	bool fHi = false;
	for( int i = 0; i < nLen; i++ )
	{
		WCHAR c = lpwszHex[i];
		if( c == L' ' || c == L'\t' || c == L'-' || c == L',' )
			continue;
		int v;
		if( c >= L'0' && c <= L'9' ) v = c - L'0';
		else if( c >= L'a' && c <= L'f' ) v = c - L'a' + 10;
		else if( c >= L'A' && c <= L'F' ) v = c - L'A' + 10;
		else
		{
			delete [] p;
			error = L"REG_BINARY: invalid hex digit";
			return false;
		}
		if( fHi == false )
		{
			hi = (WCHAR)v;
			fHi = true;
		}
		else
		{
			p[nOut++] = (BYTE)( (hi << 4) | v );
			fHi = false;
		}
	}
	if( fHi != false )
	{
		delete [] p;
		error = L"REG_BINARY: odd number of hex digits";
		return false;
	}
	*ppData = p;
	*pSize = nOut;
	return true;
}

static bool SfxRegParseNumber( LPCWSTR lpwszValue, unsigned __int64 & value )
{
	CSfxStringU s = lpwszValue;
	s.Trim();
	if( s.IsEmpty() != false )
		return false;
	LPCWSTR p = s;
	int base = 10;
	if( p[0] == L'0' && (p[1] == L'x' || p[1] == L'X') )
	{
		base = 16;
		p += 2;
	}
	if( *p == L'\0' )
		return false;
	unsigned __int64 v = 0;
	for( ; *p != L'\0'; p++ )
	{
		int d;
		if( *p >= L'0' && *p <= L'9' ) d = *p - L'0';
		else if( base == 16 && *p >= L'a' && *p <= L'f' ) d = *p - L'a' + 10;
		else if( base == 16 && *p >= L'A' && *p <= L'F' ) d = *p - L'A' + 10;
		else
			return false;
		if( v > (0xFFFFFFFFFFFFFFFFULL - (unsigned __int64)d) / (unsigned __int64)base )
			return false;
		v = v * (unsigned __int64)base + (unsigned __int64)d;
	}
	value = v;
	return true;
}

static HKEY SfxRegRootFromName( LPCWSTR lpwszName, CSfxStringU & rest )
{
	LPCWSTR p = lpwszName;
	if( lstrcmpiW( p, L"HKLM" ) == 0 || lstrcmpiW( p, L"HKEY_LOCAL_MACHINE" ) == 0 )
	{
		rest = L"";
		return HKEY_LOCAL_MACHINE;
	}
	if( lstrcmpiW( p, L"HKCU" ) == 0 || lstrcmpiW( p, L"HKEY_CURRENT_USER" ) == 0 )
	{
		rest = L"";
		return HKEY_CURRENT_USER;
	}
	if( lstrcmpiW( p, L"HKCR" ) == 0 || lstrcmpiW( p, L"HKEY_CLASSES_ROOT" ) == 0 )
	{
		rest = L"";
		return HKEY_CLASSES_ROOT;
	}
	if( lstrcmpiW( p, L"HKU" ) == 0 || lstrcmpiW( p, L"HKEY_USERS" ) == 0 )
	{
		rest = L"";
		return HKEY_USERS;
	}
	if( lstrcmpiW( p, L"HKCC" ) == 0 || lstrcmpiW( p, L"HKEY_CURRENT_CONFIG" ) == 0 )
	{
		rest = L"";
		return HKEY_CURRENT_CONFIG;
	}
	rest = L"";
	return NULL;
}

/*---------------------------------------------------------------------------*/
// Split "a,b,,c" keeping empty fields; quotes and { } protect commas.
/*---------------------------------------------------------------------------*/
static int SfxRegSplit( LPCWSTR src, CSfxStringU * fields, int maxFields )
{
	int n = 0;
	if( src == NULL )
		return 0;
	LPCWSTR p = src;
	while( n < maxFields )
	{
		CSfxStringU value;
		while( *p != L'\0' && *p != L',' )
		{
			WCHAR close = 0;
			if( *p == L'"' ) close = L'"';
			else if( *p == L'{' ) close = L'}';
			if( close != 0 )
			{
				p++;
				while( *p != L'\0' && *p != close )
				{
					value += *p;
					p++;
				}
				if( *p == close )
					p++;
				continue;
			}
			value += *p;
			p++;
		}
		value.Trim();
		fields[n++] = value;
		if( *p == L'\0' )
			break;
		p++;
	}
	return n;
}

// Split on an explicit delimiter: the on-disk snapshot uses '|', the config lines use ','
static int SfxRegSplitBy( LPCWSTR src, WCHAR delim, CSfxStringU * fields, int maxFields )
{
	int n = 0;
	if( src == NULL )
		return 0;
	LPCWSTR p = src;
	while( n < maxFields )
	{
		CSfxStringU value;
		while( *p != L'\0' && *p != delim )
		{
			value += *p;
			p++;
		}
		fields[n++] = value;
		if( *p == L'\0' )
			break;
		p++;
	}
	return n;
}

/*---------------------------------------------------------------------------*/
// A single Registry= operation
/*---------------------------------------------------------------------------*/
struct SfxRegOp
{
	HKEY		root;
	CSfxStringU	path;
	CSfxStringU	valueName;
	CSfxStringU	typeName;
	CSfxStringU	data;
	DWORD		view;
	bool		fDelete;
	bool		fDeleteKey;
	bool		fCreate;
};

static bool SfxRegKnownType( LPCWSTR lpwszType )
{
	return ( lstrcmpiW( lpwszType, L"REG_SZ" ) == 0
		|| lstrcmpiW( lpwszType, L"REG_EXPAND_SZ" ) == 0
		|| lstrcmpiW( lpwszType, L"REG_DWORD" ) == 0
		|| lstrcmpiW( lpwszType, L"REG_QWORD" ) == 0
		|| lstrcmpiW( lpwszType, L"REG_MULTI_SZ" ) == 0
		|| lstrcmpiW( lpwszType, L"REG_BINARY" ) == 0 );
}

static DWORD SfxRegTypeId( LPCWSTR lpwszType )
{
	if( lstrcmpiW( lpwszType, L"REG_EXPAND_SZ" ) == 0 ) return REG_EXPAND_SZ;
	if( lstrcmpiW( lpwszType, L"REG_DWORD" ) == 0 ) return REG_DWORD;
	if( lstrcmpiW( lpwszType, L"REG_QWORD" ) == 0 ) return REG_QWORD;
	if( lstrcmpiW( lpwszType, L"REG_MULTI_SZ" ) == 0 ) return REG_MULTI_SZ;
	if( lstrcmpiW( lpwszType, L"REG_BINARY" ) == 0 ) return REG_BINARY;
	return REG_SZ;
}

static bool SfxRegForbidden( HKEY root, LPCWSTR lpwszPath )
{
	CSfxStringU p = lpwszPath;
	CSfxStringU lower;
	for( LPCWSTR s = p; *s != L'\0'; s++ )
	{
		WCHAR c = *s;
		if( c >= L'A' && c <= L'Z' ) c = (WCHAR)( c + 32 );
		lower += c;
	}
	if( root == HKEY_LOCAL_MACHINE )
	{
		if( lower.Find( L"software\\microsoft" ) == 0 ) return true;
		if( lower.Find( L"system" ) == 0 ) return true;
		if( lower.Find( L"software\\classes" ) == 0 ) return true;
	}
	if( root == HKEY_CURRENT_USER )
	{
		if( lower.Find( L"software\\microsoft\\windows" ) == 0 ) return true;
	}
	return false;
}

static bool SfxRegParseLine( LPCWSTR lpwszLine, SfxRegOp & op, CSfxStringU & error )
{
	op.root = NULL;
	op.view = 0;
	op.fDelete = op.fDeleteKey = op.fCreate = false;

	CSfxStringU fields[10];
	int n = SfxRegSplit( lpwszLine, fields, 10 );
	if( n < 1 || fields[0].IsEmpty() != false )
	{
		error = L"empty Registry line";
		return false;
	}

	// root and path
	CSfxStringU rootName;
	LPCWSTR p = fields[0];
	LPCWSTR sep = NULL;
	for( LPCWSTR s = p; *s != L'\0'; s++ )
	{
		if( *s == L'\\' || *s == L'/' )
		{
			sep = s;
			break;
		}
	}
	if( sep == NULL )
	{
		error = L"Registry: root without key path";
		return false;
	}
	rootName = p;
	rootName.ReleaseBuffer( (int)( sep - p ) );
	CSfxStringU path = sep + 1;
	path.Trim();
	op.path = path;
	op.root = SfxRegRootFromName( (LPCWSTR)rootName, path );
	if( op.root == NULL )
	{
		error = L"Registry: unknown root (HKLM/HKCU/HKCR/HKU/HKCC)";
		return false;
	}
	if( op.path.IsEmpty() != false )
	{
		error = L"Registry: empty key path";
		return false;
	}
	if( SfxRegForbidden( op.root, (LPCWSTR)op.path ) != false )
	{
		error = L"Registry: key is not allowed by policy";
		return false;
	}

	// value name / type / data
	if( n > 1 ) op.valueName = fields[1];
	// unescape the doubled backslashes left after config parsing
	if( n > 2 ) op.typeName = fields[2];
	if( n > 3 ) op.data = fields[3];

	// flags: 32/64 may follow the data; delete/deletekey/create can also
	// occupy the type or data slot (root,,,create / root,value,,,delete)
	for( int i = 2; i < n; i++ )
	{
		LPCWSTR f = fields[i];
		if( lstrcmpiW( f, L"32" ) == 0 ) op.view = KEY_WOW64_32KEY;
		else if( lstrcmpiW( f, L"64" ) == 0 ) op.view = KEY_WOW64_64KEY;
		else if( lstrcmpiW( f, L"delete" ) == 0 ) op.fDelete = true;
		else if( lstrcmpiW( f, L"deletekey" ) == 0 ) op.fDeleteKey = true;
		else if( lstrcmpiW( f, L"create" ) == 0 ) op.fCreate = true;
	}

	// delete / deletekey / create may also come in the type slot
	if( op.fDelete == false && op.fDeleteKey == false && op.fCreate == false )
	{
		if( lstrcmpiW( (LPCWSTR)op.typeName, L"delete" ) == 0 ) op.fDelete = true;
		else if( lstrcmpiW( (LPCWSTR)op.typeName, L"deletekey" ) == 0 ) op.fDeleteKey = true;
		else if( lstrcmpiW( (LPCWSTR)op.typeName, L"create" ) == 0 ) op.fCreate = true;
	}
	if( (op.fDelete != false) + (op.fDeleteKey != false) + (op.fCreate != false) > 1 )
	{
		error = L"Registry: delete/deletekey/create are mutually exclusive";
		return false;
	}
	if( op.fDelete == false && op.fDeleteKey == false && op.fCreate == false &&
			SfxRegKnownType( (LPCWSTR)op.typeName ) == false )
	{
		error = L"Registry: unknown value type";
		return false;
	}
	return true;
}

static void SfxRegExpand( SfxRegOp & op )
{
	CSfxStringU path = op.path;
	CSfxStringU name = op.valueName;
	CSfxStringU data = op.data;
	ReplaceVariablesEx( path );
	ReplaceVariablesEx( name );
	ReplaceVariablesEx( data );
	op.path = path;
	op.valueName = name;
	op.data = data;
}

static bool SfxRegBuildValue(
	const SfxRegOp & op, DWORD & type, BYTE * & data, DWORD & size, CSfxStringU & error )
{
	data = NULL;
	size = 0;
	error.Empty();
	if( op.fDelete != false || op.fDeleteKey != false || op.fCreate != false )
		return true;

	type = SfxRegTypeId( (LPCWSTR)op.typeName );

	if( lstrcmpiW( (LPCWSTR)op.typeName, L"REG_DWORD" ) == 0 )
	{
		unsigned __int64 v;
		if( SfxRegParseNumber( (LPCWSTR)op.data, v ) == false || v > 0xFFFFFFFFULL )
		{
			error = L"Registry: REG_DWORD out of range";
			return false;
		}
		data = new BYTE[4];
		*(DWORD*)data = (DWORD)v;
		size = 4;
		return true;
	}
	if( lstrcmpiW( (LPCWSTR)op.typeName, L"REG_QWORD" ) == 0 )
	{
		unsigned __int64 v;
		if( SfxRegParseNumber( (LPCWSTR)op.data, v ) == false )
		{
			error = L"Registry: REG_QWORD out of range";
			return false;
		}
		data = new BYTE[8];
		*(unsigned __int64*)data = v;
		size = 8;
		return true;
	}
	if( lstrcmpiW( (LPCWSTR)op.typeName, L"REG_BINARY" ) == 0 )
	{
		if( SfxRegBytesFromHex( (LPCWSTR)op.data, error, &data, &size ) == false )
			return false;
		return true;
	}
	if( lstrcmpiW( (LPCWSTR)op.typeName, L"REG_MULTI_SZ" ) == 0 )
	{
		// "a|b|c" -> a\0b\0c\0\0
		CSfxStringU all;
		CSfxStringU item;
		LPCWSTR s = op.data;
		for( ;; )
		{
			if( *s == L'|' || *s == L'\0' )
			{
				all += item;
				all += L'\0';
				item.Empty();
				if( *s == L'\0' )
					break;
			}
			else
				item += *s;
			s++;
		}
		all += L'\0';
		size = (DWORD)( all.Len() * sizeof(WCHAR) );
		data = new BYTE[ size ];
		::memcpy( data, (LPCWSTR)all, size );
		return true;
	}

	// REG_SZ / REG_EXPAND_SZ
	size = (DWORD)( ( op.data.Len() + 1 ) * sizeof(WCHAR) );
	data = new BYTE[ size ];
	::memcpy( data, (LPCWSTR)op.data, size );
	return true;
}

/*---------------------------------------------------------------------------*/
// RegDeleteTreeW needs _WIN32_WINNT >= 0x0600; this module targets 0x0500,
// so delete the tree manually: subkeys first, then the key itself.
/*---------------------------------------------------------------------------*/
static void SfxRegDeleteTreeRec( HKEY root, LPCWSTR lpwszPath )
{
	HKEY hKey = NULL;
	if( ::RegOpenKeyExW( root, lpwszPath, 0, KEY_READ | KEY_WRITE, &hKey ) != ERROR_SUCCESS )
		return;
	for( ;; )
	{
		WCHAR name[ 512 ];
		DWORD cch = 512;
		if( ::RegEnumKeyExW( hKey, 0, name, &cch, NULL, NULL, NULL, NULL ) != ERROR_SUCCESS )
			break;
		CSfxStringU child = lpwszPath;
		if( child[ child.Len() - 1 ] != L'\\' )
			child += L'\\';
		child += name;
		SfxRegDeleteTreeRec( root, (LPCWSTR)child );
	}
	::RegCloseKey( hKey );
	::RegDeleteKeyW( root, lpwszPath );
}

static LONG SfxRegDeleteTree( HKEY root, LPCWSTR lpwszPath )
{
	HKEY hKey = NULL;
	LONG rc = ::RegOpenKeyExW( root, lpwszPath, 0, KEY_READ, &hKey );
	if( rc != ERROR_SUCCESS )
		return rc;
	::RegCloseKey( hKey );
	SfxRegDeleteTreeRec( root, lpwszPath );
	return ERROR_SUCCESS;
}
static bool SfxRegApplyOp( const SfxRegOp & op, CSfxStringU & error )
{
	HKEY hKey = NULL;
	LONG rc;

	if( op.fDeleteKey != false )
	{
		rc = SfxRegDeleteTree( op.root, (LPCWSTR)op.path );
		if( rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND )
			return true;
		if( rc != ERROR_SUCCESS )
		{
			error = L"RegDeleteTree failed";
			return false;
		}
		return true;
	}

	if( op.fCreate != false )
	{
		rc = ::RegCreateKeyExW( op.root, (LPCWSTR)op.path, 0, NULL, 0,
				KEY_WRITE | op.view, NULL, &hKey, NULL );
		if( rc != ERROR_SUCCESS )
		{
			error = L"RegCreateKeyEx failed";
			return false;
		}
		::RegCloseKey( hKey );
		return true;
	}

	if( op.fDelete != false )
	{
		rc = ::RegOpenKeyExW( op.root, (LPCWSTR)op.path, 0, KEY_SET_VALUE | op.view, &hKey );
		if( rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND )
			return true;
		if( rc != ERROR_SUCCESS )
		{
			error = L"RegOpenKeyEx failed";
			return false;
		}
		rc = ::RegDeleteValueW( hKey, op.valueName.IsEmpty() != false ? NULL : (LPCWSTR)op.valueName );
		::RegCloseKey( hKey );
		if( rc == ERROR_FILE_NOT_FOUND )
			return true;
		if( rc != ERROR_SUCCESS )
		{
			error = L"RegDeleteValue failed";
			return false;
		}
		return true;
	}

	DWORD type = 0;
	BYTE * data = NULL;
	DWORD size = 0;
	if( SfxRegBuildValue( op, type, data, size, error ) == false )
		return false;

	rc = ::RegCreateKeyExW( op.root, (LPCWSTR)op.path, 0, NULL, 0,
			KEY_SET_VALUE | op.view, NULL, &hKey, NULL );
	if( rc != ERROR_SUCCESS )
	{
		delete [] data;
		error = L"RegCreateKeyEx failed";
		return false;
	}
	rc = ::RegSetValueExW( hKey, op.valueName.IsEmpty() != false ? NULL : (LPCWSTR)op.valueName,
			0, type, data, size );
	::RegCloseKey( hKey );
	delete [] data;
	if( rc != ERROR_SUCCESS )
	{
		error = L"RegSetValueEx failed";
		return false;
	}
	return true;
}

/*---------------------------------------------------------------------------*/
// Registry= — write values before the application runs
/*---------------------------------------------------------------------------*/
int SfxRegApplyConfig()
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	int nResult = ERRC_NONE;
	while( (lpwszValue = GetTextConfigValue( CFG_REGISTRY, &nIndex )) != NULL )
	{
		nIndex++;
		if( lpwszValue[0] == L'\0' )
			continue;

		SfxRegOp op;
		CSfxStringU error;
		if( SfxRegParseLine( lpwszValue, op, error ) == false )
		{
			CSfxStringU line = L"[registry] INVALID: ";
			line += error;
			SfxLogAppend( line );
			nResult = ERRC_REGISTRY;
			continue;
		}
		SfxRegExpand( op );
		if( SfxRegApplyOp( op, error ) == false )
		{
			CSfxStringU line = L"[registry] FAILED: ";
			line += error;
			line += L" (";
			line += lpwszValue;
			line += L")";
			SfxLogAppend( line );
			nResult = ERRC_REGISTRY;
			continue;
		}
		SfxLogAppend( L"[registry] ok" );
	}
	return nResult;
}

/*---------------------------------------------------------------------------*/
// Snapshot / restore (RegistryRestore=)
/*---------------------------------------------------------------------------*/
struct SfxRegValueRec
{
	CSfxStringU	name;
	DWORD		type;
	CSfxStringU	hex;
};

struct SfxRegKeyRec
{
	CSfxStringU	path;
	CObjectVector<SfxRegValueRec> values;
};

struct SfxRegSnapshot
{
	HKEY		root;
	DWORD		view;
	CSfxStringU	path;
	CObjectVector<SfxRegKeyRec> keys;
};

static CObjectVector<SfxRegSnapshot> gSnapshots;

// Recursive collector that appends every key of the tree into one list.
/*---------------------------------------------------------------------------*/
static void SfxRegCaptureTree( HKEY root, DWORD view, LPCWSTR lpwszPath,
	CObjectVector<SfxRegKeyRec> & keys, int depth )
{
	if( depth > 32 )
		return;
	HKEY hKey = NULL;
	if( ::RegOpenKeyExW( root, lpwszPath, 0, KEY_READ | view, &hKey ) != ERROR_SUCCESS )
		return;

	SfxRegKeyRec rec;
	rec.path = lpwszPath;

	DWORD nValues = 0;
	::RegQueryInfoKeyW( hKey, NULL, NULL, NULL, NULL, NULL, NULL, &nValues, NULL, NULL, NULL, NULL );
	for( DWORD i = 0; i < nValues; i++ )
	{
		WCHAR name[ 16384 ];
		DWORD cchName = 16384;
		DWORD type = 0;
		DWORD size = 0;
		name[0] = L'\0';
		if( ::RegEnumValueW( hKey, i, name, &cchName, NULL, &type, NULL, &size ) != ERROR_SUCCESS )
			continue;
		BYTE * data = new BYTE[ size + 2 ];
		::ZeroMemory( data, size + 2 );
		DWORD got = size;
		cchName = 16384;
		if( ::RegEnumValueW( hKey, i, name, &cchName, NULL, &type, data, &got ) != ERROR_SUCCESS )
		{
			delete [] data;
			continue;
		}
		SfxRegValueRec v;
		v.name = name;
		v.type = type;
		v.hex = SfxRegHexFromBytes( data, got );
		delete [] data;
		rec.values.Add( v );
	}
	keys.Add( rec );

	DWORD nSubKeys = 0;
	::RegQueryInfoKeyW( hKey, NULL, NULL, NULL, &nSubKeys, NULL, NULL, NULL, NULL, NULL, NULL, NULL );
	for( DWORD i = 0; i < nSubKeys; i++ )
	{
		WCHAR sub[ 16384 ];
		DWORD cchSub = 16384;
		if( ::RegEnumKeyExW( hKey, i, sub, &cchSub, NULL, NULL, NULL, NULL ) != ERROR_SUCCESS )
			continue;
		CSfxStringU childPath = lpwszPath;
		if( childPath.IsEmpty() == false )
			childPath += L'\\';
		childPath += sub;
		SfxRegCaptureTree( root, view, (LPCWSTR)childPath, keys, depth + 1 );
	}
	::RegCloseKey( hKey );
}

static bool SfxRegParseRootPath( LPCWSTR lpwszLine, HKEY & root, CSfxStringU & path, CSfxStringU & error )
{
	CSfxStringU fields[2];
	int n = SfxRegSplit( lpwszLine, fields, 2 );
	if( n < 1 )
	{
		error = L"empty key";
		return false;
	}
	LPCWSTR p = fields[0];
	LPCWSTR sep = NULL;
	for( LPCWSTR s = p; *s != L'\0'; s++ )
		if( *s == L'\\' || *s == L'/' )
		{
			sep = s;
			break;
		}
	if( sep == NULL )
	{
		error = L"root without key path";
		return false;
	}
	CSfxStringU rootName;
	rootName = p;
	rootName.ReleaseBuffer( (int)( sep - p ) );
	CSfxStringU dummy;
	root = SfxRegRootFromName( (LPCWSTR)rootName, dummy );
	path = sep + 1;
	path.Trim();
	if( root == NULL || path.IsEmpty() != false )
	{
		error = L"invalid key path";
		return false;
	}
	ReplaceVariablesEx( path );
	return true;
}

// File helpers are defined below; the crash-safe snapshot needs them earlier
static bool SfxRegWriteFile( LPCWSTR lpwszFile, const CSfxStringA & data );
static bool SfxRegReadFile( LPCWSTR lpwszFile, CSfxStringA & data );

static LPCWSTR SfxRegRootTag( HKEY root )
{
	if( root == HKEY_LOCAL_MACHINE ) return L"HKLM";
	if( root == HKEY_CURRENT_USER ) return L"HKCU";
	if( root == HKEY_CLASSES_ROOT ) return L"HKCR";
	if( root == HKEY_USERS ) return L"HKU";
	return L"HKCC";
}

// Canonical root names for the .reg format (regedit does not accept the short tags)
static LPCWSTR SfxRegRootName( HKEY root )
{
	if( root == HKEY_LOCAL_MACHINE ) return L"HKEY_LOCAL_MACHINE";
	if( root == HKEY_CURRENT_USER ) return L"HKEY_CURRENT_USER";
	if( root == HKEY_CLASSES_ROOT ) return L"HKEY_CLASSES_ROOT";
	if( root == HKEY_USERS ) return L"HKEY_USERS";
	return L"HKEY_CURRENT_CONFIG";
}

// <DataDir>\settings without creating anything
static CSfxStringU SfxRegDataDir()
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
static CSfxStringU SfxRegSettingsDir()
{
	CSfxStringU dir = strDataDir;
	if( dir.IsEmpty() != false )
	{
		dir = extractPath;
		if( dir.IsEmpty() == false )
			dir += L"\\Data";
	}
	if( dir.IsEmpty() != false )
		return dir;
	dir += L"\\settings";
	return dir;
}

// Snapshot kept on disk until the run finishes: survives a crash
static CSfxStringU SfxRegPendingPath()
{
	CSfxStringU dir = SfxRegSettingsDir();
	if( dir.IsEmpty() != false )
		return dir;
	dir += L"\\restore.reg";
	return dir;
}

static void SfxRegDeletePendingSnapshot()
{
	CSfxStringU file = SfxRegPendingPath();
	if( file.IsEmpty() != false )
		return;
	::DeleteFileW( (LPCWSTR)file );
}

// Write gSnapshots to restore.reg when RegistryRestorePersist="1"
static void SfxRegPersistSnapshot()
{
	LPCWSTR lpwszPersist = GetTextConfigValue( CFG_REGISTRYRESTOREPERSIST );
	if( lpwszPersist == NULL || lpwszPersist[0] != L'1' )
		return;
	if( gSnapshots.Size() == 0 || strDataDir.IsEmpty() != false )
		return;
	CSfxStringU file = SfxRegPendingPath();
	if( file.IsEmpty() != false )
		return;
	CSfxStringU dir = SfxRegSettingsDir();
	if( CreateFolderTreeQuiet( (LPCWSTR)dir ) == FALSE )
		return;

	CSfxStringA out;
	out += "# 7zSD restore snapshot"; out += "\r\n";
	for( int i = 0; i < (int)gSnapshots.Size(); i++ )
	{
		SfxRegSnapshot & snap = gSnapshots[i];
		CSfxStringU rline = L"R|";
		rline += SfxRegRootTag( snap.root );
		rline += L'|';
		rline += snap.path;
		out += SfxUnicodeStringToMultiByte( rline, CP_UTF8 );
		out += "\r\n";
		for( int k = 0; k < (int)snap.keys.Size(); k++ )
		{
			SfxRegKeyRec & rec = snap.keys[k];
			CSfxStringU line = L"K|";
			line += SfxRegRootTag( snap.root );
			line += L'|';
			line += rec.path;
			out += SfxUnicodeStringToMultiByte( line, CP_UTF8 );
			out += "\r\n";
			for( int v = 0; v < (int)rec.values.Size(); v++ )
			{
				SfxRegValueRec & val = rec.values[v];
				WCHAR wszType[ 16 ];
				wsprintfW( wszType, L"%u", val.type );
				CSfxStringU vline = L"V|";
				vline += val.name;
				vline += L'|';
				vline += wszType;
				vline += L'|';
				vline += val.hex;
				out += SfxUnicodeStringToMultiByte( vline, CP_UTF8 );
				out += "\r\n";
			}
		}
	}
	if( SfxRegWriteFile( (LPCWSTR)file, out ) != false )
		SfxLogAppend( L"[registry-restore] crash snapshot saved" );
}

// Compare two "root\path" config keys: same hive and same path, case-insensitive
static bool SfxRegSameKey( LPCWSTR lpwszA, LPCWSTR lpwszB )
{
	HKEY rootA = NULL, rootB = NULL;
	CSfxStringU pathA, pathB, error;
	if( SfxRegParseRootPath( lpwszA, rootA, pathA, error ) == false )
		return false;
	if( SfxRegParseRootPath( lpwszB, rootB, pathB, error ) == false )
		return false;
	return rootA == rootB && lstrcmpiW( (LPCWSTR)pathA, (LPCWSTR)pathB ) == 0;
}

static bool SfxRegListContains( LPCWSTR id, LPCWSTR lpwszKey )
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	while( ( lpwszValue = GetTextConfigValue( id, &nIndex ) ) != NULL )
	{
		nIndex++;
		if( lpwszValue[0] != L'\0' && SfxRegSameKey( lpwszValue, lpwszKey ) != false )
			return true;
	}
	return false;
}

/*---------------------------------------------------------------------------*/
// PortableApp="Vendor\App": one line instead of Portable= + DataDir= +
// RegistrySave= + RegistryRestore=. Derives HKCU\Software\Vendor\App.
/*---------------------------------------------------------------------------*/
bool SfxPortableAppApply()
{
	LPCWSTR lpwszValue = GetTextConfigValue( CFG_PORTABLEAPP );
	if( lpwszValue == NULL || lpwszValue[0] == L'\0' )
		return false;
	CSfxStringU strApp = lpwszValue;
	strApp.Trim();
	if( strApp.IsEmpty() != false )
		return false;

	// accept both "Vendor\App" and "HKCU\Software\Vendor\App"
	CSfxStringU strHead = strApp.Left( 5 );
	if( lstrcmpiW( (LPCWSTR)strHead, L"HKCU\\" ) == 0 )
	{
		unsigned nRest = strApp.Len() - 5;
		strApp = strApp.Mid( 5, nRest );
		strHead = strApp.Left( 9 );
		if( lstrcmpiW( (LPCWSTR)strHead, L"Software\\" ) == 0 )
		{
			nRest = strApp.Len() - 9;
			strApp = strApp.Mid( 9, nRest );
		}
	}
	if( strApp.IsEmpty() != false )
		return false;

	strPortableAppRoot = L"HKCU\\Software\\";
	strPortableAppRoot += strApp;

	if( nPortableMode == 0 )
		nPortableMode = 1;

	CSfxStringU line = L"[portable-app] root: ";
	line += strPortableAppRoot;
	SfxLogAppend( line );
	return true;
}

/*---------------------------------------------------------------------------*/
// PortableProfile="1": keep %APPDATA% and %LOCALAPPDATA% inside DataDir so the
// application does not write into the real user profile. PortableApp= implies
// it unless PortableProfile="0" says otherwise.
/*---------------------------------------------------------------------------*/
bool SfxPortableProfileApply()
{
	if( strDataDir.IsEmpty() != false )
		return false;
	LPCWSTR lpwszValue = GetTextConfigValue( CFG_PORTABLEPROFILE );
	bool fEnabled;
	if( lpwszValue != NULL && lpwszValue[0] == L'0' )
		fEnabled = false;
	else if( lpwszValue != NULL && lpwszValue[0] == L'1' )
		fEnabled = true;
	else
		fEnabled = ( strPortableAppRoot.IsEmpty() == false );
	if( fEnabled == false )
		return false;

	CSfxStringU roaming = strDataDir;
	roaming += L"\\Profile\\AppData\\Roaming";
	CSfxStringU local = strDataDir;
	local += L"\\Profile\\AppData\\Local";
	if( CreateFolderTreeQuiet( (LPCWSTR)roaming ) == FALSE ||
			CreateFolderTreeQuiet( (LPCWSTR)local ) == FALSE )
	{
		SfxLogAppend( L"[profile] cannot create the profile folders" );
		return false;
	}

	SfxAddEnvironmentVar( L"APPDATA", (LPCWSTR)roaming );
	SfxAddEnvironmentVar( L"LOCALAPPDATA", (LPCWSTR)local );

	CSfxStringU line = L"[profile] APPDATA -> ";
	line += roaming;
	SfxLogAppend( line );
	line = L"[profile] LOCALAPPDATA -> ";
	line += local;
	SfxLogAppend( line );
	return true;
}

/*---------------------------------------------------------------------------*/
// RegistryRestore= : capture keys before the run
/*---------------------------------------------------------------------------*/
int SfxRegSnapshotConfig()
{
	gSnapshots.Clear();
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	while( (lpwszValue = GetTextConfigValue( CFG_REGISTRYRESTORE, &nIndex )) != NULL )
	{
		nIndex++;
		if( lpwszValue[0] == L'\0' )
			continue;
		HKEY root = NULL;
		CSfxStringU path;
		CSfxStringU error;
		if( SfxRegParseRootPath( lpwszValue, root, path, error ) == false )
		{
			CSfxStringU line = L"[registry-restore] INVALID: ";
			line += error;
			SfxLogAppend( line );
			continue;
		}
		SfxRegSnapshot snap;
		snap.root = root;
		snap.view = 0;
		snap.path = path;
		SfxRegCaptureTree( root, 0, (LPCWSTR)path, snap.keys, 0 );
		gSnapshots.Add( snap );

		WCHAR wszNum[64];
		wsprintfW( wszNum, L"[registry-restore] captured %d keys", (int)snap.keys.Size() );
		SfxLogAppend( wszNum );
		(void)wszNum;
	}

	// PortableApp= : the derived root is always part of the snapshot
	if( strPortableAppRoot.IsEmpty() == false &&
			SfxRegListContains( CFG_REGISTRYRESTORE, (LPCWSTR)strPortableAppRoot ) == false )
	{
		HKEY root = NULL;
		CSfxStringU path;
		CSfxStringU error;
		if( SfxRegParseRootPath( (LPCWSTR)strPortableAppRoot, root, path, error ) != false )
		{
			SfxRegSnapshot snap;
			snap.root = root;
			snap.view = 0;
			snap.path = path;
			SfxRegCaptureTree( root, 0, (LPCWSTR)path, snap.keys, 0 );
			gSnapshots.Add( snap );
			WCHAR wszNum[64];
			wsprintfW( wszNum, L"[registry-restore] captured %d keys (PortableApp)", (int)snap.keys.Size() );
			SfxLogAppend( wszNum );
		}
	}
	SfxRegPersistSnapshot();
	return ERRC_NONE;
}

static bool SfxRegWriteValueRec( HKEY hKey, const SfxRegValueRec & v, CSfxStringU & error )
{
	BYTE * data = NULL;
	DWORD size = 0;
	if( v.hex.IsEmpty() == false )
	{
		if( SfxRegBytesFromHex( (LPCWSTR)v.hex, error, &data, &size ) == false )
			return false;
	}
	if( ::RegSetValueExW( hKey, v.name.IsEmpty() != false ? NULL : (LPCWSTR)v.name,
			0, v.type, data, size ) != ERROR_SUCCESS )
	{
		delete [] data;
		error = L"RegSetValueEx failed";
		return false;
	}
	delete [] data;
	return true;
}

// Strip CR/LF as well as spaces: Trim() alone leaves the CR of CRLF files
static void SfxRegTrimText( CSfxStringU & s )
{
	int n = (int)s.Len();
	while( n > 0 )
	{
		WCHAR c = s[ n - 1 ];
		if( c == L'\r' || c == L'\n' || c == L' ' || c == L'\t' )
			n--;
		else
			break;
	}
	if( n != (int)s.Len() )
		s.ReleaseBuffer( n );
	int start = 0;
	while( start < n && ( s[start] == L' ' || s[start] == L'\t' ) )
		start++;
	if( start > 0 && start < n )
		s = s.Mid( (unsigned)start, (unsigned)( n - start ) );
}

// Apply K|/V| records from a text file. With fDeleteFirst every R| root is
// deleted before its keys are recreated: that is a full snapshot restore.
static bool SfxRegApplyRegText( const CSfxStringU & text, bool fDeleteFirst )
{
	HKEY root = NULL;
	HKEY hKey = NULL;
	int nStart = 0;
	for( int i = 0; i <= text.Len(); i++ )
	{
		if( i < text.Len() && text[i] != L'\n' )
			continue;
		CSfxStringU line = text.Mid( nStart, i - nStart );
		nStart = i + 1;
		line.Trim();
		if( line.IsEmpty() != false || line[0] == L'#' )
			continue;

		SfxRegTrimText( line );
		CSfxStringU fields[4];
		int n = SfxRegSplitBy( (LPCWSTR)line, L'|', fields, 4 );
		if( n < 2 )
			continue;

		if( lstrcmpW( (LPCWSTR)fields[0], L"R" ) == 0 && n >= 3 )
		{
			if( fDeleteFirst != false )
			{
				CSfxStringU dummy;
				HKEY delRoot = SfxRegRootFromName( (LPCWSTR)fields[1], dummy );
				if( delRoot != NULL )
					SfxRegDeleteTree( delRoot, (LPCWSTR)fields[2] );
			}
			continue;
		}
		if( lstrcmpW( (LPCWSTR)fields[0], L"K" ) == 0 && n >= 3 )
		{
			CSfxStringU dummy;
			root = SfxRegRootFromName( (LPCWSTR)fields[1], dummy );
			if( root == NULL )
				continue;
			if( hKey != NULL ) ::RegCloseKey( hKey );
			hKey = NULL;
			::RegCreateKeyExW( root, (LPCWSTR)fields[2], 0, NULL, 0,
					KEY_WRITE, NULL, &hKey, NULL );
		}
		else if( lstrcmpW( (LPCWSTR)fields[0], L"V" ) == 0 && n >= 3 && hKey != NULL )
		{
			SfxRegValueRec v;
			v.name = fields[1];
			v.type = (DWORD)_wtoi( (LPCWSTR)fields[2] );
			if( n > 3 )
				v.hex = fields[3];
			CSfxStringU error;
			SfxRegWriteValueRec( hKey, v, error );
		}
	}
	if( hKey != NULL )
		::RegCloseKey( hKey );
	return true;
}

// A restore.reg left by a crashed run: put the captured keys back
int SfxRegRestorePending()
{
	CSfxStringU file = SfxRegPendingPath();
	if( file.IsEmpty() != false || ::GetFileAttributesW( (LPCWSTR)file ) == (DWORD)-1 )
		return ERRC_NONE;
	CSfxStringA data;
	if( SfxRegReadFile( (LPCWSTR)file, data ) == false )
		return ERRC_NONE;
	CSfxStringU text = SfxMultiByteToUnicodeString( data, CP_UTF8 );
	SfxRegApplyRegText( text, true );
	::DeleteFileW( (LPCWSTR)file );
	SfxLogAppend( L"[registry-restore] recovered a snapshot of a crashed run" );
	return ERRC_NONE;
}

static bool SfxRegRestoreScopeValues()
{
	LPCWSTR lpwszValue = GetTextConfigValue( CFG_REGISTRYRESTORESCOPE );
	return lpwszValue != NULL && lstrcmpiW( lpwszValue, L"values" ) == 0;
}

// Restore only the values captured in the snapshot; keep foreign subkeys.
static void SfxRegRestoreValuesOnly( const SfxRegSnapshot & snap )
{
	for( int k = 0; k < (int)snap.keys.Size(); k++ )
	{
		const SfxRegKeyRec & rec = snap.keys[ k ];
		HKEY hKey = NULL;
		if( ::RegCreateKeyExW( snap.root, (LPCWSTR)rec.path, 0, NULL, 0,
				KEY_READ | KEY_WRITE, NULL, &hKey, NULL ) != ERROR_SUCCESS )
			continue;

		CObjectVector<CSfxStringU> names;
		DWORD dwIndex = 0;
		for( ;; )
		{
			WCHAR name[ 4096 ];
			DWORD cch = 4096;
			if( ::RegEnumValueW( hKey, dwIndex, name, &cch, NULL, NULL, NULL, NULL ) != ERROR_SUCCESS )
				break;
			CSfxStringU item = name;
			names.Add( item );
			dwIndex++;
		}
		for( int i = 0; i < (int)names.Size(); i++ )
		{
			bool known = false;
			for( int v = 0; v < (int)rec.values.Size(); v++ )
			{
				if( lstrcmpW( (LPCWSTR)rec.values[ v ].name, (LPCWSTR)names[ i ] ) == 0 )
				{
					known = true;
					break;
				}
			}
			if( known == false )
				::RegDeleteValueW( hKey, names[ i ].IsEmpty() != false ? NULL : (LPCWSTR)names[ i ] );
		}
		CSfxStringU error;
		for( int v = 0; v < (int)rec.values.Size(); v++ )
			SfxRegWriteValueRec( hKey, rec.values[ v ], error );
		::RegCloseKey( hKey );
	}
}
int SfxRegRestoreConfig()
{
	for( int i = 0; i < (int)gSnapshots.Size(); i++ )
	{
		SfxRegSnapshot & snap = gSnapshots[i];
				if( SfxRegRestoreScopeValues() != false )
		{
			SfxRegRestoreValuesOnly( snap );
			SfxLogAppend( L"[registry-restore] restored values" );
			continue;
		}
SfxRegDeleteTree( snap.root, (LPCWSTR)snap.path );
		for( int k = 0; k < (int)snap.keys.Size(); k++ )
		{
			SfxRegKeyRec & rec = snap.keys[k];
			HKEY hKey = NULL;
			if( ::RegCreateKeyExW( snap.root, (LPCWSTR)rec.path, 0, NULL, 0,
					KEY_WRITE, NULL, &hKey, NULL ) != ERROR_SUCCESS )
				continue;
			CSfxStringU error;
			for( int v = 0; v < (int)rec.values.Size(); v++ )
				SfxRegWriteValueRec( hKey, rec.values[v], error );
			::RegCloseKey( hKey );
		}
		SfxLogAppend( L"[registry-restore] restored" );
	}
	gSnapshots.Clear();
	SfxRegDeletePendingSnapshot();
	return ERRC_NONE;
}

/*---------------------------------------------------------------------------*/
// RegistryCleanup= : delete keys/values after the run
/*---------------------------------------------------------------------------*/
int SfxRegCleanupConfig()
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	int nResult = ERRC_NONE;
	while( (lpwszValue = GetTextConfigValue( CFG_REGISTRYCLEANUP, &nIndex )) != NULL )
	{
		nIndex++;
		if( lpwszValue[0] == L'\0' )
			continue;

		// ';'-separated list, each item is "root\path" or "root\path,value"
		CSfxStringU list = lpwszValue;
		int nStart = 0;
		for( int i = 0; i <= list.Len(); i++ )
		{
			if( i < list.Len() && list[i] != L';' )
				continue;
			CSfxStringU item;
			item = list.Mid( nStart, i - nStart );
			nStart = i + 1;
			item.Trim();
			if( item.IsEmpty() != false )
				continue;

			CSfxStringU fields[2];
			int n = SfxRegSplit( (LPCWSTR)item, fields, 2 );
			HKEY root = NULL;
			CSfxStringU path;
			CSfxStringU error;
			if( SfxRegParseRootPath( (LPCWSTR)fields[0], root, path, error ) == false )
			{
				CSfxStringU line = L"[registry-cleanup] INVALID: ";
				line += error;
				SfxLogAppend( line );
				nResult = ERRC_REGISTRY;
				continue;
			}
			if( n > 1 && fields[1].IsEmpty() == false )
			{
				HKEY hKey = NULL;
				if( ::RegOpenKeyExW( root, (LPCWSTR)path, 0, KEY_SET_VALUE, &hKey ) == ERROR_SUCCESS )
				{
					::RegDeleteValueW( hKey, (LPCWSTR)fields[1] );
					::RegCloseKey( hKey );
				}
			}
			else
				SfxRegDeleteTree( root, (LPCWSTR)path );
		}
		SfxLogAppend( L"[registry-cleanup] done" );
	}
	return nResult;
}

/*---------------------------------------------------------------------------*/
// File helpers for RegistrySave / RegistrySave load
/*---------------------------------------------------------------------------*/
static bool SfxRegWriteFile( LPCWSTR lpwszFile, const CSfxStringA & data )
{
	HANDLE hFile = ::CreateFileW( lpwszFile, GENERIC_WRITE, 0, NULL,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( hFile == INVALID_HANDLE_VALUE )
		return false;
	DWORD written = 0;
	bool ok = ( ::WriteFile( hFile, (LPCSTR)data, (DWORD)data.Len(), &written, NULL ) != FALSE );
	::CloseHandle( hFile );
	return ok;
}

static bool SfxRegReadFile( LPCWSTR lpwszFile, CSfxStringA & data )
{
	HANDLE hFile = ::CreateFileW( lpwszFile, GENERIC_READ, FILE_SHARE_READ, NULL,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if( hFile == INVALID_HANDLE_VALUE )
		return false;
	DWORD size = ::GetFileSize( hFile, NULL );
	if( size == INVALID_FILE_SIZE || size == 0 )
	{
		::CloseHandle( hFile );
		return false;
	}
	char * buf = new char[ size + 1 ];
	DWORD got = 0;
	bool ok = ( ::ReadFile( hFile, buf, size, &got, NULL ) != FALSE );
	::CloseHandle( hFile );
	if( ok != false )
	{
		buf[got] = '\0';
		data = buf;
	}
	delete [] buf;
	return ok;
}

static CSfxStringU SfxRegSavePath()
{
	CSfxStringU dir = strDataDir;
	if( dir.IsEmpty() != false )
	{
		dir = extractPath;
		if( dir.IsEmpty() == false )
			dir += L"\\Data";
	}
	if( dir.IsEmpty() != false )
		return dir;

	dir += L"\\settings";
	if( CreateFolderTreeQuiet( (LPCWSTR)dir ) == FALSE )
	{
		CSfxStringU line = L"[registry-save] DataDir is not writable: ";
		line += dir;
		SfxLogAppend( line );
		return CSfxStringU();
	}
	dir += L"\\portable.reg";
	return dir;
}

/*---------------------------------------------------------------------------*/
// RegistrySave= : persist keys next to the package
/*---------------------------------------------------------------------------*/
int SfxRegSaveConfig()
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	CSfxStringA out;
	// header
	out += "# 7zSD portable registry snapshot"; out += "\r\n";

	bool fAny = false;
	while( (lpwszValue = GetTextConfigValue( CFG_REGISTRYSAVE, &nIndex )) != NULL )
	{
		nIndex++;
		if( lpwszValue[0] == L'\0' )
			continue;
		HKEY root = NULL;
		CSfxStringU path;
		CSfxStringU error;
		if( SfxRegParseRootPath( lpwszValue, root, path, error ) == false )
			continue;

		CObjectVector<SfxRegKeyRec> keys;
		SfxRegCaptureTree( root, 0, (LPCWSTR)path, keys, 0 );
		for( int k = 0; k < (int)keys.Size(); k++ )
		{
			SfxRegKeyRec & rec = keys[k];
			CSfxStringU line = L"K|";
			line += ( root == HKEY_LOCAL_MACHINE ) ? L"HKLM" :
					( root == HKEY_CURRENT_USER ) ? L"HKCU" :
					( root == HKEY_CLASSES_ROOT ) ? L"HKCR" :
					( root == HKEY_USERS ) ? L"HKU" : L"HKCC";
			line += L'|';
			line += rec.path;
			out += SfxUnicodeStringToMultiByte( line, CP_UTF8 );
			out += "\r\n";
			for( int v = 0; v < (int)rec.values.Size(); v++ )
			{
				SfxRegValueRec & val = rec.values[v];
				WCHAR wszType[ 16 ];
				wsprintfW( wszType, L"%u", val.type );
				CSfxStringU vline = L"V|";
				vline += val.name;
				vline += L'|';
				vline += wszType;
				vline += L'|';
				vline += val.hex;
				out += SfxUnicodeStringToMultiByte( vline, CP_UTF8 );
				out += "\r\n";
			}
			fAny = true;
		}
	}
	// PortableApp= : keep the derived root in portable.reg as well
	if( strPortableAppRoot.IsEmpty() == false &&
			SfxRegListContains( CFG_REGISTRYSAVE, (LPCWSTR)strPortableAppRoot ) == false )
	{
		HKEY root = NULL;
		CSfxStringU path;
		CSfxStringU error;
		if( SfxRegParseRootPath( (LPCWSTR)strPortableAppRoot, root, path, error ) != false )
		{
			CObjectVector<SfxRegKeyRec> keys;
			SfxRegCaptureTree( root, 0, (LPCWSTR)path, keys, 0 );
			for( int k = 0; k < (int)keys.Size(); k++ )
			{
				SfxRegKeyRec & rec = keys[k];
				CSfxStringU line = L"K|";
				line += ( root == HKEY_LOCAL_MACHINE ) ? L"HKLM" :
						( root == HKEY_CURRENT_USER ) ? L"HKCU" :
						( root == HKEY_CLASSES_ROOT ) ? L"HKCR" :
						( root == HKEY_USERS ) ? L"HKU" : L"HKCC";
				line += L'|';
				line += rec.path;
				out += SfxUnicodeStringToMultiByte( line, CP_UTF8 );
				out += "\r\n";
				for( int v = 0; v < (int)rec.values.Size(); v++ )
				{
					SfxRegValueRec & val = rec.values[v];
					WCHAR wszType[ 16 ];
					wsprintfW( wszType, L"%u", val.type );
					CSfxStringU vline = L"V|";
					vline += val.name;
					vline += L'|';
					vline += wszType;
					vline += L'|';
					vline += val.hex;
					out += SfxUnicodeStringToMultiByte( vline, CP_UTF8 );
					out += "\r\n";
				}
				fAny = true;
			}
		}
	}
	if( fAny == false )
		return ERRC_NONE;

	CSfxStringU file = SfxRegSavePath();
	if( file.IsEmpty() != false )
		return ERRC_NONE;
	if( SfxRegWriteFile( (LPCWSTR)file, out ) == false )
	{
		SfxLogAppend( L"[registry-save] FAILED" );
		return ERRC_REGISTRY;
	}
	SfxLogAppend( L"[registry-save] saved" );
	return ERRC_NONE;
}

/*---------------------------------------------------------------------------*/
// Load saved keys before the run
/*---------------------------------------------------------------------------*/
static bool SfxRegApplyMissingMode( const CSfxStringU & text )
{
	LPCWSTR lpwszMode = GetTextConfigValue( CFG_REGISTRYAPPLY );
	if( lpwszMode == NULL || lstrcmpiW( lpwszMode, L"missing" ) != 0 )
		return false;
	int nStart = 0;
	for( int i = 0; i <= (int)text.Len(); i++ )
	{
		if( i < (int)text.Len() && text[ i ] != L'\n' )
			continue;
		CSfxStringU line = text.Mid( (unsigned)nStart, (unsigned)( i - nStart ) );
		nStart = i + 1;
		SfxRegTrimText( line );
		if( line.IsEmpty() != false || line[ 0 ] == L'#' )
			continue;
		if( line.Len() < 2 || line[ 0 ] != L'K' || line[ 1 ] != L'|' )
			continue;
		CSfxStringU fields[ 4 ];
		int n = SfxRegSplitBy( (LPCWSTR)line, L'|', fields, 4 );
		if( n < 3 )
			return false;
		CSfxStringU dummy;
		HKEY root = SfxRegRootFromName( (LPCWSTR)fields[ 1 ], dummy );
		if( root == NULL )
			return false;
		HKEY hKey = NULL;
		bool exists = ::RegOpenKeyExW( root, (LPCWSTR)fields[ 2 ], 0, KEY_READ, &hKey ) == ERROR_SUCCESS;
		if( hKey != NULL )
			::RegCloseKey( hKey );
		return exists;
	}
	return false;
}
int SfxRegLoadConfig()
{
	// only with an explicit DataDir= / RegistrySave= : never touch the end-user profile
	if( GetTextConfigValue( CFG_REGISTRYSAVE ) == NULL && strDataDir.IsEmpty() != false )
		return ERRC_NONE;
	CSfxStringU file = SfxRegSavePath();
	if( file.IsEmpty() != false || ::GetFileAttributesW( (LPCWSTR)file ) == (DWORD)-1 )
		return ERRC_NONE;

	CSfxStringA data;
	if( SfxRegReadFile( (LPCWSTR)file, data ) == false )
		return ERRC_NONE;

	CSfxStringU text = SfxMultiByteToUnicodeString( data, CP_UTF8 );
		if( SfxRegApplyMissingMode( text ) != false )
	{
		SfxLogAppend( L"[registry-load] skipped: the key already exists" );
		return ERRC_NONE;
	}
	SfxRegApplyRegText( text, false );
	SfxLogAppend( L"[registry-load] applied" );
	return ERRC_NONE;
}

/*---------------------------------------------------------------------------*/
// -RegistryRemove : delete the listed keys, optionally the extracted files
/*---------------------------------------------------------------------------*/
int SfxDoRegistryRemove( LPCWSTR lpwszOverrideList )
{
	CSfxStringU list = lpwszOverrideList;
	if( list.IsEmpty() != false )
		list = GetTextConfigValue( CFG_REGISTRYCLEANUP );
	if( list.IsEmpty() != false )
	{
		SfxLogAppend( L"[registry-remove] nothing configured" );
		return ERRC_REGISTRY;
	}

	int nDeleted = 0, nMissing = 0, nFailed = 0;
	int nStart = 0;
	for( int i = 0; i <= list.Len(); i++ )
	{
		if( i < list.Len() && list[i] != L';' && list[i] != L'|' )
			continue;
		CSfxStringU item = list.Mid( nStart, i - nStart );
		nStart = i + 1;
		item.Trim();
		if( item.IsEmpty() != false )
			continue;

		HKEY root = NULL;
		CSfxStringU path;
		CSfxStringU error;
		if( SfxRegParseRootPath( (LPCWSTR)item, root, path, error ) == false )
		{
			nFailed++;
			continue;
		}
		LONG rc = SfxRegDeleteTree( root, (LPCWSTR)path );
		if( rc == ERROR_SUCCESS ) nDeleted++;
		else if( rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND ) nMissing++;
		else nFailed++;

		CSfxStringU line = L"[registry-remove] ";
		line += item;
		line += ( rc == ERROR_SUCCESS ) ? L": deleted" :
				( rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND ) ? L": not found" :
				L": FAILED";
		SfxLogAppend( line );
	}

	WCHAR wszSummary[128];
	wsprintfW( wszSummary, L"[registry-remove] deleted=%d missing=%d failed=%d",
			nDeleted, nMissing, nFailed );
	SfxLogAppend( wszSummary );

	if( nFailed > 0 )
		return ERRC_REGISTRY;
	return ERRC_NONE;
}

/*---------------------------------------------------------------------------*/
// DataDir= : copy the portable settings folder into the extraction tree
/*    and, with fSaveBack, copy the changes back after the run.
/*---------------------------------------------------------------------------*/
static bool SfxCopyTree( LPCWSTR lpwszSrc, LPCWSTR lpwszDst )
{
	CreateFolderTreeQuiet( lpwszDst );
	CSfxStringU mask = lpwszSrc;
	mask += L"\\*";
	WIN32_FIND_DATAW fd;
	HANDLE hFind = ::FindFirstFileW( mask, &fd );
	if( hFind == INVALID_HANDLE_VALUE )
		return false;
	bool ok = true;
	do
	{
		if( lstrcmpW( fd.cFileName, L"." ) == 0 || lstrcmpW( fd.cFileName, L".." ) == 0 )
			continue;
		CSfxStringU src = lpwszSrc; src += L'\\'; src += fd.cFileName;
		CSfxStringU dst = lpwszDst; dst += L'\\'; dst += fd.cFileName;
		if( (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 )
		{
			if( SfxCopyTree( (LPCWSTR)src, (LPCWSTR)dst ) == false )
				ok = false;
			continue;
		}
		if( ::CopyFileW( (LPCWSTR)src, (LPCWSTR)dst, FALSE ) == FALSE )
			ok = false;
	}
	while( ::FindNextFileW( hFind, &fd ) != FALSE );
	::FindClose( hFind );
	return ok;
}

/*---------------------------------------------------------------------------*/
// PortableExclude="mask[;mask]" : names or relative paths not saved back
/*---------------------------------------------------------------------------*/
static bool SfxMaskMatch( LPCWSTR lpwszMask, LPCWSTR lpwszText )
{
	LPCWSTR m = lpwszMask;
	LPCWSTR t = lpwszText;
	LPCWSTR star = NULL;
	LPCWSTR tStar = NULL;
	while( *t != L'\0' )
	{
		if( *m == L'?' || ( *m != L'\0' && towlower( *m ) == towlower( *t ) ) )
		{
			m++;
			t++;
		}
		else if( *m == L'*' )
		{
			star = m++;
			tStar = t;
		}
		else if( star != NULL )
		{
			m = star + 1;
			t = ++tStar;
		}
		else
			return false;
	}
	while( *m == L'*' )
		m++;
	return *m == L'\0';
}

static bool SfxPortableExcluded( LPCWSTR lpwszName, LPCWSTR lpwszRel )
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	while( ( lpwszValue = GetTextConfigValue( CFG_PORTABLEEXCLUDE, &nIndex ) ) != NULL )
	{
		nIndex++;
		CSfxStringU list = lpwszValue;
		int nStart = 0;
		for( int i = 0; i <= (int)list.Len(); i++ )
		{
			if( i < (int)list.Len() && list[i] != L';' )
				continue;
			CSfxStringU item = list.Mid( (unsigned)nStart, (unsigned)( i - nStart ) );
			nStart = i + 1;
			SfxRegTrimText( item );
			if( item.IsEmpty() != false )
				continue;
			if( SfxMaskMatch( (LPCWSTR)item, lpwszName ) != false )
				return true;
			if( lpwszRel != NULL && lpwszRel[0] != L'\0' &&
					SfxMaskMatch( (LPCWSTR)item, lpwszRel ) != false )
				return true;
		}
	}
	return false;
}

/*---------------------------------------------------------------------------*/
// Save the working copies of the DataDir files back next to the package.
/*---------------------------------------------------------------------------*/
static bool SfxCopyBackDir( LPCWSTR lpwszDataDir, LPCWSTR lpwszWorkDir, LPCWSTR lpwszRel )
{
	CSfxStringU mask = lpwszDataDir;
	mask += L"\\*";
	WIN32_FIND_DATAW fd;
	HANDLE hFind = ::FindFirstFileW( mask, &fd );
	if( hFind == INVALID_HANDLE_VALUE )
		return false;
	bool ok = true;
	do
	{
		if( lstrcmpW( fd.cFileName, L"." ) == 0 || lstrcmpW( fd.cFileName, L".." ) == 0 )
			continue;
		CSfxStringU rel = ( lpwszRel != NULL && lpwszRel[0] != L'\0' ) ? lpwszRel : L"";
		if( rel.IsEmpty() == false )
			rel += L'\\';
		rel += fd.cFileName;
		if( SfxPortableExcluded( fd.cFileName, (LPCWSTR)rel ) != false )
			continue;
		CSfxStringU dataItem = lpwszDataDir;
		dataItem += L'\\';
		dataItem += fd.cFileName;
		CSfxStringU workItem = lpwszWorkDir;
		workItem += L'\\';
		workItem += fd.cFileName;
		if( (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 )
		{
			SfxCopyBackDir( (LPCWSTR)dataItem, (LPCWSTR)workItem, (LPCWSTR)rel );
			continue;
		}
		if( ::GetFileAttributesW( (LPCWSTR)workItem ) == (DWORD)-1 )
			continue;
		if( ::CopyFileW( (LPCWSTR)workItem, (LPCWSTR)dataItem, FALSE ) == FALSE )
			ok = false;
	}
	while( ::FindNextFileW( hFind, &fd ) != FALSE );
	::FindClose( hFind );
	return ok;
}
int SfxPortableDataOverlay( bool fSaveBack )
{
	if( strDataDir.IsEmpty() != false || extractPath.IsEmpty() != false )
		return ERRC_NONE;
	if( ::GetFileAttributesW( (LPCWSTR)strDataDir ) == (DWORD)-1 )
		return ERRC_NONE;

	if( fSaveBack == false )
	{
		if( SfxCopyTree( (LPCWSTR)strDataDir, (LPCWSTR)extractPath ) != false )
			SfxLogAppend( L"[data] overlaid" );
		return ERRC_NONE;
	}

	// copy the changed files back: only the entries that live in DataDir
	if( SfxCopyBackDir( (LPCWSTR)strDataDir, (LPCWSTR)extractPath, L"" ) != false )
		SfxLogAppend( L"[data] saved back" );
	return ERRC_NONE;
}

/*---------------------------------------------------------------------------*/
// Validate or create DataDir. Never shows a dialog: on an unusable folder the
// module either falls back to %LOCALAPPDATA% / %TEMP% (PortableFallback=) or
// disables the portable storage and keeps going.
/*---------------------------------------------------------------------------*/
// -PortableReset : drop portable.reg, the crash snapshot and the registry root
int SfxDoPortableReset()
{
	CSfxStringU dir = SfxRegSettingsDir();
	if( dir.IsEmpty() == false )
	{
		CSfxStringU reg = dir;
		reg += L"\\portable.reg";
		if( ::DeleteFileW( (LPCWSTR)reg ) != FALSE )
			SfxLogAppend( L"[portable-reset] removed portable.reg" );
		CSfxStringU snap = dir;
		snap += L"\\restore.reg";
		if( ::DeleteFileW( (LPCWSTR)snap ) != FALSE )
			SfxLogAppend( L"[portable-reset] removed restore.reg" );
	}

	if( strPortableAppRoot.IsEmpty() == false &&
			SfxRegListContains( CFG_REGISTRYCLEANUP, (LPCWSTR)strPortableAppRoot ) == false )
	{
		HKEY root = NULL;
		CSfxStringU path;
		CSfxStringU error;
		if( SfxRegParseRootPath( (LPCWSTR)strPortableAppRoot, root, path, error ) != false )
		{
			SfxRegDeleteTree( root, (LPCWSTR)path );
			SfxLogAppend( L"[portable-reset] registry root removed" );
		}
	}

	SfxRegCleanupConfig();
	SfxLogAppend( L"[portable-reset] done" );
	return ERRC_NONE;
}

bool SfxPortablePrepareDataDir()
{
	if( strDataDir.IsEmpty() != false )
		return false;

	DWORD dwAttr = ::GetFileAttributesW( (LPCWSTR)strDataDir );
	if( dwAttr != (DWORD)-1 )
	{
		if( (dwAttr & FILE_ATTRIBUTE_DIRECTORY) != 0 )
			return true;
	}
	else if( ( GetTextConfigValue( CFG_REGISTRYSAVE ) != NULL ||
				GetTextConfigValue( CFG_REGISTRYDELTA ) != NULL ||
				GetTextConfigValue( CFG_PATHRESTORE ) != NULL ||
				strPortableAppRoot.IsEmpty() == false ||
				nPortableMode != 0 ) &&
			CreateFolderTreeQuiet( (LPCWSTR)strDataDir ) != FALSE )
	{
		SfxLogAppend( L"[data] DataDir created" );
		return true;
	}

	CSfxStringU strWarn = L"[data] DataDir is not usable: ";
	strWarn += strDataDir;
	SfxLogAppend( strWarn );

	LPCWSTR lpwszFallback = GetTextConfigValue( CFG_PORTABLEFALLBACK );
	LPCWSTR lpwszLiveMode = GetTextConfigValue( CFG_LIVEMODE );
	if( ( lpwszFallback == NULL || lpwszFallback[0] == L'\0' ) &&
			lpwszLiveMode != NULL && lpwszLiveMode[0] == L'1' )
		lpwszFallback = L"local";
	if( lpwszFallback == NULL || lpwszFallback[0] == L'\0' ||
			lstrcmpiW( lpwszFallback, L"none" ) == 0 )
	{
		strDataDir.Empty();
		SfxLogAppend( L"[data] persistence disabled" );
		return false;
	}

	CSfxStringU strRoot = ( lstrcmpiW( lpwszFallback, L"local" ) == 0 ) ?
		CSfxStringU( L"%LOCALAPPDATA%\\SfxPortable" ) :
		CSfxStringU( L"%TEMP%\\SfxPortable" );
	ReplaceVariablesEx( strRoot );
	if( strRoot.IsEmpty() != false )
	{
		strDataDir.Empty();
		SfxLogAppend( L"[data] persistence disabled" );
		return false;
	}

	// <root>\<module name without extension>\Data
	CSfxStringU strName = strModulePathName;
	int nPos = strName.ReverseFind( L'\\' );
	if( nPos >= 0 )
	{
		unsigned nRest = strName.Len() - (unsigned)( nPos + 1 );
		strName = strName.Mid( (unsigned)( nPos + 1 ), nRest );
	}
	nPos = strName.ReverseFind( L'.' );
	if( nPos > 0 )
		strName = strName.Left( nPos );
	if( strName.IsEmpty() != false )
		strName = L"SfxPackage";

	CSfxStringU strBase = strRoot;
	strBase += L"\\";
	strBase += strName;

	CSfxStringU strDir = strBase;
	strDir += L"\\Data";
	if( CreateFolderTreeQuiet( (LPCWSTR)strDir ) == FALSE )
	{
		strDataDir.Empty();
		SfxLogAppend( L"[data] fallback is not writable, persistence disabled" );
		return false;
	}

	SfxMakeLongPath( strDir );
	strDataDir = strDir;

	CSfxStringU strInfo = L"[data] Fallback DataDir: ";
	strInfo += strDataDir;
	SfxLogAppend( strInfo );
	return true;
}
/*---------------------------------------------------------------------------*/
// RegistryImport="file.reg" : apply a standard .reg file
/*---------------------------------------------------------------------------*/
static bool SfxRegImportStartsWith( LPCWSTR p, LPCWSTR prefix )
{
	while( *prefix != L'\0' )
	{
		WCHAR a = *p++;
		WCHAR b = *prefix++;
		if( a >= L'A' && a <= L'Z' ) a = (WCHAR)( a + 32 );
		if( b >= L'A' && b <= L'Z' ) b = (WCHAR)( b + 32 );
		if( a != b )
			return false;
	}
	return true;
}

static BYTE SfxRegImportHexDigit( WCHAR c )
{
	if( c >= L'0' && c <= L'9' ) return (BYTE)( c - L'0' );
	if( c >= L'a' && c <= L'f' ) return (BYTE)( c - L'a' + 10 );
	if( c >= L'A' && c <= L'F' ) return (BYTE)( c - L'A' + 10 );
	return 0xFF;
}

static bool SfxRegImportHexBytes( LPCWSTR p, BYTE ** ppData, DWORD * pSize )
{
	DWORD nDigits = 0;
	for( LPCWSTR s = p; *s != L'\0'; s++ )
		if( SfxRegImportHexDigit( *s ) != 0xFF )
			nDigits++;
	if( ( nDigits % 2 ) != 0 )
		return false;
	DWORD nBytes = nDigits / 2;
	BYTE * data = new BYTE[ nBytes + 1 ];
	::ZeroMemory( data, nBytes + 1 );
	DWORD nIndex = 0;
	BYTE hi = 0;
	bool fHi = false;
	for( LPCWSTR s = p; *s != L'\0'; s++ )
	{
		BYTE v = SfxRegImportHexDigit( *s );
		if( v == 0xFF )
			continue;
		if( fHi == false )
		{
			hi = v;
			fHi = true;
		}
		else
		{
			data[ nIndex++ ] = (BYTE)( ( hi << 4 ) | v );
			fHi = false;
		}
	}
	*ppData = data;
	*pSize = nIndex;
	return true;
}

static bool SfxRegImportText( LPCWSTR lpwszFile, CSfxStringU & text )
{
	HANDLE hFile = ::CreateFileW( lpwszFile, GENERIC_READ, FILE_SHARE_READ, NULL,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if( hFile == INVALID_HANDLE_VALUE )
		return false;
	DWORD dwSize = ::GetFileSize( hFile, NULL );
	if( dwSize == INVALID_FILE_SIZE )
	{
		::CloseHandle( hFile );
		return false;
	}
	BYTE * pData = new BYTE[ dwSize + 4 ];
	::ZeroMemory( pData, dwSize + 4 );
	DWORD dwRead = 0;
	bool ok = ::ReadFile( hFile, pData, dwSize, &dwRead, NULL ) != FALSE;
	::CloseHandle( hFile );
	if( ok == false )
	{
		delete [] pData;
		return false;
	}
	bool result = true;
	if( dwRead >= 2 && pData[ 0 ] == 0xFF && pData[ 1 ] == 0xFE )
	{
		DWORD nChars = ( dwRead - 2 ) / 2;
		wchar_t * w = new wchar_t[ nChars + 1 ];
		memcpy( w, pData + 2, nChars * 2 );
		w[ nChars ] = 0;
		text = w;
		delete [] w;
	}
	else
	{
		UINT uCodePage = CP_ACP;
		DWORD dwSkip = 0;
		if( dwRead >= 3 && pData[ 0 ] == 0xEF && pData[ 1 ] == 0xBB && pData[ 2 ] == 0xBF )
		{
			uCodePage = CP_UTF8;
			dwSkip = 3;
		}
		int nChars = ::MultiByteToWideChar( uCodePage, 0, (LPCSTR)pData + dwSkip,
				(int)( dwRead - dwSkip ), NULL, 0 );
		if( nChars <= 0 )
			result = false;
		else
		{
			wchar_t * w = new wchar_t[ nChars + 1 ];
			::MultiByteToWideChar( uCodePage, 0, (LPCSTR)pData + dwSkip,
					(int)( dwRead - dwSkip ), w, nChars );
			w[ nChars ] = 0;
			text = w;
			delete [] w;
		}
	}
	delete [] pData;
	return result;
}

static int SfxRegImportApply( const CSfxStringU & text )
{
	int nCount = 0;
	HKEY root = NULL;
	HKEY hKey = NULL;
	CSfxStringU strPending;
	int nPos = 0;
	while( nPos < (int)text.Len() )
	{
		int nEnd = nPos;
		while( nEnd < (int)text.Len() && text[ nEnd ] != L'\n' )
			nEnd++;
		CSfxStringU line = text.Mid( (unsigned)nPos, (unsigned)( nEnd - nPos ) );
		nPos = nEnd + 1;
		if( line.Len() > 0 && line[ line.Len() - 1 ] == L'\r' )
			line.ReleaseBuffer( line.Len() - 1 );
		if( line.Len() > 0 && line[ line.Len() - 1 ] == L'\\' )
		{
			line.ReleaseBuffer( line.Len() - 1 );
			strPending += line;
			continue;
		}
		if( strPending.IsEmpty() == false )
		{
			strPending += line;
			line = strPending;
			strPending.Empty();
		}
		line.Trim();
		if( line.IsEmpty() != false || line[ 0 ] == L';' )
			continue;
		if( line[ 0 ] == L'[' )
		{
			if( hKey != NULL )
			{
				::RegCloseKey( hKey );
				hKey = NULL;
			}
			int nClose = line.Find( L']' );
			if( nClose <= 1 )
				continue;
			CSfxStringU key = line.Mid( 1, (unsigned)( nClose - 1 ) );
			bool fDelete = false;
			if( key[ 0 ] == L'-' )
			{
				fDelete = true;
				key = key.Mid( 1, (unsigned)( key.Len() - 1 ) );
			}
			int nSep = key.Find( L'\\' );
			if( nSep <= 0 )
				continue;
			CSfxStringU rootName = key.Left( nSep );
			CSfxStringU path = key.Mid( (unsigned)( nSep + 1 ),
					(unsigned)( key.Len() - nSep - 1 ) );
			CSfxStringU dummy;
			root = SfxRegRootFromName( (LPCWSTR)rootName, dummy );
			if( root == NULL )
				continue;
			if( fDelete != false )
			{
				SfxRegDeleteTree( root, (LPCWSTR)path );
				continue;
			}
			::RegCreateKeyExW( root, (LPCWSTR)path, 0, NULL, 0, KEY_WRITE,
					NULL, &hKey, NULL );
			continue;
		}
		if( hKey == NULL )
			continue;

		LPCWSTR p = line;
		CSfxStringU strName;
		if( *p == L'@' )
			p++;
		else if( *p == L'"' )
		{
			p++;
			while( *p != L'\0' && *p != L'"' )
			{
				if( *p == L'\\' && p[ 1 ] != L'\0' )
					p++;
				strName += *p++;
			}
			if( *p == L'"' )
				p++;
		}
		else
			continue;
		while( *p == L' ' || *p == L'\t' )
			p++;
		if( *p != L'=' )
			continue;
		p++;

		DWORD dwType = REG_SZ;
		BYTE * pValue = NULL;
		DWORD dwSize = 0;
		if( *p == L'"' )
		{
			CSfxStringU strValue;
			p++;
			while( *p != L'\0' && *p != L'"' )
			{
				if( *p == L'\\' && p[ 1 ] != L'\0' )
					p++;
				strValue += *p++;
			}
			dwSize = (DWORD)( ( strValue.Len() + 1 ) * sizeof(WCHAR) );
			pValue = new BYTE[ dwSize ];
			::ZeroMemory( pValue, dwSize );
			memcpy( pValue, (LPCWSTR)strValue, strValue.Len() * sizeof(WCHAR) );
			dwType = REG_SZ;
		}
		else if( SfxRegImportStartsWith( p, L"dword:" ) )
		{
			DWORD v = wcstoul( p + 6, NULL, 16 );
			dwType = REG_DWORD;
			dwSize = 4;
			pValue = new BYTE[ 4 ];
			pValue[ 0 ] = (BYTE)( v & 0xFF );
			pValue[ 1 ] = (BYTE)( ( v >> 8 ) & 0xFF );
			pValue[ 2 ] = (BYTE)( ( v >> 16 ) & 0xFF );
			pValue[ 3 ] = (BYTE)( ( v >> 24 ) & 0xFF );
		}
		else if( SfxRegImportStartsWith( p, L"hex(b):" ) )
		{
			dwType = REG_QWORD;
			if( SfxRegImportHexBytes( p + 7, &pValue, &dwSize ) == false )
				continue;
		}
		else if( SfxRegImportStartsWith( p, L"hex(2):" ) )
		{
			dwType = REG_EXPAND_SZ;
			if( SfxRegImportHexBytes( p + 7, &pValue, &dwSize ) == false )
				continue;
		}
		else if( SfxRegImportStartsWith( p, L"hex(7):" ) )
		{
			dwType = REG_MULTI_SZ;
			if( SfxRegImportHexBytes( p + 7, &pValue, &dwSize ) == false )
				continue;
		}
		else if( SfxRegImportStartsWith( p, L"hex:" ) )
		{
			dwType = REG_BINARY;
			if( SfxRegImportHexBytes( p + 4, &pValue, &dwSize ) == false )
				continue;
		}
		else
			continue;

		if( ::RegSetValueExW( hKey, strName.IsEmpty() != false ? NULL : (LPCWSTR)strName,
				0, dwType, pValue, dwSize ) == ERROR_SUCCESS )
			nCount++;
		if( pValue != NULL )
			delete [] pValue;
	}
	if( hKey != NULL )
		::RegCloseKey( hKey );
	return nCount;
}

int SfxRegImportConfig()
{
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	while( ( lpwszValue = GetTextConfigValue( CFG_REGISTRYIMPORT, &nIndex ) ) != NULL )
	{
		nIndex++;
		if( lpwszValue[ 0 ] == L'\0' )
			continue;
		CSfxStringU strFile = lpwszValue;
		ReplaceVariablesEx( strFile );
		SfxMakeLongPath( strFile, (LPCWSTR)strSfxFolder );
		CSfxStringU text;
		if( SfxRegImportText( (LPCWSTR)strFile, text ) == false )
		{
			SfxLogAppend( L"[registry-import] cannot read the file" );
			continue;
		}
		int nApplied = SfxRegImportApply( text );
		WCHAR wszNum[ 64 ];
		wsprintfW( wszNum, L"[registry-import] %d value(s)", nApplied );
		SfxLogAppend( wszNum );
	}
	return ERRC_NONE;
}

/*---------------------------------------------------------------------------*/
// RegistryExport="file.reg" : write the saved keys in the standard format
/*---------------------------------------------------------------------------*/
static void SfxRegExportAppendQuoted( CSfxStringU & out, LPCWSTR lpwsz )
{
	out += L'"';
	for( LPCWSTR p = lpwsz; *p != L'\0'; p++ )
	{
		if( *p == L'\\' || *p == L'"' )
			out += L'\\';
		out += *p;
	}
	out += L'"';
}

static void SfxRegExportAppendValue( CSfxStringU & out, const SfxRegValueRec & val )
{
	if( val.name.IsEmpty() != false )
		out += L"@";
	else
		SfxRegExportAppendQuoted( out, (LPCWSTR)val.name );
	out += L"=";

	CSfxStringU error;
	BYTE * data = NULL;
	DWORD size = 0;
	if( val.hex.IsEmpty() == false )
		SfxRegBytesFromHex( (LPCWSTR)val.hex, error, &data, &size );

	if( val.type == REG_SZ )
	{
		CSfxStringU strValue;
		if( data != NULL && size >= sizeof(WCHAR) )
		{
			DWORD nChars = size / sizeof(WCHAR);
			for( DWORD i = 0; i < nChars; i++ )
			{
				WCHAR c = ( (WCHAR *)data )[ i ];
				if( c == L'\0' )
					break;
				strValue += c;
			}
		}
		SfxRegExportAppendQuoted( out, (LPCWSTR)strValue );
	}
	else if( val.type == REG_DWORD && data != NULL && size >= 4 )
	{
		DWORD v = 0;
		memcpy( &v, data, 4 );
		WCHAR wszNum[ 32 ];
		wsprintfW( wszNum, L"dword:%08x", v );
		out += wszNum;
	}
	else
	{
		LPCWSTR prefix = L"hex:";
		if( val.type == REG_QWORD )
			prefix = L"hex(b):";
		else if( val.type == REG_EXPAND_SZ )
			prefix = L"hex(2):";
		else if( val.type == REG_MULTI_SZ )
			prefix = L"hex(7):";
		out += prefix;
		for( DWORD i = 0; i < size; i++ )
		{
			WCHAR wszNum[ 8 ];
			wsprintfW( wszNum, i == 0 ? L"%02x" : L",%02x", (unsigned)data[ i ] );
			out += wszNum;
		}
	}
	if( data != NULL )
		delete [] data;
}

static void SfxRegExportTree( LPCWSTR lpwszKey, CSfxStringU & out, bool & fAny )
{
	HKEY root = NULL;
	CSfxStringU path;
	CSfxStringU error;
	if( SfxRegParseRootPath( lpwszKey, root, path, error ) == false )
		return;
	CObjectVector<SfxRegKeyRec> keys;
	SfxRegCaptureTree( root, 0, (LPCWSTR)path, keys, 0 );
	for( int k = 0; k < (int)keys.Size(); k++ )
	{
		SfxRegKeyRec & rec = keys[ k ];
		out += L"[";
		out += SfxRegRootName( root );
		out += L"\\";
		out += rec.path;
		out += L"]\r\n";
		for( int v = 0; v < (int)rec.values.Size(); v++ )
		{
			SfxRegExportAppendValue( out, rec.values[ v ] );
			out += L"\r\n";
		}
		out += L"\r\n";
		fAny = true;
	}
}

int SfxRegExportConfig()
{
	LPCWSTR lpwszFile = GetTextConfigValue( CFG_REGISTRYEXPORT );
	if( lpwszFile == NULL || lpwszFile[ 0 ] == L'\0' )
		return ERRC_NONE;
	CSfxStringU strFile = lpwszFile;
	ReplaceVariablesEx( strFile );
	SfxMakeLongPath( strFile, (LPCWSTR)strSfxFolder );

	CSfxStringU out = L"Windows Registry Editor Version 5.00\r\n\r\n";
	bool fAny = false;
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	while( ( lpwszValue = GetTextConfigValue( CFG_REGISTRYSAVE, &nIndex ) ) != NULL )
	{
		nIndex++;
		if( lpwszValue[ 0 ] != L'\0' )
			SfxRegExportTree( lpwszValue, out, fAny );
	}
	if( strPortableAppRoot.IsEmpty() == false &&
			SfxRegListContains( CFG_REGISTRYSAVE, (LPCWSTR)strPortableAppRoot ) == false )
		SfxRegExportTree( (LPCWSTR)strPortableAppRoot, out, fAny );
	if( fAny == false )
		return ERRC_NONE;

	HANDLE hFile = ::CreateFileW( (LPCWSTR)strFile, GENERIC_WRITE, 0, NULL,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( hFile == INVALID_HANDLE_VALUE )
	{
		SfxLogAppend( L"[registry-export] FAILED" );
		return ERRC_REGISTRY;
	}
	WORD wBom = 0xFEFF;
	DWORD dwWritten = 0;
	::WriteFile( hFile, &wBom, sizeof(wBom), &dwWritten, NULL );
	::WriteFile( hFile, (LPCWSTR)out, (DWORD)( out.Len() * sizeof(WCHAR) ), &dwWritten, NULL );
	::CloseHandle( hFile );
	SfxLogAppend( L"[registry-export] saved" );
	return ERRC_NONE;
}

/*---------------------------------------------------------------------------*/
// RegistryDelta= : keep only what the program wrote
/*---------------------------------------------------------------------------*/
static CObjectVector<SfxRegSnapshot> gDeltaBefore;

static bool SfxRegFindValueHex( const SfxRegSnapshot & snap, LPCWSTR lpwszKey,
		LPCWSTR lpwszName, CSfxStringU & hex, DWORD & type )
{
	for( int k = 0; k < (int)snap.keys.Size(); k++ )
	{
		if( lstrcmpiW( (LPCWSTR)snap.keys[ k ].path, lpwszKey ) != 0 )
			continue;
		for( int v = 0; v < (int)snap.keys[ k ].values.Size(); v++ )
		{
			if( lstrcmpiW( (LPCWSTR)snap.keys[ k ].values[ v ].name, lpwszName ) != 0 )
				continue;
			hex = snap.keys[ k ].values[ v ].hex;
			type = snap.keys[ k ].values[ v ].type;
			return true;
		}
	}
	return false;
}

static void SfxRegRestoreSnapshot( const SfxRegSnapshot & snap )
{
	SfxRegDeleteTree( snap.root, (LPCWSTR)snap.path );
	for( int k = 0; k < (int)snap.keys.Size(); k++ )
	{
		HKEY hKey = NULL;
		if( ::RegCreateKeyExW( snap.root, (LPCWSTR)snap.keys[ k ].path, 0, NULL,
				REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, NULL ) != ERROR_SUCCESS )
			continue;
		for( int v = 0; v < (int)snap.keys[ k ].values.Size(); v++ )
		{
			CSfxStringU error;
			SfxRegWriteValueRec( hKey, snap.keys[ k ].values[ v ], error );
		}
		::RegCloseKey( hKey );
	}
}

int SfxRegDeltaCapture()
{
	gDeltaBefore.Clear();
	int nIndex = 0;
	LPCWSTR lpwszValue = NULL;
	while( ( lpwszValue = GetTextConfigValue( CFG_REGISTRYDELTA, &nIndex ) ) != NULL )
	{
		nIndex++;
		if( lpwszValue[ 0 ] == L'\0' )
			continue;
		HKEY root = NULL;
		CSfxStringU path;
		CSfxStringU error;
		if( SfxRegParseRootPath( lpwszValue, root, path, error ) == false )
		{
			SfxLogAppend( L"[registry-delta] INVALID root" );
			continue;
		}
		SfxRegSnapshot snap;
		snap.root = root;
		snap.view = 0;
		snap.path = path;
		SfxRegCaptureTree( root, 0, (LPCWSTR)path, snap.keys, 0 );
		gDeltaBefore.Add( snap );
		WCHAR wszNum[ 64 ];
		wsprintfW( wszNum, L"[registry-delta] captured %d keys", (int)snap.keys.Size() );
		SfxLogAppend( wszNum );
	}
	return ERRC_NONE;
}

int SfxRegDeltaApply()
{
	if( gDeltaBefore.Size() == 0 )
		return ERRC_NONE;
	if( gPortableReadOnly != false )
	{
		SfxLogAppend( L"[registry-delta] skipped: read-only mode" );
		return ERRC_NONE;
	}
	CSfxStringA out;
	int nSaved = 0;
	for( int s = 0; s < (int)gDeltaBefore.Size(); s++ )
	{
		SfxRegSnapshot & snap = gDeltaBefore[ s ];
		CObjectVector<SfxRegKeyRec> after;
		SfxRegCaptureTree( snap.root, 0, (LPCWSTR)snap.path, after, 0 );
		LPCWSTR lpwszRoot = ( snap.root == HKEY_LOCAL_MACHINE ) ? L"HKLM" :
				( snap.root == HKEY_CURRENT_USER ) ? L"HKCU" : L"HKCR";
		CSfxStringU strLastKey;
		for( int k = 0; k < (int)after.Size(); k++ )
		{
			SfxRegKeyRec & rec = after[ k ];
			for( int v = 0; v < (int)rec.values.Size(); v++ )
			{
				SfxRegValueRec & val = rec.values[ v ];
				CSfxStringU oldHex;
				DWORD oldType = 0;
				bool fKnown = SfxRegFindValueHex( snap, (LPCWSTR)rec.path,
						(LPCWSTR)val.name, oldHex, oldType );
				if( fKnown != false && oldHex == val.hex )
					continue;
				if( lstrcmpiW( (LPCWSTR)strLastKey, (LPCWSTR)rec.path ) != 0 )
				{
					CSfxStringU kline = L"K|";
					kline += lpwszRoot;
					kline += L'|';
					kline += rec.path;
					kline += L"\r\n";
					out += SfxUnicodeStringToMultiByte( kline, CP_UTF8 );
					strLastKey = rec.path;
				}
				WCHAR wszType[ 16 ];
				wsprintfW( wszType, L"%u", val.type );
				CSfxStringU line = L"V|";
				line += val.name;
				line += L'|';
				line += wszType;
				line += L'|';
				line += val.hex;
				line += L"\r\n";
				out += SfxUnicodeStringToMultiByte( line, CP_UTF8 );
				nSaved++;
			}
		}
		SfxRegRestoreSnapshot( snap );
	}
	if( nSaved > 0 )
	{
		CreateFolderTreeQuiet( (LPCWSTR)SfxRegSettingsDir() );
		CSfxStringU file = SfxRegSavePath();
		CSfxStringA existing;
		SfxRegReadFile( (LPCWSTR)file, existing );
		existing += out;
		SfxRegWriteFile( (LPCWSTR)file, existing );
		CSfxStringU line = L"[registry-delta] file: ";
		line += file;
		SfxLogAppend( line );
	}
	WCHAR wszNum[ 64 ];
	wsprintfW( wszNum, L"[registry-delta] saved %d value(s)", nSaved );
	SfxLogAppend( wszNum );
	gDeltaBefore.Clear();
	return ERRC_NONE;
}