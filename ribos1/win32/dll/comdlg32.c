/* RibOS - comdlg32.dll: the Open, Save As and Color dialogs. Each is an
 * ordinary dialog box, its template built in memory and run with
 * DialogBoxIndirectParam, so it looks and behaves like any other. */
#define WINCOMMDLGAPI __declspec(dllexport)
#include "w32.h"
#include <commdlg.h>

static DWORD last_error;
EXPORT DWORD WINAPI CommDlgExtendedError(void) { return last_error; }

/* ---- building a dialog template ------------------------------------------------------------ */

typedef struct { WORD buf[2048] __attribute__((aligned(4))); int n; WORD *count; } tpl_t;

static void put_w(tpl_t *t, WORD v) { if (t->n < 2048) t->buf[t->n++] = v; }
static void put_dw(tpl_t *t, DWORD v) { put_w(t, (WORD)v); put_w(t, (WORD)(v >> 16)); }
static void put_s(tpl_t *t, const char *s)
{
    WCHAR w[256];
    int n = w_from_utf8(s, -1, w, 256);
    for (int i = 0; i < n; i++)
        put_w(t, w[i]);
    put_w(t, 0);
}
static void align(tpl_t *t) { if (t->n & 1) put_w(t, 0); }

static void tpl_begin(tpl_t *t, const char *title, int cx, int cy)
{
    t->n = 0;
    put_dw(t, WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME);
    put_dw(t, 0);
    t->count = &t->buf[t->n];
    put_w(t, 0);                                /* items: counted as they're added */
    put_w(t, 0); put_w(t, 0); put_w(t, (WORD)cx); put_w(t, (WORD)cy);
    put_w(t, 0);                                /* no menu */
    put_w(t, 0);                                /* the standard class */
    put_s(t, title);
}

/* a control: cls is a class number (0x80 button ... 0x85 combo box) */
static void tpl_item(tpl_t *t, WORD cls, const char *text, WORD id, DWORD style, int x, int y, int cx, int cy)
{
    align(t);
    if (t->n & 1)
        put_w(t, 0);
    while ((uintptr_t)&t->buf[t->n] & 3)
        put_w(t, 0);
    put_dw(t, style | WS_CHILD | WS_VISIBLE);
    put_dw(t, 0);
    put_w(t, (WORD)x); put_w(t, (WORD)y); put_w(t, (WORD)cx); put_w(t, (WORD)cy);
    put_w(t, id);
    put_w(t, 0xFFFF);
    put_w(t, cls);
    put_s(t, text);
    put_w(t, 0);                                /* no creation data */
    (*t->count)++;
}

/* ---- Open and Save As ---------------------------------------------------------------------- */

enum { ID_FOLDER = 100, ID_LIST, ID_NAME, ID_TYPE };

typedef struct {
    OPENFILENAMEA *o;
    BOOL save;
    char dir[260];                              /* a Windows path: "C:\Documents" */
    char filters[16][2][128];                   /* description, patterns */
    int nfilters, filter;
    char result[260];
} fdlg_t;

/* does name match one of the patterns ("*.txt;*.text")? */
static BOOL wild(const char *p, const char *s)
{
    if (!*p)
        return !*s;
    if (*p == '*')
        return wild(p + 1, s) || (*s && wild(p, s + 1));
    if (*p == '?' ? *s != 0 : w_tolower(*p) == w_tolower(*s))
        return wild(p + 1, s + 1);
    return FALSE;
}
static BOOL matches(const char *patterns, const char *name)
{
    char one[128];
    for (const char *p = patterns; *p;) {
        int n = 0;
        while (*p && *p != ';' && n < 127)
            one[n++] = *p++;
        one[n] = 0;
        if (*p == ';')
            p++;
        while (one[0] == ' ')
            w_memcpy(one, one + 1, n--);
        if (wild(one, name))
            return TRUE;
    }
    return !patterns[0];
}

static void fill_list(HWND d, fdlg_t *f)
{
    SetDlgItemTextA(d, ID_FOLDER, f->dir);
    SendDlgItemMessageA(d, ID_LIST, LB_RESETCONTENT, 0, 0);
    if (w_strlen(f->dir) > 3)                   /* not at C:\ */
        SendDlgItemMessageA(d, ID_LIST, LB_ADDSTRING, 0, (LPARAM)"[..]");
    char pattern[300];
    w_snprintf(pattern, sizeof pattern, "%s\\*", f->dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    const char *pat = f->nfilters ? f->filters[f->filter][1] : "*";
    char item[300];
    /* folders first, then the files the filter lets through */
    for (int pass = 0; pass < 2; pass++) {
        if (pass)
            h = FindFirstFileA(pattern, &fd);
        do {
            BOOL dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (fd.cFileName[0] == '.' || fd.cFileName[0] == '$' || dir != !pass)
                continue;
            if (dir)
                w_snprintf(item, sizeof item, "[%s]", fd.cFileName);
            else if (matches(pat, fd.cFileName))
                w_strncpy0(item, fd.cFileName, sizeof item);
            else
                continue;
            SendDlgItemMessageA(d, ID_LIST, LB_ADDSTRING, 0, (LPARAM)item);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
}

static void go_into(HWND d, fdlg_t *f, const char *name)
{
    if (!w_stricmp(name, "..")) {
        int n = w_strlen(f->dir);
        while (n > 2 && f->dir[n - 1] != '\\')
            n--;
        f->dir[n > 3 ? n - 1 : 3] = 0;
    } else {
        int n = w_strlen(f->dir);
        w_snprintf(f->dir + n, sizeof f->dir - n, "%s%s", f->dir[n - 1] == '\\' ? "" : "\\", name);
    }
    fill_list(d, f);
}

static BOOL is_folder(const char *path)
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static BOOL finish(HWND d, fdlg_t *f)
{
    char name[260];
    GetDlgItemTextA(d, ID_NAME, name, sizeof name);
    if (!name[0])
        return FALSE;
    char path[520];
    if (name[1] == ':' || name[0] == '\\')
        w_strncpy0(path, name, sizeof path);
    else
        w_snprintf(path, sizeof path, "%s%s%s", f->dir, f->dir[w_strlen(f->dir) - 1] == '\\' ? "" : "\\", name);
    if (is_folder(path)) {                      /* a folder typed in: go there */
        w_strncpy0(f->dir, path, sizeof f->dir);
        SetDlgItemTextA(d, ID_NAME, "");
        fill_list(d, f);
        return FALSE;
    }
    const char *base = path;
    for (const char *p = path; *p; p++)
        if (*p == '\\')
            base = p + 1;
    BOOL has_ext = FALSE;
    for (const char *p = base; *p; p++)
        if (*p == '.')
            has_ext = TRUE;
    if (!has_ext && f->o->lpstrDefExt && f->o->lpstrDefExt[0]) {
        int n = w_strlen(path);
        w_snprintf(path + n, sizeof path - n, ".%s", f->o->lpstrDefExt);
    }
    BOOL exists = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
    if (!f->save && !exists && (f->o->Flags & OFN_FILEMUSTEXIST)) {
        char m[600];
        w_snprintf(m, sizeof m, "%s\nFile not found.\nCheck the file name and try again.", path);
        MessageBoxA(d, m, "Open", MB_OK | MB_ICONWARNING);
        return FALSE;
    }
    if (f->save && exists && (f->o->Flags & OFN_OVERWRITEPROMPT)) {
        char m[600];
        w_snprintf(m, sizeof m, "%s already exists.\nDo you want to replace it?", base);
        if (MessageBoxA(d, m, "Confirm Save As", MB_YESNO | MB_ICONWARNING) != IDYES)
            return FALSE;
    }
    w_strncpy0(f->result, path, sizeof f->result);
    return TRUE;
}

static INT_PTR CALLBACK file_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    fdlg_t *f = (fdlg_t *)GetWindowLongPtrA(d, DWLP_USER);
    switch (msg) {
    case WM_INITDIALOG:
        f = (fdlg_t *)lp;
        SetWindowLongPtrA(d, DWLP_USER, lp);
        for (int i = 0; i < f->nfilters; i++)
            SendDlgItemMessageA(d, ID_TYPE, CB_ADDSTRING, 0, (LPARAM)f->filters[i][0]);
        SendDlgItemMessageA(d, ID_TYPE, CB_SETCURSEL, f->filter, 0);
        if (f->o->lpstrFile && f->o->lpstrFile[0]) {
            const char *base = f->o->lpstrFile;
            for (const char *p = f->o->lpstrFile; *p; p++)
                if (*p == '\\')
                    base = p + 1;
            SetDlgItemTextA(d, ID_NAME, base);
        }
        fill_list(d, f);
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_LIST: {
            int i = (int)SendDlgItemMessageA(d, ID_LIST, LB_GETCURSEL, 0, 0);
            char item[300];
            if (i < 0 || SendDlgItemMessageA(d, ID_LIST, LB_GETTEXT, i, (LPARAM)item) <= 0)
                break;
            BOOL folder = item[0] == '[';
            if (folder) {
                item[w_strlen(item) - 1] = 0;
                if (HIWORD(wp) == 2)            /* LBN_DBLCLK: open the folder */
                    go_into(d, f, item + 1);
            } else {
                SetDlgItemTextA(d, ID_NAME, item);
                if (HIWORD(wp) == 2 && finish(d, f))
                    EndDialog(d, IDOK);
            }
            break;
        }
        case ID_TYPE:
            if (HIWORD(wp) == 1) {              /* CBN_SELCHANGE */
                f->filter = (int)SendDlgItemMessageA(d, ID_TYPE, CB_GETCURSEL, 0, 0);
                fill_list(d, f);
            }
            break;
        case IDOK:
            if (finish(d, f))
                EndDialog(d, IDOK);
            break;
        case IDCANCEL:
            EndDialog(d, IDCANCEL);
            break;
        }
        return TRUE;
    }
    return FALSE;
}

static BOOL file_dialog(OPENFILENAMEA *o, BOOL save)
{
    last_error = 0;
    fdlg_t *f = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *f);
    if (!f)
        return FALSE;
    f->o = o;
    f->save = save;
    /* the filters: "Text files\0*.txt\0All files\0*.*\0\0" */
    for (const char *p = o->lpstrFilter; p && *p && f->nfilters < 16;) {
        w_strncpy0(f->filters[f->nfilters][0], p, 128);
        p += w_strlen(p) + 1;
        if (!*p)
            break;
        w_strncpy0(f->filters[f->nfilters][1], p, 128);
        p += w_strlen(p) + 1;
        f->nfilters++;
    }
    f->filter = o->nFilterIndex >= 1 && (int)o->nFilterIndex <= f->nfilters ? (int)o->nFilterIndex - 1 : 0;
    /* where to start: the file's folder, the initial folder, Documents, or the current folder */
    if (o->lpstrFile && o->lpstrFile[0] && (o->lpstrFile[1] == ':' || o->lpstrFile[0] == '\\')) {
        w_strncpy0(f->dir, o->lpstrFile, sizeof f->dir);
        int n = w_strlen(f->dir);
        while (n > 0 && f->dir[n - 1] != '\\')
            n--;
        f->dir[n > 3 ? n - 1 : 3] = 0;
    } else if (o->lpstrInitialDir && o->lpstrInitialDir[0]) {
        w_strncpy0(f->dir, o->lpstrInitialDir, sizeof f->dir);
    } else if (is_folder("C:\\Documents")) {
        w_strncpy0(f->dir, "C:\\Documents", sizeof f->dir);
    } else {
        GetCurrentDirectoryA(sizeof f->dir, f->dir);
    }
    if (!is_folder(f->dir))
        w_strncpy0(f->dir, "C:\\", sizeof f->dir);

    tpl_t t;
    const char *title = o->lpstrTitle ? o->lpstrTitle : save ? "Save As" : "Open";
    tpl_begin(&t, title, 280, 186);
    tpl_item(&t, 0x82, "Look in:", (WORD)-1, 0, 8, 8, 40, 10);
    tpl_item(&t, 0x82, "", ID_FOLDER, 0, 50, 8, 222, 10);
    tpl_item(&t, 0x83, "", ID_LIST, WS_BORDER | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY, 8, 22, 264, 100);
    tpl_item(&t, 0x82, "File name:", (WORD)-1, 0, 8, 130, 50, 10);
    tpl_item(&t, 0x81, "", ID_NAME, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 62, 128, 150, 13);
    tpl_item(&t, 0x82, save ? "Save as type:" : "Files of type:", (WORD)-1, 0, 8, 148, 52, 10);
    tpl_item(&t, 0x85, "", ID_TYPE, WS_TABSTOP | CBS_DROPDOWNLIST, 62, 146, 150, 13);
    tpl_item(&t, 0x80, save ? "Save" : "Open", IDOK, WS_TABSTOP | BS_DEFPUSHBUTTON, 220, 128, 52, 14);
    tpl_item(&t, 0x80, "Cancel", IDCANCEL, WS_TABSTOP, 220, 146, 52, 14);
    INT_PTR r = DialogBoxIndirectParamA(NULL, (LPCDLGTEMPLATEA)t.buf, o->hwndOwner, file_proc, (LPARAM)f);
    BOOL ok = r == IDOK;
    if (ok) {
        int n = w_strlen(f->result);
        if (!o->lpstrFile || (DWORD)n + 1 > o->nMaxFile) {
            last_error = 0x3003;                /* FNERR_BUFFERTOOSMALL */
            ok = FALSE;
        } else {
            w_memcpy(o->lpstrFile, f->result, n + 1);
            int base = 0, ext = 0;
            for (int i = 0; i < n; i++) {
                if (f->result[i] == '\\')
                    base = i + 1, ext = 0;
                if (f->result[i] == '.')
                    ext = i + 1;
            }
            o->nFileOffset = (WORD)base;
            o->nFileExtension = (WORD)(ext ? ext : n);
            o->nFilterIndex = f->filter + 1;
            if (o->lpstrFileTitle && o->nMaxFileTitle)
                w_strncpy0(o->lpstrFileTitle, f->result + base, o->nMaxFileTitle);
        }
    }
    HeapFree(GetProcessHeap(), 0, f);
    return ok;
}

EXPORT BOOL WINAPI GetOpenFileNameA(LPOPENFILENAMEA o) { return file_dialog(o, FALSE); }
EXPORT BOOL WINAPI GetSaveFileNameA(LPOPENFILENAMEA o) { return file_dialog(o, TRUE); }

/* the W forms: copy the strings across and back */
static BOOL file_dialog_w(LPOPENFILENAMEW w, BOOL save)
{
    OPENFILENAMEA a;
    w_memcpy(&a, w, sizeof a);
    static char filter[2048], file[520], title[128], initial[260], defext[16], ftitle[260];
    int n = 0;
    for (const WCHAR *p = w->lpstrFilter; p && *p && n < 2000;) {
        int len = w_wcslen(p);
        n += w_to_utf8(p, len, filter + n, sizeof filter - n) + 1;
        p += len + 1;
    }
    filter[n] = 0;
    a.lpstrFilter = w->lpstrFilter ? filter : NULL;
    file[0] = 0;
    if (w->lpstrFile)
        w_to_utf8(w->lpstrFile, -1, file, sizeof file);
    a.lpstrFile = file;
    a.nMaxFile = sizeof file;
    a.lpstrTitle = w->lpstrTitle ? (w_to_utf8(w->lpstrTitle, -1, title, sizeof title), title) : NULL;
    a.lpstrInitialDir = w->lpstrInitialDir ? (w_to_utf8(w->lpstrInitialDir, -1, initial, sizeof initial), initial) : NULL;
    a.lpstrDefExt = w->lpstrDefExt ? (w_to_utf8(w->lpstrDefExt, -1, defext, sizeof defext), defext) : NULL;
    a.lpstrFileTitle = w->lpstrFileTitle ? ftitle : NULL;
    a.nMaxFileTitle = sizeof ftitle;
    if (!file_dialog(&a, save))
        return FALSE;
    if (w_strlen(file) + 1 > (int)w->nMaxFile) {
        last_error = 0x3003;
        return FALSE;
    }
    w_from_utf8(file, -1, w->lpstrFile, w->nMaxFile);
    if (w->lpstrFileTitle && w->nMaxFileTitle)
        w_from_utf8(ftitle, -1, w->lpstrFileTitle, w->nMaxFileTitle);
    w->nFileOffset = a.nFileOffset;               /* ASCII names: the same offsets */
    w->nFileExtension = a.nFileExtension;
    w->nFilterIndex = a.nFilterIndex;
    return TRUE;
}
EXPORT BOOL WINAPI GetOpenFileNameW(LPOPENFILENAMEW o) { return file_dialog_w(o, FALSE); }
EXPORT BOOL WINAPI GetSaveFileNameW(LPOPENFILENAMEW o) { return file_dialog_w(o, TRUE); }

EXPORT short WINAPI GetFileTitleA(LPCSTR file, LPSTR title, WORD n)
{
    const char *base = file;
    for (const char *p = file; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':')
            base = p + 1;
    int len = w_strlen(base) + 1;
    if (!title || n < len)
        return (short)len;
    w_memcpy(title, base, len);
    return 0;
}

/* ---- Color ------------------------------------------------------------------------------------ */

static const struct { const char *name; COLORREF c; } colours[] = {
    { "Black", RGB(0, 0, 0) },          { "White", RGB(255, 255, 255) },     { "Grey", RGB(128, 128, 128) },
    { "Silver", RGB(192, 192, 192) },   { "Red", RGB(232, 17, 35) },         { "Dark red", RGB(128, 0, 0) },
    { "Orange", RGB(255, 140, 0) },     { "Yellow", RGB(255, 241, 0) },      { "Green", RGB(16, 124, 16) },
    { "Lime", RGB(0, 204, 106) },       { "Teal", RGB(0, 128, 128) },        { "Blue", RGB(0, 120, 215) },
    { "Navy", RGB(0, 32, 96) },         { "Purple", RGB(136, 23, 152) },     { "Pink", RGB(227, 0, 140) },
    { "Brown", RGB(121, 85, 72) },
};
#define NCOLOURS ((int)(sizeof colours / sizeof colours[0]))

static INT_PTR CALLBACK colour_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    CHOOSECOLORA *cc = (CHOOSECOLORA *)GetWindowLongPtrA(d, DWLP_USER);
    switch (msg) {
    case WM_INITDIALOG:
        SetWindowLongPtrA(d, DWLP_USER, lp);
        cc = (CHOOSECOLORA *)lp;
        for (int i = 0; i < NCOLOURS; i++) {
            SendDlgItemMessageA(d, 101, LB_ADDSTRING, 0, (LPARAM)colours[i].name);
            if ((cc->Flags & CC_RGBINIT) && colours[i].c == cc->rgbResult)
                SendDlgItemMessageA(d, 101, LB_SETCURSEL, i, 0);
        }
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK || (LOWORD(wp) == 101 && HIWORD(wp) == 2)) {
            int i = (int)SendDlgItemMessageA(d, 101, LB_GETCURSEL, 0, 0);
            if (i >= 0) {
                cc->rgbResult = colours[i].c;
                EndDialog(d, IDOK);
            }
        } else if (LOWORD(wp) == IDCANCEL) {
            EndDialog(d, IDCANCEL);
        }
        return TRUE;
    }
    return FALSE;
}

EXPORT BOOL WINAPI ChooseColorA(LPCHOOSECOLORA cc)
{
    tpl_t t;
    tpl_begin(&t, "Color", 150, 150);
    tpl_item(&t, 0x82, "Basic colors:", (WORD)-1, 0, 8, 8, 100, 10);
    tpl_item(&t, 0x83, "", 101, WS_BORDER | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY, 8, 20, 134, 100);
    tpl_item(&t, 0x80, "OK", IDOK, WS_TABSTOP | BS_DEFPUSHBUTTON, 36, 128, 50, 14);
    tpl_item(&t, 0x80, "Cancel", IDCANCEL, WS_TABSTOP, 92, 128, 50, 14);
    return DialogBoxIndirectParamA(NULL, (LPCDLGTEMPLATEA)t.buf, cc->hwndOwner, colour_proc, (LPARAM)cc) == IDOK;
}
EXPORT BOOL WINAPI ChooseColorW(LPCHOOSECOLORW cc) { return ChooseColorA(cc); }
