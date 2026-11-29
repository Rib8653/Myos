/* regedit.exe: Registry Editor, a Windows GUI program in C:\Windows\System32.
 * Keys on the left (double-click one to go into it, ".." to go back up), the
 * open key's values on the right (double-click one to change it). The Edit
 * menu makes new keys and values and deletes them. It only uses Win32:
 * advapi32's registry functions, list boxes, a menu and dialogs built in
 * memory, so it would build and run on Windows too. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

enum { ID_PATH = 100, ID_KEYS, ID_VALUES, ID_NAME, ID_DATA,
       CMD_NEWKEY = 200, CMD_NEWSTR, CMD_NEWDWORD, CMD_MODIFY, CMD_DELKEY, CMD_DELVAL, CMD_REFRESH, CMD_EXIT,
       CMD_ABOUT };

static const struct { const char *name; HKEY h; } roots[] = {
    { "HKEY_CLASSES_ROOT", HKEY_CLASSES_ROOT },   { "HKEY_CURRENT_USER", HKEY_CURRENT_USER },
    { "HKEY_LOCAL_MACHINE", HKEY_LOCAL_MACHINE }, { "HKEY_USERS", HKEY_USERS },
    { "HKEY_CURRENT_CONFIG", HKEY_CURRENT_CONFIG },
};
#define NROOTS (int)(sizeof roots / sizeof roots[0])

static HWND main_wnd, path_wnd, keys_wnd, values_wnd;
static int root = -1;                   /* -1: the list of hives */
static char sub[512];                   /* the open key below the hive: "Software\\RibOS" */
static char value_names[256][128];
static DWORD value_types[256];
static int nvalues;

static const char *type_name(DWORD t)
{
    switch (t) {
    case REG_SZ:        return "REG_SZ";
    case REG_EXPAND_SZ: return "REG_EXPAND_SZ";
    case REG_DWORD:     return "REG_DWORD";
    case REG_QWORD:     return "REG_QWORD";
    case REG_MULTI_SZ:  return "REG_MULTI_SZ";
    case REG_BINARY:    return "REG_BINARY";
    default:            return "REG_NONE";
    }
}

static HKEY open_current(BOOL write)
{
    HKEY k;
    if (root < 0)
        return NULL;
    if (RegOpenKeyExA(roots[root].h, sub, 0, write ? KEY_ALL_ACCESS : KEY_READ, &k) != ERROR_SUCCESS)
        return NULL;
    return k;
}

/* a value's data as text: strings as they are, numbers in hex and decimal */
static void value_text(HKEY k, const char *name, DWORD type, char *out, size_t cap)
{
    BYTE data[512];
    DWORD cb = sizeof data - 2, t;
    out[0] = 0;
    if (RegQueryValueExA(k, name, NULL, &t, data, &cb) != ERROR_SUCCESS)
        return;
    data[cb] = data[cb + 1] = 0;
    if (t == REG_DWORD && cb >= 4) {
        DWORD v;
        memcpy(&v, data, 4);
        snprintf(out, cap, "0x%08lx (%lu)", (unsigned long)v, (unsigned long)v);
    } else if (t == REG_SZ || t == REG_EXPAND_SZ || t == REG_MULTI_SZ) {
        snprintf(out, cap, "%s", (char *)data);
    } else {
        size_t n = 0;
        for (DWORD i = 0; i < cb && n + 4 < cap; i++)
            n += snprintf(out + n, cap - n, "%02x ", data[i]);
    }
}

static void refresh(void)
{
    char path[600], line[400];
    SendMessageA(keys_wnd, LB_RESETCONTENT, 0, 0);
    SendMessageA(values_wnd, LB_RESETCONTENT, 0, 0);
    nvalues = 0;
    if (root < 0) {
        SetWindowTextA(path_wnd, "Computer");
        for (int i = 0; i < NROOTS; i++)
            SendMessageA(keys_wnd, LB_ADDSTRING, 0, (LPARAM)roots[i].name);
        return;
    }
    snprintf(path, sizeof path, "Computer\\%s%s%s", roots[root].name, sub[0] ? "\\" : "", sub);
    SetWindowTextA(path_wnd, path);
    SendMessageA(keys_wnd, LB_ADDSTRING, 0, (LPARAM)"..");
    HKEY k = open_current(FALSE);
    if (!k)
        return;
    char name[256];
    for (DWORD i = 0;; i++) {
        DWORD cch = sizeof name;
        if (RegEnumKeyExA(k, i, name, &cch, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
            break;
        SendMessageA(keys_wnd, LB_ADDSTRING, 0, (LPARAM)name);
    }
    for (DWORD i = 0; nvalues < 256; i++) {
        DWORD cch = sizeof value_names[0], type;
        if (RegEnumValueA(k, i, value_names[nvalues], &cch, NULL, &type, NULL, NULL) != ERROR_SUCCESS)
            break;
        value_types[nvalues] = type;
        char data[256];
        value_text(k, value_names[nvalues], type, data, sizeof data);
        snprintf(line, sizeof line, "%s    %s    %s", value_names[nvalues][0] ? value_names[nvalues] : "(Default)",
                 type_name(type), data);
        SendMessageA(values_wnd, LB_ADDSTRING, 0, (LPARAM)line);
        nvalues++;
    }
    RegCloseKey(k);
}

static void enter_key(int index)
{
    char name[256];
    if (root < 0) {
        root = index;
        sub[0] = 0;
    } else if (index == 0) {                    /* ".." */
        char *slash = strrchr(sub, '\\');
        if (slash)
            *slash = 0;
        else if (sub[0])
            sub[0] = 0;
        else
            root = -1;
    } else {
        SendMessageA(keys_wnd, LB_GETTEXT, index, (LPARAM)name);
        if (strlen(sub) + strlen(name) + 2 < sizeof sub) {
            if (sub[0])
                strcat(sub, "\\");
            strcat(sub, name);
        }
    }
    refresh();
}

/* ---- a dialog with one or two text boxes, built in memory ------------------------------- */

typedef struct { WORD *count; WORD buf[1024]; int n; } tpl_t;
static void put_w(tpl_t *t, WORD v) { if (t->n < 1024) t->buf[t->n++] = v; }
static void put_dw(tpl_t *t, DWORD v) { put_w(t, (WORD)v); put_w(t, (WORD)(v >> 16)); }
static void put_s(tpl_t *t, const char *s) { while (*s) put_w(t, (BYTE)*s++); put_w(t, 0); }

static void tpl_begin(tpl_t *t, const char *title, int cx, int cy)
{
    t->n = 0;
    put_dw(t, WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME);
    put_dw(t, 0);
    t->count = &t->buf[t->n];
    put_w(t, 0);
    put_w(t, 0); put_w(t, 0); put_w(t, (WORD)cx); put_w(t, (WORD)cy);
    put_w(t, 0);
    put_w(t, 0);
    put_s(t, title);
}

static void tpl_item(tpl_t *t, WORD cls, const char *text, WORD id, DWORD style, int x, int y, int cx, int cy)
{
    while ((UINT_PTR)&t->buf[t->n] & 3)
        put_w(t, 0);
    put_dw(t, style | WS_CHILD | WS_VISIBLE);
    put_dw(t, 0);
    put_w(t, (WORD)x); put_w(t, (WORD)y); put_w(t, (WORD)cx); put_w(t, (WORD)cy);
    put_w(t, id);
    put_w(t, 0xFFFF);
    put_w(t, cls);
    put_s(t, text);
    put_w(t, 0);
    (*t->count)++;
}

typedef struct {
    const char *title, *label1, *label2;
    char text1[128], text2[256];
    BOOL fixed_name;                    /* Modify: the name can't change */
} ask_t;

static INT_PTR CALLBACK ask_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    ask_t *a = (ask_t *)GetWindowLongPtrA(d, DWLP_USER);
    switch (msg) {
    case WM_INITDIALOG:
        a = (ask_t *)lp;
        SetWindowLongPtrA(d, DWLP_USER, lp);
        SetDlgItemTextA(d, ID_NAME, a->text1);
        if (a->label2)
            SetDlgItemTextA(d, ID_DATA, a->text2);
        if (a->fixed_name)
            SendDlgItemMessageA(d, ID_NAME, EM_SETREADONLY, TRUE, 0);
        SetFocus(GetDlgItem(d, a->fixed_name && a->label2 ? ID_DATA : ID_NAME));
        return FALSE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            GetDlgItemTextA(d, ID_NAME, a->text1, sizeof a->text1);
            if (a->label2)
                GetDlgItemTextA(d, ID_DATA, a->text2, sizeof a->text2);
            EndDialog(d, IDOK);
        } else if (LOWORD(wp) == IDCANCEL) {
            EndDialog(d, IDCANCEL);
        }
        return TRUE;
    case WM_CLOSE:
        EndDialog(d, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

static BOOL ask(ask_t *a)
{
    tpl_t t;
    int h = a->label2 ? 92 : 62;
    tpl_begin(&t, a->title, 220, h);
    tpl_item(&t, 0x82, a->label1, 0xFFFF, 0, 8, 8, 200, 9);
    tpl_item(&t, 0x81, "", ID_NAME, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 8, 19, 204, 13);
    if (a->label2) {
        tpl_item(&t, 0x82, a->label2, 0xFFFF, 0, 8, 38, 200, 9);
        tpl_item(&t, 0x81, "", ID_DATA, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 8, 49, 204, 13);
    }
    tpl_item(&t, 0x80, "OK", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 106, h - 22, 50, 14);
    tpl_item(&t, 0x80, "Cancel", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 162, h - 22, 50, 14);
    return DialogBoxIndirectParamA(NULL, (LPCDLGTEMPLATEA)t.buf, main_wnd, ask_proc, (LPARAM)a) == IDOK;
}

/* ---- commands --------------------------------------------------------------------------- */

static void error(const char *what)
{
    MessageBoxA(main_wnd, what, "Registry Editor", MB_OK | MB_ICONERROR);
}

static void set_value(HKEY k, const char *name, DWORD type, const char *text)
{
    LONG r;
    if (type == REG_DWORD) {
        DWORD v = strtoul(text, NULL, 0);
        r = RegSetValueExA(k, name, 0, REG_DWORD, (const BYTE *)&v, sizeof v);
    } else {
        r = RegSetValueExA(k, name, 0, type == REG_EXPAND_SZ ? REG_EXPAND_SZ : REG_SZ, (const BYTE *)text,
                           (DWORD)strlen(text) + 1);
    }
    if (r != ERROR_SUCCESS)
        error("The value could not be saved.");
}

static void command(int cmd)
{
    HKEY k;
    int sel;
    switch (cmd) {
    case CMD_NEWKEY: {
        ask_t a = { "New Key", "Key name:", NULL, "New Key #1" };
        if (root < 0) {
            error("Open a key first: new keys go inside the open one.");
            break;
        }
        if (!ask(&a) || !a.text1[0])
            break;
        HKEY parent = open_current(TRUE), nk;
        if (!parent || RegCreateKeyExA(parent, a.text1, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &nk, NULL) != ERROR_SUCCESS)
            error("The key could not be made.");
        else
            RegCloseKey(nk);
        if (parent)
            RegCloseKey(parent);
        refresh();
        break;
    }
    case CMD_NEWSTR: case CMD_NEWDWORD: {
        BOOL dw = cmd == CMD_NEWDWORD;
        ask_t a = { dw ? "New DWORD Value" : "New String Value", "Value name:",
                    dw ? "Value data (decimal, or hex with 0x):" : "Value data:", "New Value #1", "" };
        if (dw)
            strcpy(a.text2, "0");
        if (root < 0 || !(k = open_current(TRUE))) {
            error("Open a key first: values go in the open key.");
            break;
        }
        if (ask(&a))
            set_value(k, a.text1, dw ? REG_DWORD : REG_SZ, a.text2);
        RegCloseKey(k);
        refresh();
        break;
    }
    case CMD_MODIFY: {
        sel = (int)SendMessageA(values_wnd, LB_GETCURSEL, 0, 0);
        if (sel < 0 || sel >= nvalues || !(k = open_current(TRUE)))
            break;
        DWORD type = value_types[sel];
        ask_t a = { type == REG_DWORD ? "Edit DWORD Value" : "Edit String", "Value name:", "Value data:", "", "",
                    TRUE };
        strcpy(a.text1, value_names[sel]);
        if (type == REG_DWORD) {
            DWORD v = 0, cb = sizeof v;
            RegQueryValueExA(k, value_names[sel], NULL, NULL, (BYTE *)&v, &cb);
            snprintf(a.text2, sizeof a.text2, "%lu", (unsigned long)v);
        } else if (type == REG_SZ || type == REG_EXPAND_SZ) {
            DWORD cb = sizeof a.text2 - 1;
            RegQueryValueExA(k, value_names[sel], NULL, NULL, (BYTE *)a.text2, &cb);
            a.text2[cb] = 0;
        } else {
            error("Registry Editor can only change string and DWORD values.");
            RegCloseKey(k);
            break;
        }
        if (ask(&a))
            set_value(k, value_names[sel], type, a.text2);
        RegCloseKey(k);
        refresh();
        SendMessageA(values_wnd, LB_SETCURSEL, sel, 0);
        break;
    }
    case CMD_DELVAL: {
        sel = (int)SendMessageA(values_wnd, LB_GETCURSEL, 0, 0);
        if (sel < 0 || sel >= nvalues)
            break;
        char msg[200];
        snprintf(msg, sizeof msg, "Delete the value \"%s\"?", value_names[sel][0] ? value_names[sel] : "(Default)");
        if (MessageBoxA(main_wnd, msg, "Confirm Value Delete", MB_YESNO | MB_ICONWARNING) != IDYES)
            break;
        if ((k = open_current(TRUE))) {
            RegDeleteValueA(k, value_names[sel]);
            RegCloseKey(k);
        }
        refresh();
        break;
    }
    case CMD_DELKEY: {
        char name[256], msg[320];
        sel = (int)SendMessageA(keys_wnd, LB_GETCURSEL, 0, 0);
        if (root < 0 || sel <= 0) {
            error("Choose a key in the list on the left first.");
            break;
        }
        SendMessageA(keys_wnd, LB_GETTEXT, sel, (LPARAM)name);
        snprintf(msg, sizeof msg, "Delete the key \"%s\" and everything in it?", name);
        if (MessageBoxA(main_wnd, msg, "Confirm Key Delete", MB_YESNO | MB_ICONWARNING) != IDYES)
            break;
        if ((k = open_current(TRUE))) {
            if (RegDeleteTreeA(k, name) != ERROR_SUCCESS)
                error("The key could not be deleted.");
            RegCloseKey(k);
        }
        refresh();
        break;
    }
    case CMD_REFRESH:
        refresh();
        break;
    case CMD_EXIT:
        DestroyWindow(main_wnd);
        break;
    case CMD_ABOUT:
        MessageBoxA(main_wnd, "Registry Editor\nfor RibOS 10\n\nThe registry is kept in "
                    "C:\\Windows\\System32\\config\\registry.txt.", "About Registry Editor", MB_OK | MB_ICONINFORMATION);
        break;
    }
}

static void layout(int w, int h)
{
    int lw = w / 3;
    MoveWindow(path_wnd, 4, 4, w - 8, 20, TRUE);
    MoveWindow(keys_wnd, 4, 28, lw - 6, h - 32, TRUE);
    MoveWindow(values_wnd, lw + 2, 28, w - lw - 6, h - 32, TRUE);
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        path_wnd = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_READONLY, 0, 0, 10, 10, h,
                                   (HMENU)ID_PATH, NULL, NULL);
        keys_wnd = CreateWindowExA(0, "LISTBOX", "", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | LBS_NOTIFY,
                                   0, 0, 10, 10, h, (HMENU)ID_KEYS, NULL, NULL);
        values_wnd = CreateWindowExA(0, "LISTBOX", "", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | LBS_NOTIFY,
                                     0, 0, 10, 10, h, (HMENU)ID_VALUES, NULL, NULL);
        HMENU bar = CreateMenu(), file = CreatePopupMenu(), edit = CreatePopupMenu(), view = CreatePopupMenu(),
              help = CreatePopupMenu();
        AppendMenuA(file, MF_STRING, CMD_EXIT, "E&xit");
        AppendMenuA(edit, MF_STRING, CMD_MODIFY, "&Modify...");
        AppendMenuA(edit, MF_SEPARATOR, 0, NULL);
        AppendMenuA(edit, MF_STRING, CMD_NEWKEY, "New &Key...");
        AppendMenuA(edit, MF_STRING, CMD_NEWSTR, "New &String Value...");
        AppendMenuA(edit, MF_STRING, CMD_NEWDWORD, "New &DWORD Value...");
        AppendMenuA(edit, MF_SEPARATOR, 0, NULL);
        AppendMenuA(edit, MF_STRING, CMD_DELKEY, "Delete K&ey");
        AppendMenuA(edit, MF_STRING, CMD_DELVAL, "&Delete Value\tDel");
        AppendMenuA(view, MF_STRING, CMD_REFRESH, "&Refresh\tF5");
        AppendMenuA(help, MF_STRING, CMD_ABOUT, "&About Registry Editor");
        AppendMenuA(bar, MF_POPUP, (UINT_PTR)file, "&File");
        AppendMenuA(bar, MF_POPUP, (UINT_PTR)edit, "&Edit");
        AppendMenuA(bar, MF_POPUP, (UINT_PTR)view, "&View");
        AppendMenuA(bar, MF_POPUP, (UINT_PTR)help, "&Help");
        SetMenu(h, bar);
        return 0;
    }
    case WM_SIZE:
        layout(LOWORD(lp), HIWORD(lp));
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_KEYS && HIWORD(wp) == LBN_DBLCLK)
            enter_key((int)SendMessageA(keys_wnd, LB_GETCURSEL, 0, 0));
        else if (LOWORD(wp) == ID_VALUES && HIWORD(wp) == LBN_DBLCLK)
            command(CMD_MODIFY);
        else if (!lp)
            command(LOWORD(wp));
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_F5)
            refresh();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASSA wc = { 0 };
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "RegEdit";
    RegisterClassA(&wc);
    main_wnd = CreateWindowExA(0, "RegEdit", "Registry Editor", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                               640, 420, NULL, NULL, inst, NULL);
    refresh();
    ShowWindow(main_wnd, show);
    UpdateWindow(main_wnd);
    MSG m;
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}
