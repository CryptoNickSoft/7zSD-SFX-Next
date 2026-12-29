/*---------------------------------------------------------------------------*/
/* File:        7zSfxModInt.h                                                */
/* Created:     Wed, 25 Jul 2007 09:54:00 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Last update: Fri, 01 Apr 2016 20:42:00 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Revision:    3174                                                         */
/*---------------------------------------------------------------------------*/
/* Revision:    1641                                                         */
/* Updated:     Fri, 20 Jan 2012 22:47:56 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Add 'safe_SHBrowseForFolder' that ignore                     */
/*              RPC_S_SERVER_UNAVAILABLE exception on x64 platform           */
/*---------------------------------------------------------------------------*/
/* Revision:    1067                                                         */
/* Updated:     Sat, 26 Jun 2010 04:22:23 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: New prefix 'waitall' stuf                                    */
/*---------------------------------------------------------------------------*/
/* Revision:    1047                                                         */
/* Updated:     Sun, 06 Jun 2010 07:47:34 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Add warnings stuff                                           */
/*---------------------------------------------------------------------------*/
/* Revision:    972                                                          */
/* Updated:     Mon, 22 Mar 2010 11:08:53 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: New file stamp.                                              */
/*---------------------------------------------------------------------------*/
#ifndef _7ZSFXMODINT_H_INCLUDED_
#define _7ZSFXMODINT_H_INCLUDED_

#include "7zSfxMod.h"
#include "langstrs.h"
#include "resource.h"
#include "version.h"
#include "7Zip/Archive/7z/7zHandler.h"
#include "strings.h"
#include "SfxDialogs.h"
#ifdef _SFX_USE_SFXAPI
	#include "sfxapi.h"
#endif // _SFX_USE_SFXAPI
#include "archive.h"

struct CTextConfigPair
{
	CSfxStringU ID;
	CSfxStringU String;
};

namespace SfxErrors
{
	enum
	{
		sePropVariant1 = 100,
		sePropVariant2,
		sePropVariant3,
		seAnti,
		seCreateFolder,
		seOverwrite,
		seCreateFile,
#ifdef SFX_CRYPTO
		seNoPassword,
#endif // SFX_CRYPTO
	};
}

extern char kSignatureConfigStart[];
extern char kSignatureConfigEnd[];
extern const UInt64 kMaxCheckStartPosition;

extern LPCWSTR	lpwszTitle;
extern LPCWSTR	lpwszErrorTitle;
extern LPCWSTR	lpwszCancelText;
extern LPCWSTR	lpwszExtractTitle;
extern LPCWSTR	lpwszExtractPathTitle;
extern LPCWSTR	lpwszExtractPathText;
extern LPCWSTR	lpwszExtractDialogText;
extern LPCWSTR	lpwszCancelPrompt;
extern int		GUIMode;
extern int		UIStyle;

extern bool g_fInstallMachine;
extern bool g_fInstallScopeEnabled;
extern int		GUIFlags;
extern int		MiscFlags;
extern LANGID	idSfxLang;
extern int		ExtractDialogWidth;
extern int		ExtractPathWidth;
extern HWND		hwndExtractDlg;
void			SfxExtractDialogEndPage();
extern HWND		hwndDummyWnd;
extern int		FinishMessage;
extern bool		fUseBackward;
extern BOOL		g_fSfxWizardPageBack;
HWND			SfxGetWizardHostWindow();
#ifdef _SFX_USE_BEGINPROMPTTIMEOUT
	extern int		BeginPromptTimeout;
#endif // _SFX_USE_BEGINPROMPTTIMEOUT
#ifdef SFX_CRYPTO
	extern LPCWSTR	lpwszPasswordTitle;
	extern LPCWSTR	lpwszPasswordText;
#endif // SFX_CRYPTO
#ifdef _SFX_USE_VOLUME_NAME_STYLE
	extern int nVolumeNameStyle;
#endif // _SFX_USE_VOLUME_NAME_STYLE


#ifdef _SFX_USE_PREFIX_PLATFORM
	extern CSfxStringU	strOSPlatform;
#endif // _SFX_USE_PREFIX_PLATFORM
extern CSfxStringU	strModulePathName;
extern CSfxStringU	extractPath;
extern CSfxStringU	strExtractOnlyPrefix;
extern bool			fExtractOnlyList;
extern CSfxStringU	strExtractOnlyListFile;
bool SfxPathUnderExtractOnly( LPCWSTR lpwszPath );
extern CSfxStringU	strSfxFolder;
extern CSfxStringU	strLogFile;			// LogFile= config value (optional install log)
extern int			nRetryAttempts;		// RetryAttempts= config value (extract retries)
extern unsigned long ulPayloadCRC;		// PayloadCRC= config value (expected CRC32 of 7z block, 0 = disabled)
extern int nCleanMode;					// CleanMode= config value (bitmask: 1 self-del silent, 2 temp deep-clean, 4 overwrite before delete, 8 no artifacts)
extern CSfxStringU	strTempPrefix;		// TempPrefix= config value (optional prefix for %TEMP% entries)
extern CSfxStringU	strStartMenuFolder;	// Start Menu folder chosen on the wizard page
extern bool			g_fDesktopShortcutChecked;	// DesktopShortcut task check state
extern bool			g_fStartMenuFolderChecked;	// Start Menu folder task check state
extern bool			g_fSfxLangForced;	// language fixed by Language= / -sfxlang / user choice
extern DWORD		g_dwSfxSelectedLanguage;	// language picked on the ShowLanguage page
extern int			nCheckExitCode;	// CheckExitCode= config value (1 = nonzero RunProgram exit is an error)
extern int			nExecError;		// set when an external program failed during this run
extern unsigned char ucPayloadSHA256[32];	// PayloadSHA256= expected digest of the 7z block
extern int			nPayloadSHA256Set;	// 1 when PayloadSHA256= is configured
extern int			OverwriteMode, OverwriteFlags;

// ExtractDlg
extern HWND		hwndExtractDlg;
extern BOOL		fCancelExtract;

class CSfxExtractEngine;
extern CSfxExtractEngine * SfxExtractEngine;
extern CObjectVector<CTextConfigPair> Variables;
extern HMODULE	hKernel32;
extern bool	fUseInstallPath;
extern CObjectVector<CTextConfigPair> gConfig;
extern CSfxArchive	gSfxArchive;

#ifdef _SFX_USE_WARNINGS
	extern LPCWSTR lpwszWarningTitle;
	INT_PTR ShowSfxWarningDialog( LPCWSTR lpwszMessage );
#endif // _SFX_USE_WARNINGS
void	ShowSfxErrorDialog( LPCWSTR lpwszMessage );
void	SfxErrorDialog( BOOL fUseLastError, UINT idFormat, ... );
BOOL	DeleteFileOrDirectoryAlways( LPCWSTR lpwszPathName );
BOOL	SfxCreateDirectory( LPCWSTR lpwszPath );
int		SfxApplyMove();
int		SfxApplyCopy();
int		SfxApplyKillProcess();

/* Registry= / RegistryCleanup= / RegistryRestore= / RegistrySave= */
int		SfxRegApplyConfig();		// apply Registry= lines
int		SfxRegSnapshotConfig();		// capture RegistryRestore= keys before the run
int		SfxRegRestoreConfig();		// restore captured keys after the run
int		SfxRegRestorePending();		// apply a snapshot left by a crashed run
int		SfxRegCleanupConfig();		// delete RegistryCleanup= keys/values after the run
int		SfxRegSaveConfig();			// save RegistrySave= keys next to the package
int		SfxRegLoadConfig();			// apply saved keys before the run
int		SfxDoRegistryRemove( LPCWSTR lpwszOverrideList );	// -RegistryRemove
int		SfxDoPortableReset();								// -PortableReset
extern bool			fPortableReset;		// -PortableReset on the command line
extern bool			fRegistryRemove;	// -RegistryRemove on the command line
extern CSfxStringU	strRegistryRemoveList;	// -RegistryRemove="list" override
extern int			nPortableMode;	// Portable= config value (1 = portable profile)
extern int			nKeepOnError;	// KeepOnError= config value (1 = keep temp on error)
extern CSfxStringU	strDataDir;		// DataDir= config value (portable settings folder)
extern CSfxStringU	strPortableAppRoot;	// PortableApp= : derived registry root key
int		SfxPortableDataOverlay( bool fSaveBack );
bool	SfxPortablePrepareDataDir();	// validate/create DataDir, optional fallback
bool	SfxPortableAppApply();			// PortableApp= : derive root, enable portable mode
bool	SfxPortableProfileApply();		// PortableProfile= : APPDATA/LOCALAPPDATA in DataDir
void	SfxLiveModeBegin();			// LiveMode= : local working copy of DataDir
void	SfxLiveModeEnd();				// LiveMode= : sync the working copy back

int		SfxApplyRequirements();			// RequireAdmin/OS/Online/DotNet/Java
int		SfxApplyLinkDir();				// LinkDir= : junction redirection
int		SfxApplyPathRestoreCapture();	// PathRestore= : snapshot before the run
int		SfxApplyPathRestoreRevert();	// PathRestore= : rollback after the run
int		SfxApplyIniWrite();				// IniWrite= : edit an ini file
int		SfxApplyWaitProcess();			// WaitProcess= : wait for processes to exit
void	SfxApplySystemRefresh();		// SystemRefresh= : notify the shell
int		SfxApplyEnvironment();			// Env=/EnvUnset=/TempDir=
int		SfxLockPortableData();			// DataDir lock and read-only fallback
void	SfxReleasePortableLock();		// release the DataDir lock
int		SfxApplyPathRestoreRecover();	// PathRestore= : finish a crashed run
int		SfxRegDeltaCapture();			// RegistryDelta= : snapshot before the run
int		SfxRegDeltaApply();
int		SfxUninstallPrepare();		// Uninstall= : extract uninst.exe and write the manifest			// RegistryDelta= : diff, save and roll back
extern bool gPortableReadOnly;
extern bool gSfxForceWait;		// registry/path features force RunProgram to wait		// another instance owns DataDir
extern bool gSfxExitRequested;			// a requirement asked to stop the module

int		SfxRegImportConfig();			// RegistryImport= : apply a .reg file
int		SfxRegExportConfig();			// RegistryExport= : write a .reg file
int		LoadAndParseConfig( IInStream * inStream, bool compressed, CSfxStringA * data = NULL );
bool	ReadFullConfig( IInStream * inStream, CSfxStringA & stringResult );
HRESULT ExtractArchive( const CSfxStringU &folderName );
LPCWSTR ParseCommandLineParameters();

#ifdef _SFX_USE_COMPRESSED_CONFIG
	#define SFXAPI_CONFIG_FILENAME	".sfx.config"
	bool	IsSfxApiConfig( UInt32 index );
#endif //_SFX_USE_COMPRESSED_CONFIG

#ifdef _SFX_USE_SFXAPI
	bool	IsSfxApiHelpers( UInt32 index );
	#define SFX_ON_LOAD_DIR	gSfxApi.GetDirectory()
#else
	#define SFX_ON_LOAD_DIR	strSfxFolder
#endif // _SFX_USE_SFXAPI

void SfxResolveRelativePath( CSfxStringU &path, LPCWSTR baseDir );
void SfxMakeLongPath( CSfxStringU &path );
void SfxMakeLongPath( CSfxStringU &path, LPCWSTR baseDir );
void SfxCleanupFallbackTemp();
BOOL	CreateFolderTree( LPCWSTR lpwszPath );
BOOL	CreateFolderTreeQuiet( LPCWSTR lpwszPath );	// no dialog on failure
BOOL	CreateShortcut( LPCTSTR lpszShortcutData );
BOOL	ResolveShortcutPath( LPCWSTR lpszShortcutData, CSfxStringU& outPath );	// .lnk path for the uninstall manifest
LPCTSTR	FetchShortcutSubstring( LPCWSTR src, CSfxStringU& result );
void	DisableXPStyles( HWND hwnd );
void	GetDlgItemRect( HWND hwndDlg, int nIDItem, LPRECT rc );
void	ReplaceWithExtractPath( CSfxStringU& str, CSfxStringU &extractPath );
void	ReplaceWithArchivePath( CSfxStringU& str, CSfxStringU &archivePath );
void	ReplaceWithArchiveName( CSfxStringU& str, CSfxStringU &archiveName );
void	HookForExtractPath( HWND hwnd, BOOL fFromBeginPrompt );

bool	GetTextConfig( const CSfxStringA &string, bool fromCmdLine );
LPCWSTR GetTextConfigValue( LPCWSTR id, int * pFrom = NULL );
extern "C" void GetSfxAuthorCode( const wchar_t *lpwszAuthor, wchar_t *lpwszCode, int cchCode );
BOOL	SfxExtractPathDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText );
BOOL	SfxComponentsDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText );
BOOL	SfxLanguageDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText );
BOOL	SfxStartMenuDialog( LPCWSTR lpwszTitle, LPCWSTR lpwszText );
BOOL	SfxConfirmDialog( LPCWSTR lpwszText );
BOOL	SfxRequestReboot();

#ifdef _SFX_USE_EXTRACT_MASK
struct SfxComponentItem
{
	CSfxStringU	Label;
	CSfxStringU	Masks;
	CSfxStringU	Conditions;
	BOOL		DefaultChecked;
	BOOL		Checked;
	BOOL		PrevChecked;
	BOOL		Disabled;
};
extern CObjectVector<SfxComponentItem> gSfxComponents;
int		SfxComponentsLoad();
bool	SfxComponentsPathSelected( LPCWSTR lpwszRelPath );
bool	SfxComponentConditionMet( LPCWSTR lpwszCondition );
void	SfxComponentsRefreshDependencies();
#endif // _SFX_USE_EXTRACT_MASK
BOOL SfxEnvIsElevated();
BOOL	SfxRelaunchElevatedExtra( LPCWSTR lpwszExtraParams );
CSfxStringU SfxInstallDefaultDir( bool fMachine );
void	ReplaceVariables( CSfxStringU& str );
BOOL SfxEnvOsAtLeast( int nMajor, int nMinor );
BOOL SfxEnvHasDotNet4();
BOOL SfxEnvHasJava();
BOOL SfxEnvHasInternet();
void	ExpandEnvironmentStrings( CSfxStringU & ustr );
int		GetOverwriteMode( LPCWSTR lpwszPath, FILETIME * fileTime );
int		MyStrincmp( LPCWSTR str1, LPCWSTR str2, int nLength );
BOOL	ReplaceVariablesInWindow( HWND hwnd );
BOOL	GetChildRect( HWND hwnd, LPRECT rc );
void	ReplaceHexChars( CSfxStringU& str );
#ifdef _SFX_USE_RTF_CONTROL
	HWND RecreateAsRichEdit( HWND hwndStatic );
void SfxWizardLoadRtf( HWND hRich, LPCWSTR lpwszText );
BOOL SfxOpenUrlFromWindow( HWND hwnd );
BOOL SfxOpenUrl( LPCWSTR lpwszUrl );
BOOL SfxLinkAttach( HWND hwnd );
BOOL SfxLinkIsAttached( HWND hwnd );
COLORREF SfxLinkColor( HWND hwnd );

// system theme (dark/light); returns light colors on systems without the setting
BOOL SfxThemeIsDark();
COLORREF SfxThemeBg();
COLORREF SfxThemeText();
HBRUSH SfxThemeBgBrush();
void SfxLinkSetHover( HWND hwnd, BOOL fHover );
#endif // _SFX_USE_RTF_CONTROL
#ifdef _SFX_USE_IMAGES
	BOOL SetDlgControlImage( HWND hwndControl );
#endif // _SFX_USE_IMAGES

#ifdef _SFX_USE_ENVIRONMENT_OLD_VARS
	void SfxAddEnvironmentVarInternal( LPCWSTR lpwszName, LPCWSTR lpwszValue, BOOL fUseAlias );
	#define SfxAddEnvironmentVar(a,b)			SfxAddEnvironmentVarInternal((a),(b),FALSE)
	#define SfxAddEnvironmentVarWithAlias(a,b)	SfxAddEnvironmentVarInternal((a),(b),TRUE)
#else
	void SfxAddEnvironmentVar( LPCWSTR lpwszName, LPCWSTR lpwszValue );
	#define SfxAddEnvironmentVarWithAlias	SfxAddEnvironmentVar
#endif // _SFX_USE_ENVIRONMENT_OLD_VARS

//long	StringToLong( LPCWSTR nptr );
#define StringToLong	_wtol

CSfxStringU SfxMultiByteToUnicodeString( const CSfxStringA &srcString, UINT codePage );
CSfxStringA SfxUnicodeStringToMultiByte( const CSfxStringU &srcString, UINT codePage );
LPCWSTR LoadQuotedString( LPCWSTR lpwszSrc, CSfxStringU & result );
BOOL SfxExecute( LPCWSTR lpwszCmdLine, DWORD dwFlags, LPCWSTR lpwszDirectory, DWORD * pdwExitCode = NULL );
DWORD Child_ExecuteSfxWaitAll( LPCWSTR lpwszCmdLine );
BOOL ExecuteConfigProgram( CSfxStringU& ustrConfigString, LPCWSTR lpwszCurrentFolder, bool fUseExecuteFile, CSfxStringU& ustrDirPrefix, LPCWSTR cmdline, BOOL * pfExecuted = NULL );
BOOL ExecuteBatch( LPCWSTR lpwszKey, LPCWSTR lpwszCurrentFolder, LPCWSTR lpwszBatch, CSfxStringU& ustrDirPrefix, LPCWSTR cmdline );
DWORD GetPlatform();
LPCWSTR IsPrefixCurrentPlatform( LPCWSTR lpwszString );

BOOL ExtractDialog();

#define SFX_OM_ERROR		-1
#define SFX_OM_OVERWRITE	0
#define SFX_OM_SKIP			1

#define ClearFileAttributes(path)		SetFileAttributes(path,0)

void SfxDialog_InitHooks();
UINT SfxDialog( LPCWSTR lpwszCaption, LPCWSTR lpwszText, UINT uType,
				WNDPROC WindowProc = NULL, HWND hwndOwner = NULL, int nIconFlag = GUIFLAGS_USEICON );
BOOL SfxBeginPrompt( LPCWSTR lpwszCaption, LPCWSTR lpwszText );
void SetFontFromDialog( HWND hwndTarged, HWND hwndDialog );
BOOL CancelInstall( HWND hwnd );
LPCWSTR IsSubString( LPCWSTR lpwszString, LPCWSTR lpwszSubString );
void GetConfigDirectory( CSfxStringU & result );
CSfxStringU CreateTempName( LPCWSTR lpwszFormat );

#define WM_7ZSFX_SETTOTAL		(WM_APP+1)
#define WM_7ZSFX_SETCOMPLETED	(WM_APP+2)

#define FINISHMESSAGE_MAX_TIMEOUT	999

#ifdef _SFX_USE_TEST
	
	extern	CSfxStringU	TSD_Flags;
	extern	DWORD		TSD_ExtractTimeout;
	extern	int			nTestModeType;
	extern	BOOL		TSD_AutoClose;

	int TestSfxDialogs();
	int TestSfxDialogsToStdout();
	void WriteStdoutChar( WCHAR wc );
	void SfxTestSetReportPath( LPCWSTR lpwszPath );
	void SfxTestReportBegin( LPCWSTR lpwszMode );
	void SfxTestReportWindow( LPCWSTR lpwszName, BOOL fShown, LPCWSTR lpwszResult );
	void SfxTestReportCase( LPCWSTR lpwszName, BOOL fOk );
	void SfxTestReportFinish( int nExitCode );

#endif // _SFX_USE_TEST

BOOL IsRunAsAdmin();
int GetDirectorySeparatorPos( CSfxStringU& ustrPath );
void CreateDummyWindow();
void SfxCleanup();
void SfxLogInit();
void SfxLogAppend( LPCWSTR lpwszLine );
bool SfxLogReady();
void SfxConfigValidate();
void SfxOverwriteFileBeforeDelete( LPCWSTR lpwszPathName );
// Wait window shown while external programs run (WaitWindow=); translucent, movable, closable
void SfxWaitWindowShow( LPCWSTR lpwszText );
void SfxWaitWindowHide();
extern BOOL fSfxWaitWindowActive;
#ifdef _SFX_USE_SINGLEINSTANCE
	bool SfxTryAcquireSingleInstance( LPCWSTR lpwszKey );
	void SfxStartInstanceWatcher( LPCWSTR lpwszKey );
	bool SfxActivateRunningInstance( LPCWSTR lpwszKey );
#endif // _SFX_USE_SINGLEINSTANCE
void ReplaceWithProcessId( CSfxStringU& str );
void ReplaceVariablesEx( CSfxStringU& str );
CSfxStringU MyGetEnvironmentVariable( LPCWSTR lpwszName );
#ifdef _SFX_USE_LANG
	UINT GetUILanguage();
#endif // _SFX_USE_LANG
#ifdef _SFX_USE_PREFIX_PLATFORM
	BOOL SfxPrepareExecute( int nPlatform );
	void ReplaceWithPlatform( CSfxStringU& str );
	#if defined(_WIN64) && defined(_M_X64)
		#define SfxFinalizeExecute()
	#else
		void SfxFinalizeExecute();
	#endif // defined(_WIN64) && defined(_M_X64)
#endif // _SFX_USE_PREFIX_PLATFORM

void CreateConfigSignature(
#ifdef _SFX_USE_LANG
			DWORD dwLangId,
#endif // _SFX_USE_LANG
#ifdef _SFX_USE_CONFIG_PLATFORM
			LPCSTR lpszPlatformName,
#endif // _SFX_USE_CONFIG_PLATFORM
			CSfxStringA& strBegin, CSfxStringA& strEnd );


#define SFXEXEC_HIDCON		0x01
#define SFXEXEC_RUNAS		0x02
#define SFXEXEC_EXT_MASC	0x07
#define SFXEXEC_NOWAIT		0x10000

#define SetLastWriteTime	SetMTime

#ifdef _SFX_USE_PREFIX_PLATFORM
	#define SFX_EXECUTE_PLATFORM_ANY		0
	#define SFX_EXECUTE_PLATFORM_I386		1
	#define SFX_EXECUTE_PLATFORM_AMD64		2
#endif // _SFX_USE_PREFIX_PLATFORM

#if defined(_SFX_USE_PREFIX_PLATFORM) || defined(_SFX_USE_ENVIRONMENT_VARS)
	LPCWSTR GetPlatformName();
#endif // _SFX_USE_PREFIX_PLATFORM || _SFX_USE_ENVIRONMENT_VARS

#define CMDLINE_SFXWAITALL			_CFG_PARAM_TYPE"sfxwaitall"
#define CMDLINE_SFXELEVATION		_CFG_PARAM_TYPE"sfxelevation"

#if !defined(SFX_VOLUMES) && !defined(SFX_PROTECT)
	#define CSfxInStream CInFileStream
#else
	#include "sfx_multistream.h"
	class CSfxInStream : public CMultiStream
	{
	public:
#ifdef SFX_VOLUMES
		bool Open(LPCTSTR fileName);
		bool InitVolumes( LPCTSTR fileName );
		UInt32 GetStreamsCount() { return Streams.Size(); };
		LPCWSTR GetVolumeError() { return m_strVolumeError; };

	private:
		HRESULT OpenSubStream( LPCTSTR fileName, CSubStreamInfo * subStream );
		CSfxStringU	m_strVolumeError;
#endif // SFX_VOLUMES
	};
#endif // !defined(SFX_VOLUMES) && !defined(SFX_PROTECT)

#ifdef _SFX_USE_CUSTOM_EXCEPTIONS
	extern UINT_PTR uSfxExceptionText;
	#define SFX_EXCEPTION_HANDLER_BEGIN(n)	uSfxExceptionText=(UINT_PTR)(n);
	#define SFX_EXCEPTION_HANDLER_END		uSfxExceptionText=0;
#else
	#define SFX_EXCEPTION_HANDLER_BEGIN(n)
	#define SFX_EXCEPTION_HANDLER_END
#endif // _SFX_USE_CUSTOM_EXCEPTIONS

#if defined(_SFX_USE_CUSTOM_EXCEPTIONS) && defined(_WIN64)
	LPITEMIDLIST safe_SHBrowseForFolder( LPBROWSEINFO lpbi );
#else
	#define safe_SHBrowseForFolder	SHBrowseForFolder
#endif // defined(_SFX_USE_CUSTOM_EXCEPTIONS) && defined(_WIN64)

class CSfxCurrentDirectory
{
public:
	CSfxCurrentDirectory( LPCWSTR lpwszNewFolder );
	virtual ~CSfxCurrentDirectory();
protected:
	CSfxStringU	m_strDirectory;
};

#define	CPF_NONE		0
#define CPF_DIGIT		1
#define	CPF_NUMBER		2
#define CPF_SFX_INDEX	3
LPCWSTR CheckPrefix( LPCWSTR lpwszString, LPCWSTR lpwszPrefix, BOOL nCPFlags );
#ifdef _SFX_USE_PREFIX_PLATFORM
	LPCWSTR IsPrefixPlatformI386( LPCWSTR lpwszString );
	LPCWSTR IsPrefixPlatformAmd64( LPCWSTR lpwszString );
#endif // _SFX_USE_PREFIX_PLATFORM

#endif // _7ZSFXMODINT_H_INCLUDED_
