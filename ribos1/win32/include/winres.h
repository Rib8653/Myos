/* RibOS - the constants resource scripts (.rc) use, for llvm-rc or rc.exe.
 * Include this, not windows.h, from a .rc file. */
#pragma once

#define WS_OVERLAPPED   0x00000000L
#define WS_POPUP        0x80000000L
#define WS_CHILD        0x40000000L
#define WS_VISIBLE      0x10000000L
#define WS_DISABLED     0x08000000L
#define WS_CAPTION      0x00C00000L
#define WS_BORDER       0x00800000L
#define WS_VSCROLL      0x00200000L
#define WS_HSCROLL      0x00100000L
#define WS_SYSMENU      0x00080000L
#define WS_THICKFRAME   0x00040000L
#define WS_GROUP        0x00020000L
#define WS_TABSTOP      0x00010000L
#define WS_MINIMIZEBOX  0x00020000L
#define WS_MAXIMIZEBOX  0x00010000L

#define DS_SETFONT      0x40L
#define DS_MODALFRAME   0x80L
#define DS_CENTER       0x0800L
#define DS_SHELLFONT    (DS_SETFONT | 0x0008L)

#define BS_PUSHBUTTON     0x0L
#define BS_DEFPUSHBUTTON  0x1L
#define BS_CHECKBOX       0x2L
#define BS_AUTOCHECKBOX   0x3L
#define BS_RADIOBUTTON    0x4L
#define BS_AUTORADIOBUTTON 0x9L
#define BS_GROUPBOX       0x7L

#define ES_LEFT         0x0000L
#define ES_MULTILINE    0x0004L
#define ES_AUTOHSCROLL  0x0080L
#define ES_AUTOVSCROLL  0x0040L
#define ES_WANTRETURN   0x1000L
#define ES_NUMBER       0x2000L

#define SS_LEFT         0x0L
#define SS_CENTER       0x1L
#define SS_RIGHT        0x2L

#define LBS_NOTIFY      0x0001L
#define LBS_SORT        0x0002L

#define IDOK     1
#define IDCANCEL 2
#define IDC_STATIC (-1)

#define VK_F1     0x70
#define VK_DELETE 0x2E
