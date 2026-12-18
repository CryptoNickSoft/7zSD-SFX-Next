/*---------------------------------------------------------------------------*/
/* File:        archive.cpp                                                  */
/* Created:     Sat, 05 Mar 2016 22:41:49 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Last update: Fri, 01 Apr 2016 19:54:56 GMT                                */
/*              by Oleg N. Scherbakov, mailto:oleg@7zsfx.info                */
/* Revision:    27                                                           */
/*---------------------------------------------------------------------------*/
#include "stdafx.h"
#include "7zSfxModInt.h"

#ifdef SFX_CRYPTO
	bool		CSfxArchive::CPassword::m_fPasswordDefined = false;
	bool		CSfxArchive::CPassword::m_fPasswordUsed = false;
	CSfxStringU	CSfxArchive::CPassword::m_strPassword;
	int			CSfxArchive::CPassword::m_nAttempts = 0;
	bool		CSfxArchive::CPassword::m_fAuthorCodeDefined = false;
	CSfxStringU	CSfxArchive::CPassword::m_strAuthorCode;
	bool		CSfxArchive::CPassword::m_fDeferPrompt = false;
	bool		CSfxArchive::CPassword::m_fPromptDeferred = false;
	bool		CSfxArchive::CPassword::m_fWrongPassword = false;
	CSfxArchive::CPassword::ValidateProc CSfxArchive::CPassword::m_pfnValidate = NULL;

	STDMETHODIMP CSfxArchive::CPassword::SetTotal(const UInt64 *files, const UInt64 *bytes) { return S_OK; }
	STDMETHODIMP CSfxArchive::CPassword::SetCompleted(const UInt64 *files, const UInt64 *bytes) { return S_OK; }
	HRESULT CSfxArchive::CPassword::GetTextPassword(BSTR *password)
	{
		if( IsDefined() != false )
		{
			m_fPasswordUsed = true; // 7-Zip asks only for an encrypted archive
			return StringToBstr(Get(), password);
		}
		/* password from SfxAuthor code (as in the original module) */
		if( IsAuthorCodeDefined() != false )
		{
			m_fPasswordUsed = true;
			return StringToBstr((LPCWSTR)m_strAuthorCode, password);
		}
		if( m_fDeferPrompt != false )
		{
			// encrypted header: the prompt is shown later by the wizard,
			// right before the archive contents / destination folder step
			m_fPromptDeferred = true;
			return E_FAIL;
		}
		if( ((MiscFlags&MISCFLAGS_LATE_PASSWORD) == 0 && ShowDialog() != FALSE) )
			return StringToBstr(Get(), password);
		return E_FAIL;
	}
	BOOL CSfxArchive::CPassword::ShowDialog()
	{
		CSfxDialog_Password	passwdDialog;
		LPCWSTR pwd_text;
		if( m_fWrongPassword != false )
		{
			pwd_text = GetLanguageString(STR_PASSWORD_WRONG);
			m_fWrongPassword = false;
		}
		else
			pwd_text = (lpwszPasswordText != NULL) ? lpwszPasswordText : GetLanguageString(STR_PASSWORD_TEXT);
		if( passwdDialog.Show( SD_OKCANCEL, lpwszPasswordTitle, pwd_text, hwndExtractDlg ) != FALSE )
		{
			Set( passwdDialog.GetPassword() );
			return TRUE;
		}
		m_nAttempts++;
		return FALSE;
	}
#endif // SFX_CRYPTO

CSfxArchive::CSfxArchive()
{
	m_streamSpec = new CSfxInStream;
	m_stream = m_streamSpec;
	m_handler = new NArchive::N7z::CHandler;
	m_lpwszBatchInstall = L"\0";
	m_fUseAutoInstall = m_fAssumeYes = m_fNoRun = false;
}

UInt32 CSfxArchive::GetItemsCount()
{
	UInt32 num = 0;
	m_handler->GetNumberOfItems(&num);
	return num;
}

bool CSfxArchive::Init( LPCWSTR lpwszFileName )
{
	CSfxStringU longName = lpwszFileName;
	SfxMakeLongPath( longName, strSfxFolder );
	if( GetItemsCount() == 0 && m_streamSpec->GetStreamsCount() == 0 )
	{
		m_streamSpec->Seek( 0, STREAM_SEEK_SET, NULL );
		if( m_streamSpec->Open((LPCWSTR)longName) == false )
			return false;
	}

	return true;
}

bool CSfxArchive::Reopen( LPCWSTR lpwszFileName )
{
	CSfxStringU longName = lpwszFileName;
	SfxMakeLongPath( longName, strSfxFolder );
	m_streamSpec->Seek( 0, STREAM_SEEK_SET, NULL );
	if( m_streamSpec->Open((LPCWSTR)longName) == false )
		return false;
	return true;
}

bool CSfxArchive::IsEncrypted()
{
	UInt32 num = GetItemsCount();
	for( UInt32 i = 0; i < num; i++ )
	{
		NWindows::NCOM::CPropVariant prop;
		if( GetProperty( i, kpidEncrypted, &prop ) == S_OK && prop.vt == VT_BOOL &&
				prop.boolVal != VARIANT_FALSE )
			return true;
	}
	return false;
}

#ifdef SFX_CRYPTO
	STDMETHODIMP CSfxArchive::CPasswordCheck::SetTotal(UInt64 size) { return S_OK; }
	STDMETHODIMP CSfxArchive::CPasswordCheck::SetCompleted(const UInt64 *completeValue) { return S_OK; }
	STDMETHODIMP CSfxArchive::CPasswordCheck::GetStream(UInt32 index, ISequentialOutStream **outStream, Int32 askExtractMode)
	{
		*outStream = NULL;
		return S_OK;
	}
	STDMETHODIMP CSfxArchive::CPasswordCheck::PrepareOperation(Int32 askExtractMode) { return S_OK; }
	STDMETHODIMP CSfxArchive::CPasswordCheck::SetOperationResult(Int32 resultEOperationResult)
	{
		if( resultEOperationResult != NArchive::NExtract::NOperationResult::kOK )
			return E_FAIL;
		return S_OK;
	}

	// Data-encrypted archive with a readable header: Open() succeeds without a
	// password, so a wrong password is only noticed at extraction. Decode the
	// first encrypted file in test mode to validate the password right away.
	bool CSfxArchive::CheckPassword()
	{
		UInt32 testIndex = (UInt32)-1;
		UInt32 num = GetItemsCount();
		for( UInt32 i = 0; i < num; i++ )
		{
			NWindows::NCOM::CPropVariant prop;
			if( GetProperty( i, kpidEncrypted, &prop ) != S_OK || prop.vt != VT_BOOL ||
					prop.boolVal == VARIANT_FALSE )
				continue;
			NWindows::NCOM::CPropVariant propIsDir;
			if( GetProperty( i, kpidIsDir, &propIsDir ) == S_OK && propIsDir.vt == VT_BOOL &&
					propIsDir.boolVal != VARIANT_FALSE )
				continue;
			testIndex = i;
			break;
		}
		if( testIndex == (UInt32)-1 )
			return true;
		CMyComPtr<IArchiveExtractCallback> callback = new CPasswordCheck;
		return m_handler->Extract( &testIndex, 1, true, callback ) == S_OK;
	}
#endif // SFX_CRYPTO

bool CSfxArchive::Open()
{
	HRESULT	result;

	if( GetItemsCount() > 0 )
		return true;

#ifdef SFX_CRYPTO
	// keep the callback alive: the handler stores it by CMyComPtr, but the
	// raw pointer must be released (audit: memory leak on every Open)
	CMyComPtr<IArchiveOpenCallback> passwordCallback = new CSfxArchive::CPassword;
	m_stream->Seek( 0, STREAM_SEEK_SET, NULL );
	result = m_handler->Open( m_stream, &kMaxCheckStartPosition, passwordCallback );
#else
	result = m_handler->Open( m_stream, &kMaxCheckStartPosition, NULL );
#endif // SFX_CRYPTO
	if( result == S_OK )
		return true;
	return false;
}

void CSfxArchive::Close()
{
	m_handler->Close();
}

UInt32 CSfxArchive::GetStreamsCount()
{
#ifdef SFX_VOLUMES
	return m_streamSpec->GetStreamsCount();
#else
	return 1;
#endif
}

LPCWSTR CSfxArchive::GetVolumeError()
{
#ifdef SFX_VOLUMES
	return m_streamSpec->GetVolumeError();
#else
	return L"";
#endif
}

#ifdef _SFX_USE_COMPRESSED_CONFIG
bool CSfxArchive::LoadAndParseCompressedConfig()
{
	if( (MiscFlags&MISCFLAGS_NO_COMPRESSED_CONFIG) != 0 || CSfxArchive::CPassword::GetAttempts() > 0 || Open() == false )
		return false;
	UInt32 i, j, num_items = GetItemsCount();
	UInt32 * indices = new UInt32[num_items];
	for( i = j = 0; i < num_items; i++ )
	{
		if( IsSfxApiConfig(i) != false )
			indices[j++] = i;
	}
	if( j == 0 )
	{
		delete [] indices;
		return false;
	}
	CSfxArchive::CCompressedConfig * config = new CSfxArchive::CCompressedConfig;
	CMyComPtr<IArchiveExtractCallback>	callback(config);
	SetOperationBegin();
	if( m_handler->Extract( indices, j, false, callback ) != S_OK || config->GetSize() == 0 )
	{
		delete [] indices;
		return false;
	}
	delete [] indices;
	return true;
}
#endif // _SFX_USE_COMPRESSED_CONFIG