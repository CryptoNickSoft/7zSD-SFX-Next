/*---------------------------------------------------------------------------*/
/* File:        7zSfxMod.h                                                   */
/* Created:     Thu, 28 Jul 2005 02:44:00 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Last update: Sat, 02 Apr 2016 05:00:21 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Revision:    3902                                                         */
/*---------------------------------------------------------------------------*/
/* Revision:    2518                                                         */
/* Updated:     Mon, 18 Jun 2012 06:00:51 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Rename names of environment variables						 */
/*				from '7zSfxVarXXX' to 'SfxVarXXX'							 */
/*---------------------------------------------------------------------------*/
/* Revision:    1775                                                         */
/* Updated:     Sun, 06 Jun 2010 07:46:34 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: Add warnings stuff                                           */
/*---------------------------------------------------------------------------*/
/* Revision:    1699                                                         */
/* Updated:     Mon, 22 Mar 2010 11:00:15 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Description: New file stamp.                                              */
/*---------------------------------------------------------------------------*/
	#ifndef _7ZSFXMOD_H_INCLUDED_
#define _7ZSFXMOD_H_INCLUDED_

#ifndef _CFG_PARAM_TYPE
	#define _CFG_PARAM_TYPE	L
#endif // _CFG_PARAM_TYPE

#define CFG_TITLE						_CFG_PARAM_TYPE"Title"
#define CFG_ERRORTITLE					_CFG_PARAM_TYPE"ErrorTitle"
#ifdef _SFX_USE_WARNINGS
	#define CFG_WARNINGTITLE			_CFG_PARAM_TYPE"WarningTitle"
#endif // _SFX_USE_WARNINGS
#define CFG_GUIMODE						_CFG_PARAM_TYPE"GUIMode"
#define CFG_UISTYLE						_CFG_PARAM_TYPE"UIStyle"
#define CFG_GUIFLAGS					_CFG_PARAM_TYPE"GUIFlags"
#define CFG_MISCFLAGS					_CFG_PARAM_TYPE"MiscFlags"
#define CFG_BEGINPROMPT					_CFG_PARAM_TYPE"BeginPrompt"
#define CFG_INSTALLPATH					_CFG_PARAM_TYPE"InstallPath"
#define CFG_SINGLEINSTANCE				_CFG_PARAM_TYPE"SingleInstance"
#define CFG_ARCHIVE					_CFG_PARAM_TYPE"Archive"
#define CFG_EXTRACTONLY					_CFG_PARAM_TYPE"ExtractOnly"
#define CFG_EXTRACTONLYLIST			_CFG_PARAM_TYPE"ExtractOnlyList"
#define CFG_SFXAUTHOR					_CFG_PARAM_TYPE"SfxAuthor"
#define CFG_EXTRACT_TITLE				_CFG_PARAM_TYPE"ExtractTitle"
#define CFG_EXTRACT_CANCELTEXT			_CFG_PARAM_TYPE"ExtractCancelText"
#define CFG_EXTRACT_DIALOGTEXT			_CFG_PARAM_TYPE"ExtractDialogText"
#define CFG_EXTRACT_DIALOGWIDTH			_CFG_PARAM_TYPE"ExtractDialogWidth"
#define CFG_RUNPROGRAM					_CFG_PARAM_TYPE"RunProgram"
#define CFG_AUTOINSTALL					_CFG_PARAM_TYPE"AutoInstall"
#define CFG_SHORTCUT					_CFG_PARAM_TYPE"Shortcut"
#define CFG_DELETE						_CFG_PARAM_TYPE"Delete"
#define CFG_SELFDELETE					_CFG_PARAM_TYPE"SelfDelete"
#define CFG_EXTRACT_PATH_TITLE			_CFG_PARAM_TYPE"ExtractPathTitle"
#define CFG_EXTRACT_PATH_TEXT			_CFG_PARAM_TYPE"ExtractPathText"
#define CFG_HELP_TEXT					_CFG_PARAM_TYPE"HelpText"
#define CFG_OVERWRITE_MODE				_CFG_PARAM_TYPE"OverwriteMode"
#define CFG_CANCEL_PROMPT				_CFG_PARAM_TYPE"CancelPrompt"
#define CFG_EXTRACTPATH_WIDTH			_CFG_PARAM_TYPE"ExtractPathWidth"
#define CFG_FINISHMESSAGE				_CFG_PARAM_TYPE"FinishMessage"
#define CFG_EXECUTEFILE					_CFG_PARAM_TYPE"ExecuteFile"
#define CFG_EXECUTEPARAMETERS			_CFG_PARAM_TYPE"ExecuteParameters"
#define CFG_DIRECTORY					_CFG_PARAM_TYPE"Directory"
#define CFG_PROGRESS					_CFG_PARAM_TYPE"Progress"
#define CFG_SETENVIRONMENT				_CFG_PARAM_TYPE"SetEnvironment"
#define CFG_BEGINPROMPTTIMEOUT			_CFG_PARAM_TYPE"BeginPromptTimeout"
#define CFG_LOGFILE						_CFG_PARAM_TYPE"LogFile"
#define CFG_RETRYATTEMPTS				_CFG_PARAM_TYPE"RetryAttempts"
#define CFG_LANGUAGE					_CFG_PARAM_TYPE"Language"
#define CFG_PAYLOADCRC				_CFG_PARAM_TYPE"PayloadCRC"
#define CFG_CLEANMODE				_CFG_PARAM_TYPE"CleanMode"
#define CFG_TEMPPREFIX				_CFG_PARAM_TYPE"TempPrefix"
#define CFG_CHECKEXITCODE			_CFG_PARAM_TYPE"CheckExitCode"
#define CFG_RUNAFTER				_CFG_PARAM_TYPE"RunAfter"
#define CFG_RUNONFINISH				_CFG_PARAM_TYPE"RunOnFinish"
#define CFG_RUNONFINISHTEXT			_CFG_PARAM_TYPE"RunOnFinishText"
#define CFG_RUNONFINISHCHECKED		_CFG_PARAM_TYPE"RunOnFinishChecked"
#define CFG_HOMEPAGETEXT			_CFG_PARAM_TYPE"HomePageText"
#define CFG_HOMEPAGEURL				_CFG_PARAM_TYPE"HomePageUrl"
#define CFG_LICENSETEXT				_CFG_PARAM_TYPE"LicenseText"
#define CFG_LICENSETITLE			_CFG_PARAM_TYPE"LicenseTitle"
#define CFG_LICENSEACCEPTTEXT		_CFG_PARAM_TYPE"LicenseAcceptText"
#define CFG_LICENSEREQUIRED			_CFG_PARAM_TYPE"LicenseRequired"
#define CFG_SHOWCONTENTS			_CFG_PARAM_TYPE"ShowContents"
#define CFG_CONTENTSTITLE			_CFG_PARAM_TYPE"ContentsTitle"
#define CFG_CONTENTSTEXT			_CFG_PARAM_TYPE"ContentsText"
#define CFG_SHOWCOMPONENTS			_CFG_PARAM_TYPE"ShowComponents"
#define CFG_COMPONENTSTITLE			_CFG_PARAM_TYPE"ComponentsTitle"
#define CFG_COMPONENTSTEXT			_CFG_PARAM_TYPE"ComponentsText"
#define CFG_COMPONENT				_CFG_PARAM_TYPE"Component"
#define CFG_SHOWLANGUAGE			_CFG_PARAM_TYPE"ShowLanguage"
#define CFG_LANGUAGELIST			_CFG_PARAM_TYPE"LanguageList"
#define CFG_LANGUAGETITLE			_CFG_PARAM_TYPE"LanguageTitle"
#define CFG_LANGUAGETEXT			_CFG_PARAM_TYPE"LanguageText"
#define CFG_SHOWSTARTMENU			_CFG_PARAM_TYPE"ShowStartMenu"
#define CFG_STARTMENUTITLE			_CFG_PARAM_TYPE"StartMenuTitle"
#define CFG_STARTMENUTEXT			_CFG_PARAM_TYPE"StartMenuText"
#define CFG_STARTMENUFOLDER			_CFG_PARAM_TYPE"StartMenuFolder"
#define CFG_README					_CFG_PARAM_TYPE"ReadMe"
#define CFG_READMETEXT				_CFG_PARAM_TYPE"ReadMeText"
#define CFG_READMECHECKED			_CFG_PARAM_TYPE"ReadMeChecked"
#define CFG_REBOOT					_CFG_PARAM_TYPE"Reboot"
#define CFG_REBOOTTEXT				_CFG_PARAM_TYPE"RebootText"
#define CFG_DESKTOPSHORTCUT		_CFG_PARAM_TYPE"DesktopShortcut"
#define CFG_DESKTOPSHORTCUTTEXT	_CFG_PARAM_TYPE"DesktopShortcutText"
#define CFG_DESKTOPSHORTCUTCHECKED	_CFG_PARAM_TYPE"DesktopShortcutChecked"
#define CFG_STARTMENUFOLDERCHECKED	_CFG_PARAM_TYPE"StartMenuFolderChecked"
#define CFG_STARTMENUFOLDERCHECKTEXT	_CFG_PARAM_TYPE"StartMenuFolderCheckText"
#define CFG_VISITSITECHECKED		_CFG_PARAM_TYPE"VisitSiteChecked"
#define CFG_VISITSITETEXT			_CFG_PARAM_TYPE"VisitSiteText"
#define CFG_VISITSITEREQUIRED		_CFG_PARAM_TYPE"VisitSiteRequired"
#define CFG_WAITWINDOW				_CFG_PARAM_TYPE"WaitWindow"
#define CFG_PAYLOADSHA256			_CFG_PARAM_TYPE"PayloadSHA256"
#ifdef SFX_CRYPTO
	#define CFG_PASSWORD				_CFG_PARAM_TYPE"Password"
	#define CFG_PASSWORD_TITLE			_CFG_PARAM_TYPE"PasswordTitle"
	#define CFG_PASSWORD_TEXT			_CFG_PARAM_TYPE"PasswordText"
	#define CFG_PASSWORD_WRONG_TEXT		_CFG_PARAM_TYPE"PasswordWrongText"
#endif // SFX_CRYPTO
#ifdef _SFX_USE_VOLUME_NAME_STYLE
	#define CFG_VOLUME_NAME_STYLE		_CFG_PARAM_TYPE"VolumeNameStyle"
#endif // _SFX_USE_VOLUME_NAME_STYLE
#ifdef _SFX_USE_CONFIG_EARLY_EXECUTE
	#define	CFG_EXECUTE_ON_LOAD			_CFG_PARAM_TYPE"ExecuteOnLoad"
	#define	CFG_PREEXTRACT				_CFG_PARAM_TYPE"PreExtract"
#endif // _SFX_USE_CONFIG_EARLY_EXECUTE
#ifdef _SFX_USE_EXTRACT_MASK
	#define	CFG_EXTRACTMASK_INCLUDE		_CFG_PARAM_TYPE"ExtractMaskInclude"
	#define	CFG_EXTRACTMASK_EXCLUDE		_CFG_PARAM_TYPE"ExtractMaskExclude"
#endif // _SFX_USE_EXTRACT_MASK

#define	CFG_MOVE					_CFG_PARAM_TYPE"Move"
#define	CFG_COPY					_CFG_PARAM_TYPE"Copy"
#define	CFG_KILLPROCESS				_CFG_PARAM_TYPE"KillProcess"

/* Portable profile (1.9.0 develop) */
#define	CFG_REGISTRY				_CFG_PARAM_TYPE"Registry"
#define	CFG_REGISTRYCLEANUP			_CFG_PARAM_TYPE"RegistryCleanup"
#define	CFG_REGISTRYRESTORE			_CFG_PARAM_TYPE"RegistryRestore"
#define	CFG_REGISTRYSAVE			_CFG_PARAM_TYPE"RegistrySave"
#define	CFG_PORTABLE				_CFG_PARAM_TYPE"Portable"
#define	CFG_KEEPONERROR				_CFG_PARAM_TYPE"KeepOnError"
#define	CFG_DATADIR					_CFG_PARAM_TYPE"DataDir"
#define	CFG_PORTABLEFALLBACK		_CFG_PARAM_TYPE"PortableFallback"
#define	CFG_PORTABLEAPP				_CFG_PARAM_TYPE"PortableApp"
#define	CFG_REGISTRYRESTOREPERSIST	_CFG_PARAM_TYPE"RegistryRestorePersist"
#define	CFG_PORTABLEPROFILE			_CFG_PARAM_TYPE"PortableProfile"
#define	CFG_PORTABLEEXCLUDE			_CFG_PARAM_TYPE"PortableExclude"
#define	CFG_LIVEMODE				_CFG_PARAM_TYPE"LiveMode"

/* Portable extras (1.9.0 develop) */
#define	CFG_PATHRESTORE				_CFG_PARAM_TYPE"PathRestore"
#define	CFG_LINKDIR					_CFG_PARAM_TYPE"LinkDir"
#define	CFG_REQUIREADMIN			_CFG_PARAM_TYPE"RequireAdmin"
#define	CFG_REQUIREOS				_CFG_PARAM_TYPE"RequireOS"
#define	CFG_REQUIREONLINE			_CFG_PARAM_TYPE"RequireOnline"
#define	CFG_REQUIREDOTNET			_CFG_PARAM_TYPE"RequireDotNet"
#define	CFG_REQUIREJAVA				_CFG_PARAM_TYPE"RequireJava"
#define	CFG_WAITPROCESS				_CFG_PARAM_TYPE"WaitProcess"
#define	CFG_INIWRITE				_CFG_PARAM_TYPE"IniWrite"
#define	CFG_SYSTEMREFRESH			_CFG_PARAM_TYPE"SystemRefresh"
#define	CFG_REGISTRYIMPORT			_CFG_PARAM_TYPE"RegistryImport"
#define	CFG_REGISTRYEXPORT			_CFG_PARAM_TYPE"RegistryExport"
#define	CFG_REGISTRYAPPLY			_CFG_PARAM_TYPE"RegistryApply"
#define	CFG_REGISTRYRESTORESCOPE	_CFG_PARAM_TYPE"RegistryRestoreScope"
#define	CFG_ENV					_CFG_PARAM_TYPE"Env"
#define	CFG_ENVUNSET				_CFG_PARAM_TYPE"EnvUnset"
#define	CFG_TEMPDIR					_CFG_PARAM_TYPE"TempDir"
#define	CFG_REGISTRYDELTA			_CFG_PARAM_TYPE"RegistryDelta"
#define	CFG_LOCKTIMEOUT				_CFG_PARAM_TYPE"LockTimeout"
#define	CFG_UNINSTALL			_CFG_PARAM_TYPE"Uninstall"
#define	CFG_UNINSTALLKEEPDATA	_CFG_PARAM_TYPE"UninstallKeepData"
#define	CFG_UNINSTALLNAME		_CFG_PARAM_TYPE"UninstallName"
#define	CFG_UNINSTALLPANEL		_CFG_PARAM_TYPE"UninstallControlPanel"
#define	CFG_UNINSTALLDISPLAYNAME	_CFG_PARAM_TYPE"UninstallDisplayName"
#define	CFG_UNINSTALLVERSION	_CFG_PARAM_TYPE"UninstallVersion"
#define	CFG_UNINSTALLPUBLISHER	_CFG_PARAM_TYPE"UninstallPublisher"
#define	CFG_UNINSTALLICON		_CFG_PARAM_TYPE"UninstallIcon"
#define	CFG_UNINSTALLKEY		_CFG_PARAM_TYPE"UninstallKey"

#define CFG_INSTALLSCOPE _CFG_PARAM_TYPE"InstallScope"
#define CFG_SHOWINSTALLSCOPE _CFG_PARAM_TYPE"ShowInstallScope"
#define CFG_INSTALLSCOPETITLE _CFG_PARAM_TYPE"InstallScopeTitle"
#define CFG_INSTALLSCOPETEXT _CFG_PARAM_TYPE"InstallScopeText"

#define GUIMODE_STANDARD				0
#define GUIMODE_NOCANCEL				1
#define GUIMODE_HIDDEN					2
#define GUIMODE_MAX						2

#define UISTYLE_CLASSIC					0
#define UISTYLE_WIZARD					1

#define OVERWRITE_MODE_ALL				0
#define OVERWRITE_MODE_NONE				1
#define OVERWRITE_MODE_OLDER			2
//#define OVERWRITE_MODE_CONFIRM			3
//#define OVERWRITE_MODE_CONFIRM_NEWER	4
#define OVERWRITE_MODE_MAX				2 /* current up to OVERWRITE_MODE_OLDER */
#define OVERWRITE_MODE_MASK				0x07
#define OVERWRITE_FLAG_SKIP_LOCKED		0x08


#define GUIFLAGS_TITLE_PERCENT_RIGHT	0x0001
#define GUIFLAGS_TITLE_PERCENT_NONE		0x0002
#define GUIFLAGS_PERCENT_TEXT			0x0004
#define GUIFLAGS_XPSTYLE				0x0008
#define GUIFLAGS_PERCENT_BOLD			0x0010
#define GUIFLAGS_USEICON				0x0020
#define GUIFLAGS_EXTRACT_PATH1			0x0040
#define GUIFLAGS_EXTRACT_PATH2			0x0080
#define GUIFLAGS_CONFIRM_CANCEL			0x0100
#define GUIFLAGS_NO_TITLE_ICON			0x0200
#define GUIFLAGS_EPD_USEICON			0x0400
#define GUIFLAGS_BP_MODULEICON			0x0800
#define	GUIFLAGS_BP_OKCANCEL			0x1000
#define	GUIFLAGS_NO_WIN7_PROGRESSBAR	0x2000
#define GUIFLAGS_ALLOW_AMPERSAND		0x4000
#define GUIFLAGS_MASK					0x7FFF

#define MISCFLAGS_NO_CHECK_DISK_FREE	0x0001
#define MISCFLAGS_NO_CHECK_RAM			0x0002
#define MISCFLAGS_ELEVATE				0x0004
#ifdef _SFX_USE_EARLY_PASSWORD
	#define MISCFLAGS_LATE_PASSWORD		0x0008
#endif // _SFX_USE_EARLY_PASSWORD
#define MISCFLAGS_NO_CANCELLED			0x0010
#ifdef _SFX_USE_EXTRACT_MASK
	#define MISCFLAGS_EXTRACTMASK_INVERT	0x0020
#endif // _SFX_USE_EXTRACT_MASK

#define	CFG_MOVE					_CFG_PARAM_TYPE"Move"
#define	CFG_COPY					_CFG_PARAM_TYPE"Copy"
#define	CFG_KILLPROCESS				_CFG_PARAM_TYPE"KillProcess"
#ifdef _SFX_USE_COMPRESSED_CONFIG
	#define MISCFLAGS_NO_COMPRESSED_CONFIG	0x0040
#endif // _SFX_USE_COMPRESSED_CONFIG
#ifdef _SFX_USE_SFXAPI
	#define MISCFLAGS_NO_SFXAPI			0x0080
#endif // _SFX_USE_SFXAPI
#define MISCFLAGS_NO_EXEC_ERROR_DIALOG	0x0100

#define ERRC_NONE						0
#define ERRC_GET_PATHNAME				1
#define ERRC_OPEN_ARCHIVE				2
#define ERRC_READ_CONFIG				3
#define ERRC_CONFIG_DATA				4
#define ERRC_CANCELED					5
#define ERRC_BAD_AUTOINSTALL			6
#define ERRC_NOTHING_TO_EXECUTE			7
#define ERRC_EXTRACT					8
#define ERRC_EXECUTE					9
#define ERRC_EXCEPTION					10
#define ERRC_ELEVATE					11
#define ERRC_FILEOPS					12
#define ERRC_REGISTRY					13
#define ERRC_PLATFORM					20
#define ERRC_SFXTEST					100

#define CMDLINE_SFXCONFIG			_CFG_PARAM_TYPE"sfxconfig"
#define CMDLINE_SFXVERSION			_CFG_PARAM_TYPE"sfxversion"
#define CMDLINE_SFXLANG				_CFG_PARAM_TYPE"sfxlang"
#define CMDLINE_SFXTEST				_CFG_PARAM_TYPE"sfxtest"
#define CMDLINE_SFXTESTREPORT		_CFG_PARAM_TYPE"sfxtestreport"

#ifdef _SFX_USE_TEST

	#define TSD_BEGINPROMPT			L'b'
	#define TSD_BEGINPROMPT_FORCE	L'B'
	#define TSD_CANCELPROMPT		L'c'
	#define TSD_CANCELPROMPT_FORCE	L'C'
	#define TSD_EXTRACT				L'e'
	#define TSD_EXTRACT_FORCE		L'E'
	#define TSD_FINISHMESSAGE		L'f'
	#define TSD_FINISHMESSAGE_FORCE	L'F'
	#define TSD_HELPTEXT			L'h'
	#define TSD_HELPTEXT_FORCE		L'H'
	#define TSD_EXTRACTPATH			L'p'
	#define TSD_EXTRACTPATH_FORCE	L'P'
#if defined(_SFX_USE_SFXAPI) || defined(_SFX_USE_COMPRESSED_CONFIG)
	#define TSD_SFXAPI				L's'
	#define TSD_SFXAPI_FORCE		L'S'
#endif // defined(_SFX_USE_SFXAPI) || defined(_SFX_USE_COMPRESSED_CONFIG)
	#define TSD_WARNING				L'w'
#ifdef _SFX_USE_WARNINGS
	#define TSD_WARNING_FORCE		L'W'
#endif // _SFX_USE_WARNINGS
#ifdef SFX_CRYPTO
	#define TSD_PASSWORD			L'x'
	#define TSD_PASSWORD_FORCE		L'X'
#endif // SFX_CRYPTO
	#define TSD_ERROR				L'z'
	#define TSD_ERROR_FORCE			L'Z'
	#define TSD_CONFIGWINDOWS		L'a'
	#define TSD_AUTOCLOSE			L'q'

	#define TMT_DIALOGS				1
	#define TMT_ARCHIVE				2
	#define TMT_DIALOGS_TO_STDOUT	3
	#define TMT_CHECK_CONFIG		4

#endif // _SFX_USE_TEST

#define SPECIAL_FOLDER_FORMAT			L"SfxFolder%02d"
#define SFX_STRING_FORMAT				L"SfxString%d"

#ifdef _SFX_USE_ENVIRONMENT_VARS
	#define SFX_ENV_VAR_PREFIX				L"SfxVar"
	#define SFX_ENV_VAR_SYSTEM_PLATFORM	SFX_ENV_VAR_PREFIX L"SystemPlatform"
	#define SFX_ENV_VAR_SYSTEM_LANGUAGE	SFX_ENV_VAR_PREFIX L"SystemLanguage"
	#define SFX_ENV_VAR_MODULE_PLATFORM	SFX_ENV_VAR_PREFIX L"ModulePlatform"
	#define SFX_ENV_VAR_CMDLINE_0		SFX_ENV_VAR_PREFIX L"CmdLine0"
	#define SFX_ENV_VAR_CMDLINE_1		SFX_ENV_VAR_PREFIX L"CmdLine1"
	#define SFX_ENV_VAR_CMDLINE_2		SFX_ENV_VAR_PREFIX L"CmdLine2"
	#define SFX_ENV_VAR_APIPATH			SFX_ENV_VAR_PREFIX L"ApiPath"
#endif // _SFX_USE_ENVIRONMENT_VARS



/* Custom resources IDs */
#define IDC_BANNER						3001

#define IDD_BEGINPROMT_CLASSIC          2001
#define IDD_EXTRACTPATH                 2002
#define IDD_BEGINPROMT_EXTRACTPATH      2003
#define IDD_EXTRACT                     2004
#define IDD_FINISHMESSAGE               2005
#define IDD_HELPTEXT                    2006
#define IDD_PASSWORD                    2007
#define IDD_LICENSE                     2009
#define IDD_CONTENTS                    2010
#define IDD_LANGUAGE                    2011
#if defined(_SFX_USE_SFXAPI) || defined(_SFX_USE_COMPRESSED_CONFIG)
	#define IDD_SFXAPI_PREPARE			2008
#endif // defined(_SFX_USE_SFXAPI) || defined(_SFX_USE_COMPRESSED_CONFIG)

#define SDC_ICON						1201
#define SDC_TEXT						1202
#define SDC_BUTTON1						1203
#define SDC_BUTTON2						1204
#define SDC_TEXT2						1205
#define SDC_EXTRACTPATHEDIT				1206
#define SDC_EXTRACTPATHBROWSE			1207
#define SDC_PROGRESS					1208
#define SDC_BACK						1209
#define SDC_RUNONFINISH					1210
#define SDC_HOMEPAGE					1211
#define SDC_LICENSEACCEPT				1212
#define SDC_CONTENTSLIST				1213
#define SDC_LICENSEEDIT					1214
#define SDC_README						1215
#define SDC_REBOOT						1216
#define SDC_STARTMENUEDIT				1217
#define SDC_DESKTOPSHORTCUT			1218
#define SDC_STARTMENUFOLDERCHECK	1219
#define SDC_VISITSITE				1220
#define SDC_CONFIGVIEWEDIT			1221

#define SDC_INSTALLSCOPE_USER 1222
#define SDC_INSTALLSCOPE_ALL 1223
#define SDC_DISKREQUIRED					1224
#define SDC_DISKFREE						1225
#define SDC_PASSWORDREVEAL	1226
#define SDC_COMPONENT_BASE				1300
#define SDC_COMPONENT_MAX				10
#define SDC_PASSWORDEDIT				SDC_EXTRACTPATHEDIT

#define IDC_NEXT                        SDC_BUTTON1
#define IDC_CANCEL						SDC_BUTTON2
#define IDC_BACK						SDC_BACK
#define IDC_RUN_ON_FINISH				SDC_RUNONFINISH
#define IDC_LICENSE_ACCEPT				SDC_LICENSEACCEPT
#define IDC_CONTENTS_LIST				SDC_CONTENTSLIST
#define IDC_README						SDC_README
#define IDC_REBOOT						SDC_REBOOT
#define IDC_START_MENU_EDIT				SDC_STARTMENUEDIT
#define IDC_START_MENU_FOLDER_CHECK		SDC_STARTMENUFOLDERCHECK
#define IDC_VISIT_SITE					SDC_VISITSITE
#define IDC_COMPONENT_BASE				SDC_COMPONENT_BASE

#define IDC_HOMEPAGE					SDC_HOMEPAGE
#define IDC_MAIN_TEXT					SDC_TEXT
#define IDC_EXTRA_TEXT					SDC_TEXT2
#define IDC_EXTRACT_PATH_EDIT			SDC_EXTRACTPATHEDIT
#define IDC_EXTRACT_PATH_BROWSE			SDC_EXTRACTPATHBROWSE


#endif // _7ZSFXMOD_H_INCLUDED_
