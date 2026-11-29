/* RibOS - user32.dll: menus, accelerators, string tables and dialog boxes.
 * Included at the end of user32.c (it uses that file's windows and queue).
 *
 * Menus are kept here and handed to RibOS whole (SYS_WIN_MENU, SYS_POPUP_MENU),
 * so the menu bar and popups are RibOS's own; a choice comes back as an event
 * and becomes WM_COMMAND. Resources come from the program's .rsrc section
 * (kernel32's FindResource): MENU, ACCELERATORS, STRINGTABLE and DIALOG(EX)
 * templates, the way rc.exe and llvm-rc write them. */

/* ---- menus ---------------------------------------------------------------------------- */

#define MMAGIC 0x4D454E55u
typedef struct { UINT flags; UINT_PTR id; char *text; HMENU sub; } mi_t;
typedef struct { uint32_t magic; int n, cap; mi_t *items; } mobj_t;

static int tracking;                        /* TrackPopupMenu is waiting */
static int track_result;

static mobj_t *M(HMENU h)
{
    mobj_t *m = (mobj_t *)h;
    return (uintptr_t)m >= 0x10000 && !((uintptr_t)m & 7) && m->magic == MMAGIC ? m : NULL;
}

static HMENU new_menu(void)
{
    mobj_t *m = alloc(sizeof *m);
    if (m)
        m->magic = MMAGIC;
    return (HMENU)m;
}

EXPORT HMENU WINAPI CreateMenu(void) { return new_menu(); }
EXPORT HMENU WINAPI CreatePopupMenu(void) { return new_menu(); }

EXPORT BOOL WINAPI DestroyMenu(HMENU h)
{
    mobj_t *m = M(h);
    if (!m)
        return FALSE;
    for (int i = 0; i < m->n; i++) {
        release(m->items[i].text);
        if (m->items[i].sub)
            DestroyMenu(m->items[i].sub);
    }
    release(m->items);
    m->magic = DEAD;
    return TRUE;
}

/* every window's menu bar again, after a change */
static void sync_all(void)
{
    for (int i = 1; i <= MAX_TOPS; i++)
        if (tops[i] && tops[i]->menu)
            menu_sync(tops[i]);
}

/* item "item" of m by position, or the item with that id anywhere under m */
static mi_t *find_item(mobj_t *m, UINT item, UINT flags, mobj_t **owner, int *index)
{
    if (!m)
        return NULL;
    if (flags & MF_BYPOSITION) {
        if (item >= (UINT)m->n)
            return NULL;
        if (owner) *owner = m;
        if (index) *index = item;
        return &m->items[item];
    }
    for (int i = 0; i < m->n; i++) {
        if (!(m->items[i].flags & MF_POPUP) && m->items[i].id == item) {
            if (owner) *owner = m;
            if (index) *index = i;
            return &m->items[i];
        }
        mi_t *in = (m->items[i].flags & MF_POPUP) ? find_item(M(m->items[i].sub), item, flags, owner, index) : NULL;
        if (in)
            return in;
    }
    return NULL;
}

static BOOL insert(HMENU h, int pos, UINT flags, UINT_PTR id, const char *text)
{
    mobj_t *m = M(h);
    if (!m)
        return FALSE;
    if (m->n == m->cap) {
        int cap = m->cap ? m->cap * 2 : 8;
        mi_t *ni = alloc(cap * sizeof *ni);
        if (!ni)
            return FALSE;
        if (m->items)
            w_memcpy(ni, m->items, m->n * sizeof *ni);
        release(m->items);
        m->items = ni;
        m->cap = cap;
    }
    if (pos < 0 || pos > m->n)
        pos = m->n;
    for (int i = m->n; i > pos; i--)
        m->items[i] = m->items[i - 1];
    mi_t *it = &m->items[pos];
    w_memset(it, 0, sizeof *it);
    it->flags = flags;
    if (flags & MF_POPUP)
        it->sub = (HMENU)id;
    else
        it->id = id;
    if (!(flags & MF_SEPARATOR) && text && (uintptr_t)text >= 0x10000) {
        int n = w_strlen(text);
        it->text = alloc(n + 1);
        if (it->text)
            w_memcpy(it->text, text, n + 1);
    }
    m->n++;
    sync_all();
    return TRUE;
}

static const char *menu_a(UINT flags, const void *text, BOOL wide, char *buf, int n)
{
    if ((flags & (MF_SEPARATOR | MF_BITMAP | MF_OWNERDRAW)) || (uintptr_t)text < 0x10000)
        return NULL;
    if (!wide)
        return text;
    w_to_utf8(text, -1, buf, n);
    return buf;
}

EXPORT BOOL WINAPI AppendMenuA(HMENU m, UINT f, UINT_PTR id, LPCSTR s) { return insert(m, -1, f, id, menu_a(f, s, FALSE, NULL, 0)); }
EXPORT BOOL WINAPI AppendMenuW(HMENU m, UINT f, UINT_PTR id, LPCWSTR s)
{
    char b[256];
    return insert(m, -1, f, id, menu_a(f, s, TRUE, b, sizeof b));
}

static BOOL insert_at(HMENU h, UINT pos, UINT f, UINT_PTR id, const char *text)
{
    if (f & MF_BYPOSITION)
        return insert(h, pos == (UINT)-1 ? -1 : (int)pos, f & ~MF_BYPOSITION, id, text);
    mobj_t *owner;
    int index;
    if (!find_item(M(h), pos, f, &owner, &index))
        return insert(h, -1, f, id, text);
    return insert((HMENU)owner, index, f, id, text);
}
EXPORT BOOL WINAPI InsertMenuA(HMENU m, UINT p, UINT f, UINT_PTR id, LPCSTR s) { return insert_at(m, p, f, id, menu_a(f, s, FALSE, NULL, 0)); }
EXPORT BOOL WINAPI InsertMenuW(HMENU m, UINT p, UINT f, UINT_PTR id, LPCWSTR s)
{
    char b[256];
    return insert_at(m, p, f, id, menu_a(f, s, TRUE, b, sizeof b));
}

static BOOL modify(HMENU h, UINT pos, UINT f, UINT_PTR id, const char *text)
{
    mi_t *it = find_item(M(h), pos, f, NULL, NULL);
    if (!it)
        return FALSE;
    release(it->text);
    it->text = NULL;
    it->flags = f & ~MF_BYPOSITION;
    if (f & MF_POPUP) {
        it->sub = (HMENU)id;
        it->id = 0;
    } else {
        it->id = id;
    }
    if (text) {
        int n = w_strlen(text);
        it->text = alloc(n + 1);
        if (it->text)
            w_memcpy(it->text, text, n + 1);
    }
    sync_all();
    return TRUE;
}
EXPORT BOOL WINAPI ModifyMenuA(HMENU m, UINT p, UINT f, UINT_PTR id, LPCSTR s) { return modify(m, p, f, id, menu_a(f, s, FALSE, NULL, 0)); }
EXPORT BOOL WINAPI ModifyMenuW(HMENU m, UINT p, UINT f, UINT_PTR id, LPCWSTR s)
{
    char b[256];
    return modify(m, p, f, id, menu_a(f, s, TRUE, b, sizeof b));
}

static BOOL remove_item(HMENU h, UINT pos, UINT f, BOOL destroy)
{
    mobj_t *owner;
    int index;
    mi_t *it = find_item(M(h), pos, f, &owner, &index);
    if (!it)
        return FALSE;
    release(it->text);
    if (destroy && it->sub)
        DestroyMenu(it->sub);
    for (int i = index; i < owner->n - 1; i++)
        owner->items[i] = owner->items[i + 1];
    owner->n--;
    sync_all();
    return TRUE;
}
EXPORT BOOL WINAPI DeleteMenu(HMENU m, UINT p, UINT f) { return remove_item(m, p, f, TRUE); }
EXPORT BOOL WINAPI RemoveMenu(HMENU m, UINT p, UINT f) { return remove_item(m, p, f, FALSE); }

EXPORT HMENU WINAPI GetSubMenu(HMENU h, int pos)
{
    mobj_t *m = M(h);
    return m && pos >= 0 && pos < m->n && (m->items[pos].flags & MF_POPUP) ? m->items[pos].sub : NULL;
}
EXPORT int WINAPI GetMenuItemCount(HMENU h) { mobj_t *m = M(h); return m ? m->n : -1; }
EXPORT UINT WINAPI GetMenuItemID(HMENU h, int pos)
{
    mobj_t *m = M(h);
    if (!m || pos < 0 || pos >= m->n)
        return (UINT)-1;
    return (m->items[pos].flags & MF_POPUP) ? (UINT)-1 : (UINT)m->items[pos].id;
}
EXPORT UINT WINAPI GetMenuState(HMENU h, UINT id, UINT f)
{
    mi_t *it = find_item(M(h), id, f, NULL, NULL);
    if (!it)
        return (UINT)-1;
    UINT r = it->flags & (MF_CHECKED | MF_GRAYED | MF_DISABLED | MF_SEPARATOR | MF_POPUP | MF_DEFAULT);
    if (it->flags & MF_POPUP)
        r |= (UINT)GetMenuItemCount(it->sub) << 8;
    return r;
}
EXPORT int WINAPI GetMenuStringA(HMENU h, UINT id, LPSTR buf, int n, UINT f)
{
    mi_t *it = find_item(M(h), id, f, NULL, NULL);
    const char *t = it && it->text ? it->text : "";
    if (buf && n > 0)
        w_strncpy0(buf, t, n);
    return w_strlen(t);
}
EXPORT int WINAPI GetMenuStringW(HMENU h, UINT id, LPWSTR buf, int n, UINT f)
{
    mi_t *it = find_item(M(h), id, f, NULL, NULL);
    const char *t = it && it->text ? it->text : "";
    if (buf && n > 0)
        return w_from_utf8(t, -1, buf, n);
    return w_strlen(t);
}
EXPORT DWORD WINAPI CheckMenuItem(HMENU h, UINT id, UINT f)
{
    mi_t *it = find_item(M(h), id, f, NULL, NULL);
    if (!it)
        return (DWORD)-1;
    DWORD old = it->flags & MF_CHECKED;
    it->flags = (it->flags & ~MF_CHECKED) | (f & MF_CHECKED);
    sync_all();
    return old;
}
EXPORT BOOL WINAPI EnableMenuItem(HMENU h, UINT id, UINT f)
{
    mi_t *it = find_item(M(h), id, f, NULL, NULL);
    if (!it)
        return -1;
    BOOL old = it->flags & (MF_GRAYED | MF_DISABLED);
    it->flags = (it->flags & ~(MF_GRAYED | MF_DISABLED)) | (f & (MF_GRAYED | MF_DISABLED));
    sync_all();
    return old;
}
EXPORT BOOL WINAPI CheckMenuRadioItem(HMENU h, UINT first, UINT last, UINT check, UINT f)
{
    BOOL found = FALSE;
    for (UINT i = first; i <= last; i++) {
        mi_t *it = find_item(M(h), i, f, NULL, NULL);
        if (!it)
            continue;
        found = TRUE;
        it->flags = (it->flags & ~MF_CHECKED) | (i == check ? MF_CHECKED | MFT_RADIOCHECK : 0);
    }
    sync_all();
    return found;
}
EXPORT BOOL WINAPI SetMenuDefaultItem(HMENU h, UINT item, UINT bypos)
{
    mobj_t *m = M(h);
    if (!m)
        return FALSE;
    for (int i = 0; i < m->n; i++)
        m->items[i].flags &= ~MF_DEFAULT;
    mi_t *it = find_item(m, item, bypos ? MF_BYPOSITION : 0, NULL, NULL);
    if (it)
        it->flags |= MF_DEFAULT;
    sync_all();
    return it != NULL;
}

/* MENUITEMINFO: the A and W structures differ only in the text */
static BOOL set_info(HMENU h, UINT item, BOOL bypos, const MENUITEMINFOA *mi, BOOL wide, BOOL add)
{
    char text[256];
    const char *t = NULL;
    if ((mi->fMask & (MIIM_STRING | MIIM_TYPE)) && !(mi->fType & (MFT_SEPARATOR | MF_BITMAP | MF_OWNERDRAW)) &&
        (uintptr_t)mi->dwTypeData >= 0x10000)
        t = wide ? (w_to_utf8((LPCWSTR)mi->dwTypeData, -1, text, sizeof text), text) : mi->dwTypeData;
    if (add) {
        UINT f = (mi->fMask & (MIIM_FTYPE | MIIM_TYPE) ? mi->fType : 0) | (mi->fMask & MIIM_STATE ? mi->fState : 0);
        UINT_PTR id = mi->fMask & MIIM_ID ? mi->wID : 0;
        if ((mi->fMask & MIIM_SUBMENU) && mi->hSubMenu) {
            f |= MF_POPUP;
            id = (UINT_PTR)mi->hSubMenu;
        }
        return insert_at(h, item, f | (bypos ? MF_BYPOSITION : 0), id, t);
    }
    mi_t *it = find_item(M(h), item, bypos ? MF_BYPOSITION : 0, NULL, NULL);
    if (!it)
        return FALSE;
    if (mi->fMask & (MIIM_FTYPE | MIIM_TYPE))
        it->flags = (it->flags & ~(MFT_SEPARATOR | MFT_RADIOCHECK)) | (mi->fType & (MFT_SEPARATOR | MFT_RADIOCHECK));
    if (mi->fMask & MIIM_STATE)
        it->flags = (it->flags & ~(MF_CHECKED | MF_GRAYED | MF_DISABLED | MF_DEFAULT)) | mi->fState;
    if (mi->fMask & MIIM_ID)
        it->id = mi->wID;
    if (mi->fMask & MIIM_SUBMENU) {
        it->sub = mi->hSubMenu;
        it->flags = mi->hSubMenu ? it->flags | MF_POPUP : it->flags & ~MF_POPUP;
    }
    if (t) {
        release(it->text);
        int n = w_strlen(t);
        it->text = alloc(n + 1);
        if (it->text)
            w_memcpy(it->text, t, n + 1);
    }
    sync_all();
    return TRUE;
}
static BOOL get_info(HMENU h, UINT item, BOOL bypos, MENUITEMINFOA *mi, BOOL wide)
{
    mi_t *it = find_item(M(h), item, bypos ? MF_BYPOSITION : 0, NULL, NULL);
    if (!it)
        return FALSE;
    if (mi->fMask & (MIIM_FTYPE | MIIM_TYPE))
        mi->fType = it->flags & (MFT_SEPARATOR | MFT_RADIOCHECK);
    if (mi->fMask & MIIM_STATE)
        mi->fState = it->flags & (MF_CHECKED | MF_GRAYED | MF_DISABLED | MF_DEFAULT);
    if (mi->fMask & MIIM_ID)
        mi->wID = (UINT)it->id;
    if (mi->fMask & MIIM_SUBMENU)
        mi->hSubMenu = (it->flags & MF_POPUP) ? it->sub : NULL;
    if (mi->fMask & (MIIM_STRING | MIIM_TYPE)) {
        const char *t = it->text ? it->text : "";
        if (mi->dwTypeData && mi->cch) {
            if (wide)
                mi->cch = w_from_utf8(t, -1, (LPWSTR)mi->dwTypeData, mi->cch);
            else
                w_strncpy0(mi->dwTypeData, t, mi->cch), mi->cch = w_strlen(mi->dwTypeData);
        } else {
            mi->cch = w_strlen(t);
        }
    }
    return TRUE;
}
EXPORT BOOL WINAPI InsertMenuItemA(HMENU h, UINT i, BOOL p, LPCMENUITEMINFOA mi) { return set_info(h, i, p, mi, FALSE, TRUE); }
EXPORT BOOL WINAPI InsertMenuItemW(HMENU h, UINT i, BOOL p, LPCMENUITEMINFOW mi) { return set_info(h, i, p, (const MENUITEMINFOA *)mi, TRUE, TRUE); }
EXPORT BOOL WINAPI SetMenuItemInfoA(HMENU h, UINT i, BOOL p, LPCMENUITEMINFOA mi) { return set_info(h, i, p, mi, FALSE, FALSE); }
EXPORT BOOL WINAPI SetMenuItemInfoW(HMENU h, UINT i, BOOL p, LPCMENUITEMINFOW mi) { return set_info(h, i, p, (const MENUITEMINFOA *)mi, TRUE, FALSE); }
EXPORT BOOL WINAPI GetMenuItemInfoA(HMENU h, UINT i, BOOL p, LPMENUITEMINFOA mi) { return get_info(h, i, p, mi, FALSE); }
EXPORT BOOL WINAPI GetMenuItemInfoW(HMENU h, UINT i, BOOL p, LPMENUITEMINFOW mi) { return get_info(h, i, p, (MENUITEMINFOA *)mi, TRUE); }

/* the records RibOS reads (abi.h) */
static int put_rec(uint8_t *buf, int at, int cap, int kind, UINT flags, UINT_PTR id, const char *text)
{
    int n = text ? w_strlen(text) : 0;
    if (at + 8 + n > cap)
        return at;
    uint8_t f = (flags & MF_CHECKED ? RIBOS_MF_CHECKED : 0) | (flags & (MF_GRAYED | MF_DISABLED) ? RIBOS_MF_DISABLED : 0) |
                (flags & MFT_RADIOCHECK ? RIBOS_MF_RADIO : 0) | (flags & MF_DEFAULT ? RIBOS_MF_DEFAULT : 0);
    uint32_t id32 = (uint32_t)id;
    buf[at] = (uint8_t)kind;
    buf[at + 1] = f;
    w_memcpy(buf + at + 2, &id32, 4);
    buf[at + 6] = (uint8_t)n;
    buf[at + 7] = (uint8_t)(n >> 8);
    w_memcpy(buf + at + 8, text, n);
    return at + 8 + n;
}

static int serialize(mobj_t *m, uint8_t *buf, int at, int cap, int depth)
{
    for (int i = 0; m && i < m->n && depth < 8; i++) {
        mi_t *it = &m->items[i];
        if (it->flags & MF_SEPARATOR) {
            at = put_rec(buf, at, cap, RIBOS_MENU_SEP, 0, 0, NULL);
        } else if (it->flags & MF_POPUP) {
            at = put_rec(buf, at, cap, RIBOS_MENU_SUB, it->flags, 0, it->text ? it->text : "");
            at = serialize(M(it->sub), buf, at, cap, depth + 1);
            at = put_rec(buf, at, cap, RIBOS_MENU_END, 0, 0, NULL);
        } else {
            at = put_rec(buf, at, cap, RIBOS_MENU_ITEM, it->flags, it->id, it->text ? it->text : "");
        }
    }
    return at;
}

static void menu_sync(wnd_t *w)
{
    if (!w->kwin)
        return;
    static uint8_t buf[16384];
    int n = M(w->menu) ? serialize(M(w->menu), buf, 0, sizeof buf, 0) : 0;
    SYS3(SYS_WIN_MENU, w->kwin, buf, n);
}

EXPORT BOOL WINAPI SetMenu(HWND h, HMENU m)
{
    wnd_t *w = W(h);
    if (!w || is_child(w))
        return FALSE;
    w->menu = m;
    menu_sync(w);
    return TRUE;
}
EXPORT HMENU WINAPI GetMenu(HWND h) { wnd_t *w = W(h); return w ? w->menu : NULL; }
EXPORT BOOL WINAPI DrawMenuBar(HWND h) { wnd_t *w = W(h); if (w) menu_sync(w); return w != NULL; }

static void menu_event(wnd_t *top, const ribos_event_t *e)
{
    if (tracking) {
        track_result = e->type == RIBOS_EV_COMMAND ? e->key : 0;
        return;
    }
    if (e->type == RIBOS_EV_COMMAND)
        post(top, WM_COMMAND, MAKEWPARAM((WORD)e->key, 0), 0);
}

EXPORT BOOL WINAPI TrackPopupMenuEx(HMENU h, UINT flags, int x, int y, HWND hwnd, void *params)
{
    wnd_t *w = W(hwnd), *top = w ? top_of(w) : NULL;
    mobj_t *m = M(h);
    if (!m || !top || !top->kwin || tracking)
        return FALSE;
    static uint8_t buf[16384];
    int n = serialize(m, buf, 0, sizeof buf, 0);
    send(w, WM_INITMENUPOPUP, (WPARAM)h, 0, w->unicode);
    flush();
    if (SYS5(SYS_POPUP_MENU, top->kwin, buf, n, x, y) != 0)
        return FALSE;
    tracking = 1;
    track_result = -1;
    while (track_result < 0) {
        flush();
        pump(-1);
    }
    tracking = 0;
    int id = track_result;
    if (flags & TPM_RETURNCMD)
        return id;
    if (id && !(flags & TPM_NONOTIFY))
        post(w, WM_COMMAND, MAKEWPARAM((WORD)id, 0), 0);
    return id != 0;
}
EXPORT BOOL WINAPI TrackPopupMenu(HMENU h, UINT f, int x, int y, int r, HWND hwnd, const RECT *rc)
{
    return TrackPopupMenuEx(h, f, x, y, hwnd, NULL);
}

/* ---- resources ---------------------------------------------------------------------------- */

static const uint8_t *resource(HINSTANCE inst, LPCWSTR name, LPCWSTR type, DWORD *size)
{
    HRSRC r = FindResourceW((HMODULE)inst, name, type);
    if (!r && inst)
        r = FindResourceW(NULL, name, type), inst = NULL;   /* a DLL's handle by mistake: try the program */
    if (!r)
        return NULL;
    if (size)
        *size = SizeofResource((HMODULE)inst, r);
    return LockResource(LoadResource((HMODULE)inst, r));
}

static LPCWSTR wname(LPCSTR a, WCHAR *buf)
{
    if ((uintptr_t)a < 0x10000)
        return (LPCWSTR)a;
    w_from_utf8(a, -1, buf, 128);
    return buf;
}

EXPORT int WINAPI LoadStringW(HINSTANCE inst, UINT id, LPWSTR buf, int n)
{
    const uint16_t *p = (const uint16_t *)resource(inst, (LPCWSTR)(uintptr_t)(id / 16 + 1), (LPCWSTR)RT_STRING, NULL);
    if (!p) {
        if (buf && n > 0)
            buf[0] = 0;
        return 0;
    }
    for (UINT i = 0; i < id % 16; i++)
        p += 1 + p[0];
    int len = p[0];
    if (n == 0) {                               /* a pointer to the string itself */
        *(const WCHAR **)buf = (const WCHAR *)(p + 1);
        return len;
    }
    int k = len < n - 1 ? len : n - 1;
    w_memcpy(buf, p + 1, k * sizeof(WCHAR));
    buf[k] = 0;
    return k;
}
EXPORT int WINAPI LoadStringA(HINSTANCE inst, UINT id, LPSTR buf, int n)
{
    WCHAR w[1024];
    int len = LoadStringW(inst, id, w, 1024);
    if (n <= 0)
        return 0;
    if (!len) {
        buf[0] = 0;
        return 0;
    }
    return w_to_utf8(w, -1, buf, n);
}

/* MENU (version 0) and MENUEX (version 1) templates */
static const uint8_t *load_items(HMENU m, const uint8_t *p, const uint8_t *end, BOOL ex)
{
    char text[256];
    for (;;) {
        if (p >= end)
            return p;
        UINT flags, id = 0;
        BOOL popup, last;
        if (ex) {
            p = (const uint8_t *)(((uintptr_t)p + 3) & ~(uintptr_t)3);
            DWORD type = *(const DWORD *)p, state = *(const DWORD *)(p + 4);
            id = *(const DWORD *)(p + 8);
            WORD res = *(const WORD *)(p + 12);
            p += 14;
            const WCHAR *s = (const WCHAR *)p;
            int n = 0;
            while (s[n])
                n++;
            w_to_utf8(s, n, text, sizeof text);
            p += (n + 1) * 2;
            popup = (res & 1) != 0;
            last = (res & 0x80) != 0;
            flags = (type & (MFT_SEPARATOR | MFT_RADIOCHECK)) | (state & (MF_CHECKED | MF_GRAYED | MF_DEFAULT));
            if (popup)
                p = (const uint8_t *)(((uintptr_t)p + 3) & ~(uintptr_t)3) + 4;     /* dwHelpId */
        } else {
            flags = *(const WORD *)p;
            p += 2;
            popup = (flags & MF_POPUP) != 0;
            last = (flags & MF_END) != 0;
            if (!popup) {
                id = *(const WORD *)p;
                p += 2;
            }
            const WCHAR *s = (const WCHAR *)p;
            int n = 0;
            while (s[n])
                n++;
            w_to_utf8(s, n, text, sizeof text);
            p += (n + 1) * 2;
            flags &= ~(MF_END | MF_POPUP);
            if (!popup && !id && !text[0])
                flags |= MF_SEPARATOR;
        }
        if (popup) {
            HMENU sub = new_menu();
            p = load_items(sub, p, end, ex);
            insert(m, -1, flags | MF_POPUP, (UINT_PTR)sub, text);
        } else {
            insert(m, -1, flags, id, (flags & MF_SEPARATOR) ? NULL : text);
        }
        if (last)
            return p;
    }
}

static HMENU menu_from_template(const uint8_t *t, DWORD size)
{
    if (!t || size < 4)
        return NULL;
    WORD version = *(const WORD *)t, offset = *(const WORD *)(t + 2);
    HMENU m = new_menu();
    if (m)
        load_items(m, t + 4 + (version == 1 ? offset : 0), t + size, version == 1);
    return m;
}

EXPORT HMENU WINAPI LoadMenuW(HINSTANCE inst, LPCWSTR name)
{
    DWORD size;
    const uint8_t *t = resource(inst, name, (LPCWSTR)RT_MENU, &size);
    return menu_from_template(t, size);
}
EXPORT HMENU WINAPI LoadMenuA(HINSTANCE inst, LPCSTR name)
{
    WCHAR b[128];
    return LoadMenuW(inst, wname(name, b));
}
EXPORT HMENU WINAPI LoadMenuIndirectW(const void *t) { return menu_from_template(t, 65536); }
EXPORT HMENU WINAPI LoadMenuIndirectA(const void *t) { return menu_from_template(t, 65536); }

static HMENU class_menu_load(wclass_t *c, HINSTANCE inst)
{
    if (!c->menu_name[0])
        return NULL;
    if (c->menu_name[0] == '#') {
        unsigned v = 0;
        for (const char *d = c->menu_name + 1; *d >= '0' && *d <= '9'; d++)
            v = v * 10 + (*d - '0');
        return LoadMenuA(inst ? inst : c->inst, (LPCSTR)(uintptr_t)v);
    }
    return LoadMenuA(inst ? inst : c->inst, c->menu_name);
}

/* ---- accelerators ------------------------------------------------------------------------- */

#define AMAGIC 0x41434345u
typedef struct { uint32_t magic; int n; ACCEL a[1]; } acc_t;

EXPORT HACCEL WINAPI CreateAcceleratorTableA(LPACCEL a, int n)
{
    if (n <= 0)
        return NULL;
    acc_t *t = alloc(sizeof *t + n * sizeof(ACCEL));
    if (!t)
        return NULL;
    t->magic = AMAGIC;
    t->n = n;
    w_memcpy(t->a, a, n * sizeof(ACCEL));
    return (HACCEL)t;
}
EXPORT HACCEL WINAPI CreateAcceleratorTableW(LPACCEL a, int n) { return CreateAcceleratorTableA(a, n); }
EXPORT BOOL WINAPI DestroyAcceleratorTable(HACCEL h)
{
    acc_t *t = (acc_t *)h;
    if ((uintptr_t)t < 0x10000 || t->magic != AMAGIC)
        return FALSE;
    t->magic = DEAD;
    release(t);
    return TRUE;
}

EXPORT HACCEL WINAPI LoadAcceleratorsW(HINSTANCE inst, LPCWSTR name)
{
    DWORD size;
    const uint8_t *p = resource(inst, name, (LPCWSTR)RT_ACCELERATOR, &size);
    if (!p)
        return NULL;
    ACCEL a[256];
    int n = 0;
    for (DWORD off = 0; off + 8 <= size && n < 256; off += 8) {     /* WORD fVirt, key, cmd, pad */
        WORD f = *(const WORD *)(p + off);
        a[n].fVirt = (BYTE)(f & 0x7F);
        a[n].key = *(const WORD *)(p + off + 2);
        a[n].cmd = *(const WORD *)(p + off + 4);
        n++;
        if (f & 0x80)
            break;
    }
    return CreateAcceleratorTableA(a, n);
}
EXPORT HACCEL WINAPI LoadAcceleratorsA(HINSTANCE inst, LPCSTR name)
{
    WCHAR b[128];
    return LoadAcceleratorsW(inst, wname(name, b));
}

/* a key the accelerator took: its WM_CHAR is already queued, so drop it */
static void drop_char_for(HWND h)
{
    if (qh != qt && (queue[qh].message == WM_CHAR || queue[qh].message == WM_SYSCHAR))
        qh = (qh + 1) % QMAX;
}

EXPORT int WINAPI TranslateAcceleratorA(HWND h, HACCEL acc, LPMSG m)
{
    acc_t *t = (acc_t *)acc;
    if (!m || (uintptr_t)t < 0x10000 || t->magic != AMAGIC)
        return 0;
    BOOL keydown = m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN, chr = m->message == WM_CHAR;
    if (!keydown && !chr)
        return 0;
    BOOL shift = (key_mods & RIBOS_MOD_SHIFT) != 0, ctrl = (key_mods & RIBOS_MOD_CTRL) != 0,
         alt = (key_mods & RIBOS_MOD_ALT) != 0;
    for (int i = 0; i < t->n; i++) {
        ACCEL *a = &t->a[i];
        BOOL match;
        if (a->fVirt & FVIRTKEY)
            match = keydown && a->key == m->wParam && !!(a->fVirt & FSHIFT) == shift &&
                    !!(a->fVirt & FCONTROL) == ctrl && !!(a->fVirt & FALT) == alt;
        else
            match = chr && a->key == m->wParam;
        if (match) {
            if (keydown)
                drop_char_for(h);
            SendMessageA(h, WM_COMMAND, MAKEWPARAM(a->cmd, 1), 0);
            return 1;
        }
    }
    return 0;
}
EXPORT int WINAPI TranslateAcceleratorW(HWND h, HACCEL a, LPMSG m) { return TranslateAcceleratorA(h, a, m); }

/* ---- dialog boxes --------------------------------------------------------------------------- */

/* dialog units: 4 to a character's width, 8 to its height, for the standard dialog font */
#define DLU_X 6
#define DLU_Y 13

typedef struct dlg { BOOL ended, modal; INT_PTR result; } dlg_t;

static LRESULT CALLBACK dlg_wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    wnd_t *w = W(h);
    DLGPROC proc = w ? (DLGPROC)GetWindowLongPtrA(h, DWLP_DLGPROC) : NULL;
    if (proc) {
        INT_PTR r = proc(h, msg, wp, lp);
        if (r) {
            /* these answer through the return value; the rest through DWLP_MSGRESULT */
            if (msg == WM_INITDIALOG || (msg >= 0x0132 && msg <= 0x0138) || msg == 0x0129 /* WM_QUERYDRAGICON */)
                return r;
            return GetWindowLongPtrA(h, DWLP_MSGRESULT);
        }
    }
    switch (msg) {
    case WM_CLOSE:                          /* like pressing Cancel */
        PostMessageA(h, WM_COMMAND, IDCANCEL, (LPARAM)GetDlgItem(h, IDCANCEL));
        return 0;
    case WM_INITDIALOG:
        return 1;
    }
    return defproc(w, msg, wp, lp, FALSE);
}

typedef struct { const uint8_t *p; } rd_t;
static WORD rw(rd_t *r) { WORD v = *(const WORD *)r->p; r->p += 2; return v; }
static DWORD rdw(rd_t *r) { DWORD v = *(const DWORD *)r->p; r->p += 4; return v; }
static void align4(rd_t *r) { r->p = (const uint8_t *)(((uintptr_t)r->p + 3) & ~(uintptr_t)3); }

/* a name in a template: none, a number (0xFFFF then the number), or a string */
static const WCHAR *sz_or_ord(rd_t *r, WORD *ord)
{
    *ord = 0;
    WORD first = *(const WORD *)r->p;
    if (first == 0) {
        r->p += 2;
        return NULL;
    }
    if (first == 0xFFFF) {
        r->p += 2;
        *ord = rw(r);
        return NULL;
    }
    const WCHAR *s = (const WCHAR *)r->p;
    while (rw(r))
        ;
    return s;
}

static const char *const ctl_classes[6] = { "BUTTON", "EDIT", "STATIC", "LISTBOX", "SCROLLBAR", "COMBOBOX" };

static HWND make_dialog(HINSTANCE inst, const uint8_t *t, HWND owner, DLGPROC proc, LPARAM lp, BOOL modal)
{
    if (!t)
        return NULL;
    rd_t r = { t };
    BOOL ex = ((const WORD *)t)[0] == 1 && ((const WORD *)t)[1] == 0xFFFF;
    DWORD style, exstyle;
    WORD n;
    if (ex) {
        r.p += 4 + 4;                           /* version, signature, help id */
        exstyle = rdw(&r);
        style = rdw(&r);
    } else {
        style = rdw(&r);
        exstyle = rdw(&r);
    }
    n = rw(&r);
    short x = (short)rw(&r), y = (short)rw(&r), cx = (short)rw(&r), cy = (short)rw(&r);
    WORD ord;
    sz_or_ord(&r, &ord);                        /* menu */
    sz_or_ord(&r, &ord);                        /* class: always ours here */
    const WCHAR *title = sz_or_ord(&r, &ord);
    if (style & DS_SETFONT) {
        rw(&r);                                 /* point size */
        if (ex) {
            rw(&r);                             /* weight */
            r.p += 2;                           /* italic, charset */
        }
        WORD o;
        sz_or_ord(&r, &o);                      /* typeface */
    }
    char title8[128] = "";
    if (title)
        w_to_utf8(title, -1, title8, sizeof title8);
    /* the window: client size from dialog units, centred on the screen */
    frame_ext();
    int cw = cx * DLU_X / 4, ch = cy * DLU_Y / 8;
    int fx = ext[4] + ext[6], fy = ext[5] + ext[7];
    int32_t info[8] = { 800, 600 };
    SYS2(SYS_WIN_INFO, 0, info);
    int wx = (info[0] - cw - fx) / 2, wy = (info[1] - ch - fy) / 3;
    (void)x, (void)y;
    DWORD wstyle = (style & ~(WS_CHILD | WS_VISIBLE | DS_SETFONT | DS_MODALFRAME | DS_CENTER)) | WS_CAPTION | WS_SYSMENU;
    if (!modal && !(style & WS_CHILD))
        wstyle |= style & WS_VISIBLE;
    HWND h = create(exstyle, "#32770", title8, FALSE, wstyle & ~WS_VISIBLE, wx, wy, cw + fx, ch + fy, owner, NULL, inst, NULL);
    wnd_t *w = W(h);
    if (!w)
        return NULL;
    w->dlg = alloc(sizeof(dlg_t));
    w->dlg->modal = modal;
    SetWindowLongPtrA(h, DWLP_DLGPROC, (LONG_PTR)proc);
    /* the controls */
    HWND first = NULL;
    for (int i = 0; i < n; i++) {
        align4(&r);
        DWORD cstyle, cex, id;
        if (ex) {
            rdw(&r);                            /* help id */
            cex = rdw(&r);
            cstyle = rdw(&r);
        } else {
            cstyle = rdw(&r);
            cex = rdw(&r);
        }
        short ix = (short)rw(&r), iy = (short)rw(&r), icx = (short)rw(&r), icy = (short)rw(&r);
        id = ex ? rdw(&r) : rw(&r);
        WORD cls_ord, text_ord;
        const WCHAR *cls = sz_or_ord(&r, &cls_ord);
        const WCHAR *text = sz_or_ord(&r, &text_ord);
        WORD extra = rw(&r);
        r.p += extra;
        char cls8[64], text8[256] = "";
        if (cls)
            w_to_utf8(cls, -1, cls8, sizeof cls8);
        else
            w_strncpy0(cls8, cls_ord >= 0x80 && cls_ord <= 0x85 ? ctl_classes[cls_ord - 0x80] : "STATIC", sizeof cls8);
        if (text)
            w_to_utf8(text, -1, text8, sizeof text8);
        HWND c = create(cex, cls8, text8, FALSE, cstyle | WS_CHILD, ix * DLU_X / 4, iy * DLU_Y / 8, icx * DLU_X / 4,
                        icy * DLU_Y / 8, h, (HMENU)(uintptr_t)id, inst, NULL);
        if (c && !first && (cstyle & WS_TABSTOP))
            first = c;
    }
    if (dlg_wndproc(h, WM_INITDIALOG, (WPARAM)first, lp) && first)
        SetFocus(first);
    if (modal || (style & WS_VISIBLE))
        ShowWindow(h, SW_SHOW);
    return h;
}

static const uint8_t *dialog_template(HINSTANCE inst, LPCWSTR name)
{
    return resource(inst, name, (LPCWSTR)RT_DIALOG, NULL);
}

EXPORT BOOL WINAPI EndDialog(HWND h, INT_PTR result)
{
    wnd_t *w = W(h);
    if (!w || !w->dlg)
        return FALSE;
    w->dlg->ended = TRUE;
    w->dlg->result = result;
    if (!w->dlg->modal)
        ShowWindow(h, SW_HIDE);
    return TRUE;
}

static HWND next_tab(wnd_t *dlg, wnd_t *from, BOOL back)
{
    wnd_t *list[128];
    int n = 0, at = -1;
    for (wnd_t *c = dlg->child; c && n < 128; c = c->next)
        if ((c->style & WS_TABSTOP) && c->visible && c->enabled) {
            if (c == from)
                at = n;
            list[n++] = c;
        }
    if (!n)
        return NULL;
    at = at < 0 ? 0 : (at + (back ? n - 1 : 1)) % n;
    return (HWND)list[at];
}

EXPORT BOOL WINAPI IsDialogMessageA(HWND h, LPMSG m)
{
    wnd_t *d = W(h), *t = W(m->hwnd);
    if (!d || !t || (t != d && top_of(t) != d))
        return FALSE;
    if (m->message == WM_KEYDOWN) {
        BOOL multiline = t->cls->proc == edit_proc && (t->style & ES_MULTILINE);
        switch (m->wParam) {
        case VK_TAB: {
            HWND n = next_tab(d, focus, (key_mods & RIBOS_MOD_SHIFT) != 0);
            if (n)
                SetFocus(n);
            drop_char_for(m->hwnd);
            return TRUE;
        }
        case VK_RETURN:
            if (multiline && (t->style & 0x1000 /* ES_WANTRETURN */))
                break;
            {
                int id = IDOK;
                for (wnd_t *c = d->child; c; c = c->next)
                    if (c->cls->proc == button_proc && (c->style & 0xF) == BS_DEFPUSHBUTTON)
                        id = (int)c->id;
                drop_char_for(m->hwnd);
                PostMessageA(h, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)GetDlgItem(h, id));
            }
            return TRUE;
        case VK_ESCAPE:
            drop_char_for(m->hwnd);
            PostMessageA(h, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), (LPARAM)GetDlgItem(h, IDCANCEL));
            return TRUE;
        }
    }
    TranslateMessage(m);
    DispatchMessageA(m);
    return TRUE;
}
EXPORT BOOL WINAPI IsDialogMessageW(HWND h, LPMSG m) { return IsDialogMessageA(h, m); }

static INT_PTR run_modal(HWND h, HWND owner)
{
    wnd_t *w = W(h);
    if (!w)
        return -1;
    BOOL owner_was = owner ? IsWindowEnabled(owner) : FALSE;
    if (owner)
        EnableWindow(owner, FALSE);
    MSG m;
    INT_PTR result = -1;
    while (W(h) && !w->dlg->ended) {
        if (!GetMessageA(&m, NULL, 0, 0)) {
            PostQuitMessage((int)m.wParam);     /* for the main loop */
            break;
        }
        if (!IsDialogMessageA(h, &m)) {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
    if (W(h)) {
        result = w->dlg->result;
        DestroyWindow(h);
    }
    if (owner) {
        EnableWindow(owner, owner_was);
        SetActiveWindow(owner);
    }
    return result;
}

EXPORT INT_PTR WINAPI DialogBoxIndirectParamW(HINSTANCE inst, LPCDLGTEMPLATEW t, HWND owner, DLGPROC proc, LPARAM lp)
{
    return run_modal(make_dialog(inst, (const uint8_t *)t, owner, proc, lp, TRUE), owner);
}
EXPORT INT_PTR WINAPI DialogBoxIndirectParamA(HINSTANCE inst, LPCDLGTEMPLATEA t, HWND owner, DLGPROC proc, LPARAM lp)
{
    return DialogBoxIndirectParamW(inst, t, owner, proc, lp);
}
EXPORT INT_PTR WINAPI DialogBoxParamW(HINSTANCE inst, LPCWSTR name, HWND owner, DLGPROC proc, LPARAM lp)
{
    const uint8_t *t = dialog_template(inst, name);
    return t ? run_modal(make_dialog(inst, t, owner, proc, lp, TRUE), owner) : -1;
}
EXPORT INT_PTR WINAPI DialogBoxParamA(HINSTANCE inst, LPCSTR name, HWND owner, DLGPROC proc, LPARAM lp)
{
    WCHAR b[128];
    return DialogBoxParamW(inst, wname(name, b), owner, proc, lp);
}
EXPORT HWND WINAPI CreateDialogIndirectParamW(HINSTANCE inst, LPCDLGTEMPLATEW t, HWND owner, DLGPROC proc, LPARAM lp)
{
    return make_dialog(inst, (const uint8_t *)t, owner, proc, lp, FALSE);
}
EXPORT HWND WINAPI CreateDialogIndirectParamA(HINSTANCE inst, LPCDLGTEMPLATEA t, HWND owner, DLGPROC proc, LPARAM lp)
{
    return make_dialog(inst, (const uint8_t *)t, owner, proc, lp, FALSE);
}
EXPORT HWND WINAPI CreateDialogParamW(HINSTANCE inst, LPCWSTR name, HWND owner, DLGPROC proc, LPARAM lp)
{
    return make_dialog(inst, dialog_template(inst, name), owner, proc, lp, FALSE);
}
EXPORT HWND WINAPI CreateDialogParamA(HINSTANCE inst, LPCSTR name, HWND owner, DLGPROC proc, LPARAM lp)
{
    WCHAR b[128];
    return CreateDialogParamW(inst, wname(name, b), owner, proc, lp);
}

EXPORT LONG WINAPI GetDialogBaseUnits(void) { return MAKELONG(DLU_X, DLU_Y); }
EXPORT BOOL WINAPI MapDialogRect(HWND h, LPRECT r)
{
    r->left = r->left * DLU_X / 4;
    r->right = r->right * DLU_X / 4;
    r->top = r->top * DLU_Y / 8;
    r->bottom = r->bottom * DLU_Y / 8;
    return TRUE;
}
