/* afxres.h compatibility shim for builds without MFC.
   Provides the few resource IDs the module dialogs rely on. */
#ifndef _AFXRES_H_SHIM_
#define _AFXRES_H_SHIM_
#include <windows.h>
#ifndef IDC_STATIC
#define IDC_STATIC (-1)
#endif
#ifndef IDOK
#define IDOK 1
#endif
#ifndef IDCANCEL
#define IDCANCEL 2
#endif
#endif
