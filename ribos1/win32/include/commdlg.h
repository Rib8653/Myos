/* RibOS - common dialogs (comdlg32.dll): Open, Save As and Color. */
#pragma once
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef WINCOMMDLGAPI
#define WINCOMMDLGAPI DECLSPEC_IMPORT
#endif

typedef UINT_PTR (CALLBACK *LPOFNHOOKPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct {
    DWORD lStructSize; HWND hwndOwner; HINSTANCE hInstance; LPCSTR lpstrFilter; LPSTR lpstrCustomFilter;
    DWORD nMaxCustFilter, nFilterIndex; LPSTR lpstrFile; DWORD nMaxFile; LPSTR lpstrFileTitle; DWORD nMaxFileTitle;
    LPCSTR lpstrInitialDir, lpstrTitle; DWORD Flags; WORD nFileOffset, nFileExtension; LPCSTR lpstrDefExt;
    LPARAM lCustData; LPOFNHOOKPROC lpfnHook; LPCSTR lpTemplateName; void *pvReserved; DWORD dwReserved, FlagsEx;
} OPENFILENAMEA, *LPOPENFILENAMEA;
typedef struct {
    DWORD lStructSize; HWND hwndOwner; HINSTANCE hInstance; LPCWSTR lpstrFilter; LPWSTR lpstrCustomFilter;
    DWORD nMaxCustFilter, nFilterIndex; LPWSTR lpstrFile; DWORD nMaxFile; LPWSTR lpstrFileTitle; DWORD nMaxFileTitle;
    LPCWSTR lpstrInitialDir, lpstrTitle; DWORD Flags; WORD nFileOffset, nFileExtension; LPCWSTR lpstrDefExt;
    LPARAM lCustData; LPOFNHOOKPROC lpfnHook; LPCWSTR lpTemplateName; void *pvReserved; DWORD dwReserved, FlagsEx;
} OPENFILENAMEW, *LPOPENFILENAMEW;
#define OFN_READONLY         0x00000001
#define OFN_OVERWRITEPROMPT  0x00000002
#define OFN_HIDEREADONLY     0x00000004
#define OFN_NOCHANGEDIR      0x00000008
#define OFN_PATHMUSTEXIST    0x00000800
#define OFN_FILEMUSTEXIST    0x00001000
#define OFN_CREATEPROMPT     0x00002000
#define OFN_EXPLORER         0x00080000

typedef struct {
    DWORD lStructSize; HWND hwndOwner; HWND hInstance; COLORREF rgbResult; COLORREF *lpCustColors; DWORD Flags;
    LPARAM lCustData; LPOFNHOOKPROC lpfnHook; LPCSTR lpTemplateName;
} CHOOSECOLORA, *LPCHOOSECOLORA;
typedef CHOOSECOLORA CHOOSECOLORW, *LPCHOOSECOLORW;
#define CC_RGBINIT  0x00000001
#define CC_FULLOPEN 0x00000002

WINCOMMDLGAPI BOOL  WINAPI GetOpenFileNameA(LPOPENFILENAMEA ofn);
WINCOMMDLGAPI BOOL  WINAPI GetOpenFileNameW(LPOPENFILENAMEW ofn);
WINCOMMDLGAPI BOOL  WINAPI GetSaveFileNameA(LPOPENFILENAMEA ofn);
WINCOMMDLGAPI BOOL  WINAPI GetSaveFileNameW(LPOPENFILENAMEW ofn);
WINCOMMDLGAPI BOOL  WINAPI ChooseColorA(LPCHOOSECOLORA cc);
WINCOMMDLGAPI BOOL  WINAPI ChooseColorW(LPCHOOSECOLORW cc);
WINCOMMDLGAPI DWORD WINAPI CommDlgExtendedError(void);
WINCOMMDLGAPI short WINAPI GetFileTitleA(LPCSTR file, LPSTR title, WORD n);
#ifdef UNICODE
#define OPENFILENAME OPENFILENAMEW
#define GetOpenFileName GetOpenFileNameW
#define GetSaveFileName GetSaveFileNameW
#define ChooseColor ChooseColorW
#else
#define OPENFILENAME OPENFILENAMEA
#define GetOpenFileName GetOpenFileNameA
#define GetSaveFileName GetSaveFileNameA
#define ChooseColor ChooseColorA
#endif

#ifdef __cplusplus
}
#endif
