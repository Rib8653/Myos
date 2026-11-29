/* RibOS - common controls (comctl32.dll): progress bars, trackbars and
 * status bars. Call InitCommonControls or InitCommonControlsEx first. */
#pragma once
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef WINCOMMCTRLAPI
#define WINCOMMCTRLAPI DECLSPEC_IMPORT
#endif

typedef struct { DWORD dwSize, dwICC; } INITCOMMONCONTROLSEX, *LPINITCOMMONCONTROLSEX;
#define ICC_PROGRESS_CLASS 0x00000020
#define ICC_BAR_CLASSES    0x00000004
#define ICC_WIN95_CLASSES  0x000000FF
#define ICC_STANDARD_CLASSES 0x00004000

#define PROGRESS_CLASSA   "msctls_progress32"
#define TRACKBAR_CLASSA   "msctls_trackbar32"
#define STATUSCLASSNAMEA  "msctls_statusbar32"
#define PROGRESS_CLASS    PROGRESS_CLASSA
#define TRACKBAR_CLASS    TRACKBAR_CLASSA
#define STATUSCLASSNAME   STATUSCLASSNAMEA

/* progress bars */
#define PBM_SETRANGE    (WM_USER + 1)
#define PBM_SETPOS      (WM_USER + 2)
#define PBM_DELTAPOS    (WM_USER + 3)
#define PBM_SETSTEP     (WM_USER + 4)
#define PBM_STEPIT      (WM_USER + 5)
#define PBM_SETRANGE32  (WM_USER + 6)
#define PBM_GETRANGE    (WM_USER + 7)
#define PBM_GETPOS      (WM_USER + 8)
#define PBM_SETBARCOLOR (WM_USER + 9)
#define PBS_SMOOTH      0x01
#define CLR_DEFAULT     0xFF000000L

/* trackbars: they tell their parent with WM_HSCROLL (TB_* in LOWORD(wParam)) */
#define TBM_GETPOS       (WM_USER)
#define TBM_GETRANGEMIN  (WM_USER + 1)
#define TBM_GETRANGEMAX  (WM_USER + 2)
#define TBM_SETPOS       (WM_USER + 5)
#define TBM_SETRANGE     (WM_USER + 6)
#define TBM_SETRANGEMIN  (WM_USER + 7)
#define TBM_SETRANGEMAX  (WM_USER + 8)
#define TBM_SETTICFREQ   (WM_USER + 20)
#define TBM_SETPAGESIZE  (WM_USER + 21)
#define TB_LINEUP        0
#define TB_LINEDOWN      1
#define TB_PAGEUP        2
#define TB_PAGEDOWN      3
#define TB_THUMBPOSITION 4
#define TB_THUMBTRACK    5
#define TB_TOP           6
#define TB_BOTTOM        7
#define TB_ENDTRACK      8
#define TBS_AUTOTICKS    0x0001
#define TBS_HORZ         0x0000

/* status bars: they put themselves at the bottom of their parent on WM_SIZE */
#define SB_SETTEXTA   (WM_USER + 1)
#define SB_GETTEXTA   (WM_USER + 2)
#define SB_SETPARTS   (WM_USER + 4)
#define SB_SETTEXTW   (WM_USER + 11)
#define SB_SIMPLE     (WM_USER + 9)
#ifdef UNICODE
#define SB_SETTEXT SB_SETTEXTW
#else
#define SB_SETTEXT SB_SETTEXTA
#endif
#define SBARS_SIZEGRIP 0x0100

WINCOMMCTRLAPI void WINAPI InitCommonControls(void);
WINCOMMCTRLAPI BOOL WINAPI InitCommonControlsEx(const INITCOMMONCONTROLSEX *icc);
WINCOMMCTRLAPI HWND WINAPI CreateStatusWindowA(LONG style, LPCSTR text, HWND parent, UINT id);

#ifdef __cplusplus
}
#endif
