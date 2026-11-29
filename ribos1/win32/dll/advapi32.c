/* RibOS - advapi32.dll: the registry, and a few security and crypto calls.
 *
 * The registry is a text file, C:\Windows\System32\config\registry.txt,
 * shared by every program: a line "K<tab>path" for each key and
 * "V<tab>name<tab>type<tab>hex bytes" for each of its values. Opening or
 * creating a key reads the file again (so changes by other programs show
 * up); every change writes it out. Strings are kept as UTF-8, so the A and
 * W functions see the same values. */
#include "w32.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))

#define REG_FILE "Windows/System32/config/registry.txt"
#define MAX_OPEN 256
#define PATH_MAX_ 300

typedef struct { int key; char *name; DWORD type, len; BYTE *data; } rval_t;

static char **keys;
static int nkeys, cap_keys;
static rval_t *vals;
static int nvals, cap_vals;
static char open_path[MAX_OPEN][PATH_MAX_];
static bool open_used[MAX_OPEN];
static volatile LONG lock;

static void take(void) { while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE)) Sleep(0); }
static void give(void) { __atomic_store_n(&lock, 0, __ATOMIC_RELEASE); }

static void *mem(size_t n) { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n ? n : 1); }
static void unmem(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
static char *dup(const char *s)
{
    int n = w_strlen(s);
    char *d = mem(n + 1);
    if (d)
        w_memcpy(d, s, n + 1);
    return d;
}

/* ---- the tree ----------------------------------------------------------------------- */

static int find_key(const char *path)
{
    for (int i = 0; i < nkeys; i++)
        if (keys[i] && !w_stricmp(keys[i], path))
            return i;
    return -1;
}

static int add_key(const char *path)
{
    int k = find_key(path);
    if (k >= 0)
        return k;
    /* the parents first */
    char parent[PATH_MAX_];
    w_strncpy0(parent, path, sizeof parent);
    char *slash = NULL;
    for (char *p = parent; *p; p++)
        if (*p == '\\')
            slash = p;
    if (slash) {
        *slash = 0;
        if (add_key(parent) < 0)
            return -1;
    }
    if (nkeys == cap_keys) {
        int cap = cap_keys ? cap_keys * 2 : 64;
        char **nk = mem(cap * sizeof *nk);
        if (!nk)
            return -1;
        if (keys)
            w_memcpy(nk, keys, nkeys * sizeof *nk);
        unmem(keys);
        keys = nk;
        cap_keys = cap;
    }
    keys[nkeys] = dup(path);
    return keys[nkeys] ? nkeys++ : -1;
}

static int find_val(int key, const char *name)
{
    for (int i = 0; i < nvals; i++)
        if (vals[i].key == key && vals[i].name && !w_stricmp(vals[i].name, name))
            return i;
    return -1;
}

static bool set_val(int key, const char *name, DWORD type, const void *data, DWORD len)
{
    int v = find_val(key, name);
    if (v < 0) {
        if (nvals == cap_vals) {
            int cap = cap_vals ? cap_vals * 2 : 128;
            rval_t *nv = mem(cap * sizeof *nv);
            if (!nv)
                return false;
            if (vals)
                w_memcpy(nv, vals, nvals * sizeof *nv);
            unmem(vals);
            vals = nv;
            cap_vals = cap;
        }
        v = nvals++;
        vals[v].key = key;
        vals[v].name = dup(name);
    } else {
        unmem(vals[v].data);
    }
    vals[v].type = type;
    vals[v].len = len;
    vals[v].data = mem(len);
    if (len && data)
        w_memcpy(vals[v].data, data, len);
    return true;
}

static void clear(void)
{
    for (int i = 0; i < nkeys; i++)
        unmem(keys[i]);
    for (int i = 0; i < nvals; i++) {
        unmem(vals[i].name);
        unmem(vals[i].data);
    }
    nkeys = nvals = 0;
}

/* ---- the file -------------------------------------------------------------------------- */

static int hexval(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }

static void defaults(void)
{
    static const char root[] = "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    int k = add_key(root);
    DWORD ten = 10, zero = 0;
    set_val(k, "ProductName", REG_SZ, "RibOS 10", 9);
    set_val(k, "DisplayVersion", REG_SZ, "RibOS 10", 9);
    set_val(k, "EditionID", REG_SZ, "Professional", 13);
    set_val(k, "CurrentVersion", REG_SZ, "6.3", 4);
    set_val(k, "CurrentBuild", REG_SZ, "19045", 6);
    set_val(k, "CurrentBuildNumber", REG_SZ, "19045", 6);
    set_val(k, "CurrentMajorVersionNumber", REG_DWORD, &ten, 4);
    set_val(k, "CurrentMinorVersionNumber", REG_DWORD, &zero, 4);
    set_val(k, "SystemRoot", REG_SZ, "C:\\Windows", 11);
    k = add_key("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion");
    set_val(k, "ProgramFilesDir", REG_SZ, "C:\\Program Files", 17);
    set_val(k, "ProgramFilesDir (x86)", REG_SZ, "C:\\Program Files (x64)", 23);
    k = add_key("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0");
    set_val(k, "ProcessorNameString", REG_SZ, "ARM64 processor", 16);
    add_key("HKEY_CURRENT_USER\\Software");
    add_key("HKEY_CURRENT_USER\\Control Panel\\Desktop");
    add_key("HKEY_CLASSES_ROOT");
    add_key("HKEY_USERS");
}

static void save(void);

static void load(void)
{
    clear();
    sl_t size = SYS1(SYS_FILE_SIZE, REG_FILE);
    if (size <= 0) {
        defaults();
        save();
        return;
    }
    char *buf = mem(size + 1);
    if (!buf)
        return;
    SYS3(SYS_FILE_READ, REG_FILE, buf, size);
    int key = -1;
    for (char *line = buf, *next; line && *line; line = next) {
        next = line;
        while (*next && *next != '\n')
            next++;
        if (*next)
            *next++ = 0;
        else
            next = NULL;
        if (line[0] == 'K' && line[1] == '\t') {
            key = add_key(line + 2);
        } else if (line[0] == 'V' && line[1] == '\t' && key >= 0) {
            char *name = line + 2, *t = name;
            while (*t && *t != '\t')
                t++;
            if (!*t)
                continue;
            *t++ = 0;
            DWORD type = 0;
            while (*t >= '0' && *t <= '9')
                type = type * 10 + (*t++ - '0');
            if (*t++ != '\t')
                continue;
            int n = w_strlen(t) / 2;
            BYTE *data = mem(n);
            for (int i = 0; i < n; i++)
                data[i] = (BYTE)(hexval(t[2 * i]) << 4 | hexval(t[2 * i + 1]));
            set_val(key, name, type, data, n);
            unmem(data);
        }
    }
    unmem(buf);
    if (find_key("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion") < 0)
        defaults();
}

static void save(void)
{
    size_t size = 64;
    for (int i = 0; i < nkeys; i++)
        size += w_strlen(keys[i]) + 4;
    for (int i = 0; i < nvals; i++)
        size += w_strlen(vals[i].name) + 16 + vals[i].len * 2;
    char *buf = mem(size), *p = buf;
    if (!buf)
        return;
    static const char hex[] = "0123456789abcdef";
    for (int k = 0; k < nkeys; k++) {
        if (!keys[k])
            continue;
        p += w_snprintf(p, size - (p - buf), "K\t%s\n", keys[k]);
        for (int i = 0; i < nvals; i++) {
            if (vals[i].key != k || !vals[i].name)
                continue;
            p += w_snprintf(p, size - (p - buf), "V\t%s\t%lu\t", vals[i].name, vals[i].type);
            for (DWORD b = 0; b < vals[i].len; b++) {
                *p++ = hex[vals[i].data[b] >> 4];
                *p++ = hex[vals[i].data[b] & 15];
            }
            *p++ = '\n';
        }
    }
    SYS1(SYS_MKDIR, "Windows/System32/config");
    SYS3(SYS_FILE_WRITE, REG_FILE, buf, p - buf);
    unmem(buf);
}

/* ---- handles -------------------------------------------------------------------------- */

static const char *root_name(HKEY h)
{
    switch ((uintptr_t)h) {
    case 0x80000000: return "HKEY_CLASSES_ROOT";
    case 0x80000001: return "HKEY_CURRENT_USER";
    case 0x80000002: return "HKEY_LOCAL_MACHINE";
    case 0x80000003: return "HKEY_USERS";
    case 0x80000005: return "HKEY_CURRENT_CONFIG";
    default:         return NULL;
    }
}

/* the full path of key h, or NULL */
static const char *path_of(HKEY h)
{
    const char *r = root_name(h);
    if (r)
        return r;
    uintptr_t i = (uintptr_t)h / 16 - 1;
    if ((uintptr_t)h % 16 || i >= MAX_OPEN || !open_used[i])
        return NULL;
    return open_path[i];
}

static void join(HKEY h, const char *sub, char *out)
{
    const char *base = path_of(h);
    int n = w_snprintf(out, PATH_MAX_, "%s", base ? base : "");
    if (sub && *sub) {
        while (*sub == '\\')
            sub++;
        n += w_snprintf(out + n, PATH_MAX_ - n, "\\%s", sub);
    }
    while (n > 0 && out[n - 1] == '\\')         /* "Software\" means "Software" */
        out[--n] = 0;
}

static HKEY new_handle(const char *path)
{
    for (int i = 0; i < MAX_OPEN; i++)
        if (!open_used[i]) {
            open_used[i] = true;
            w_strncpy0(open_path[i], path, PATH_MAX_);
            return (HKEY)(uintptr_t)((i + 1) * 16);
        }
    return NULL;
}

/* ---- the A functions ----------------------------------------------------------------- */

EXPORT LSTATUS WINAPI RegOpenKeyExA(HKEY h, LPCSTR sub, DWORD opt, REGSAM sam, PHKEY out)
{
    if (!path_of(h))
        return ERROR_INVALID_HANDLE;
    char path[PATH_MAX_];
    join(h, sub, path);
    take();
    load();
    bool there = find_key(path) >= 0 || (root_name(h) && (!sub || !*sub));
    HKEY k = there ? new_handle(path) : NULL;
    give();
    if (!there)
        return ERROR_FILE_NOT_FOUND;
    if (!k)
        return ERROR_TOO_MANY_OPEN_FILES;
    *out = k;
    return ERROR_SUCCESS;
}

EXPORT LSTATUS WINAPI RegOpenKeyA(HKEY h, LPCSTR sub, PHKEY out) { return RegOpenKeyExA(h, sub, 0, 0, out); }

EXPORT LSTATUS WINAPI RegCreateKeyExA(HKEY h, LPCSTR sub, DWORD res, LPSTR cls, DWORD opt, REGSAM sam,
                                      LPSECURITY_ATTRIBUTES sa, PHKEY out, LPDWORD disp)
{
    if (!path_of(h))
        return ERROR_INVALID_HANDLE;
    char path[PATH_MAX_];
    join(h, sub, path);
    take();
    load();
    bool existed = find_key(path) >= 0;
    int k = add_key(path);
    if (!existed && k >= 0)
        save();
    HKEY hk = k >= 0 ? new_handle(path) : NULL;
    give();
    if (!hk)
        return ERROR_OUTOFMEMORY;
    if (disp)
        *disp = existed ? REG_OPENED_EXISTING_KEY : REG_CREATED_NEW_KEY;
    *out = hk;
    return ERROR_SUCCESS;
}

EXPORT LSTATUS WINAPI RegCreateKeyA(HKEY h, LPCSTR sub, PHKEY out)
{
    return RegCreateKeyExA(h, sub, 0, NULL, 0, 0, NULL, out, NULL);
}

EXPORT LSTATUS WINAPI RegCloseKey(HKEY h)
{
    uintptr_t i = (uintptr_t)h / 16 - 1;
    if (root_name(h))
        return ERROR_SUCCESS;
    if ((uintptr_t)h % 16 || i >= MAX_OPEN || !open_used[i])
        return ERROR_INVALID_HANDLE;
    open_used[i] = false;
    return ERROR_SUCCESS;
}

EXPORT LSTATUS WINAPI RegFlushKey(HKEY h) { return ERROR_SUCCESS; }
EXPORT LSTATUS WINAPI RegNotifyChangeKeyValue(HKEY h, BOOL sub, DWORD f, HANDLE ev, BOOL async) { return ERROR_SUCCESS; }

/* copy a value out, Windows style: the size always, the data if it fits */
static LSTATUS give_value(const rval_t *v, LPDWORD type, LPBYTE data, LPDWORD cb)
{
    if (type)
        *type = v->type;
    if (!cb)
        return data ? ERROR_INVALID_PARAMETER : ERROR_SUCCESS;
    DWORD room = *cb;
    *cb = v->len;
    if (!data)
        return ERROR_SUCCESS;
    if (room < v->len)
        return ERROR_MORE_DATA;
    w_memcpy(data, v->data, v->len);
    return ERROR_SUCCESS;
}

EXPORT LSTATUS WINAPI RegQueryValueExA(HKEY h, LPCSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD cb)
{
    const char *path = path_of(h);
    if (!path)
        return ERROR_INVALID_HANDLE;
    take();
    int k = find_key(path), v = k >= 0 ? find_val(k, name ? name : "") : -1;
    LSTATUS r = v < 0 ? ERROR_FILE_NOT_FOUND : give_value(&vals[v], type, data, cb);
    give();
    return r;
}

EXPORT LSTATUS WINAPI RegSetValueExA(HKEY h, LPCSTR name, DWORD res, DWORD type, const BYTE *data, DWORD cb)
{
    const char *path = path_of(h);
    if (!path)
        return ERROR_INVALID_HANDLE;
    take();
    load();
    int k = add_key(path);
    bool ok = k >= 0 && set_val(k, name ? name : "", type, data, cb);
    if (ok)
        save();
    give();
    return ok ? ERROR_SUCCESS : ERROR_OUTOFMEMORY;
}

EXPORT LSTATUS WINAPI RegDeleteValueA(HKEY h, LPCSTR name)
{
    const char *path = path_of(h);
    if (!path)
        return ERROR_INVALID_HANDLE;
    take();
    load();
    int k = find_key(path), v = k >= 0 ? find_val(k, name ? name : "") : -1;
    if (v >= 0) {
        unmem(vals[v].name);
        unmem(vals[v].data);
        vals[v] = vals[--nvals];
        save();
    }
    give();
    return v >= 0 ? ERROR_SUCCESS : ERROR_FILE_NOT_FOUND;
}

/* the key and everything under it */
EXPORT LSTATUS WINAPI RegDeleteTreeA(HKEY h, LPCSTR sub)
{
    if (!path_of(h))
        return ERROR_INVALID_HANDLE;
    char path[PATH_MAX_];
    join(h, sub, path);
    int pl = w_strlen(path);
    take();
    load();
    bool found = false;
    for (int k = 0; k < nkeys; k++) {
        if (!keys[k] || w_strlen(keys[k]) < pl)
            continue;
        char saved = keys[k][pl];
        keys[k][pl] = 0;
        bool under = !w_stricmp(keys[k], path) && (saved == 0 || saved == '\\');
        keys[k][pl] = saved;
        if (!under)
            continue;
        found = true;
        for (int i = nvals - 1; i >= 0; i--)
            if (vals[i].key == k) {
                unmem(vals[i].name);
                unmem(vals[i].data);
                vals[i] = vals[--nvals];
            }
        unmem(keys[k]);
        keys[k] = NULL;                         /* values keep their key numbers */
    }
    if (found)
        save();
    give();
    return found ? ERROR_SUCCESS : ERROR_FILE_NOT_FOUND;
}

EXPORT LSTATUS WINAPI RegDeleteKeyA(HKEY h, LPCSTR sub) { return RegDeleteTreeA(h, sub); }
EXPORT LSTATUS WINAPI RegDeleteKeyExA(HKEY h, LPCSTR sub, REGSAM sam, DWORD res) { return RegDeleteTreeA(h, sub); }

/* the index'th direct sub key's name */
static const char *child(const char *path, DWORD index)
{
    int pl = w_strlen(path);
    for (int k = 0; k < nkeys; k++) {
        const char *s = keys[k];
        if (!s || w_strlen(s) <= pl + 1 || s[pl] != '\\')
            continue;
        bool same = true;
        for (int i = 0; i < pl && same; i++)
            same = w_tolower(s[i]) == w_tolower(path[i]);
        bool direct = true;
        for (const char *c = s + pl + 1; *c && direct; c++)
            direct = *c != '\\';
        if (same && direct && index-- == 0)
            return s + pl + 1;
    }
    return NULL;
}

EXPORT LSTATUS WINAPI RegEnumKeyExA(HKEY h, DWORD index, LPSTR name, LPDWORD cch, LPDWORD res, LPSTR cls,
                                    LPDWORD ccls, PFILETIME t)
{
    const char *path = path_of(h);
    if (!path)
        return ERROR_INVALID_HANDLE;
    take();
    const char *c = child(path, index);
    LSTATUS r = ERROR_NO_MORE_ITEMS;
    if (c) {
        DWORD n = w_strlen(c);
        if (n + 1 > *cch) {
            r = ERROR_MORE_DATA;
        } else {
            w_memcpy(name, c, n + 1);
            r = ERROR_SUCCESS;
        }
        *cch = n;
        if (ccls)
            *ccls = 0;
    }
    give();
    return r;
}

EXPORT LSTATUS WINAPI RegEnumKeyA(HKEY h, DWORD index, LPSTR name, DWORD cch)
{
    return RegEnumKeyExA(h, index, name, &cch, NULL, NULL, NULL, NULL);
}

EXPORT LSTATUS WINAPI RegEnumValueA(HKEY h, DWORD index, LPSTR name, LPDWORD cch, LPDWORD res, LPDWORD type,
                                    LPBYTE data, LPDWORD cb)
{
    const char *path = path_of(h);
    if (!path)
        return ERROR_INVALID_HANDLE;
    take();
    int k = find_key(path);
    LSTATUS r = ERROR_NO_MORE_ITEMS;
    for (int i = 0; i < nvals && k >= 0; i++) {
        if (vals[i].key != k || index-- != 0)
            continue;
        DWORD n = w_strlen(vals[i].name);
        if (n + 1 > *cch) {
            *cch = n;
            r = ERROR_MORE_DATA;
            break;
        }
        w_memcpy(name, vals[i].name, n + 1);
        *cch = n;
        r = give_value(&vals[i], type, data, cb);
        break;
    }
    give();
    return r;
}

EXPORT LSTATUS WINAPI RegQueryInfoKeyA(HKEY h, LPSTR cls, LPDWORD ccls, LPDWORD res, LPDWORD subkeys,
                                       LPDWORD max_sub, LPDWORD max_cls, LPDWORD values, LPDWORD max_name,
                                       LPDWORD max_data, LPDWORD sec, PFILETIME t)
{
    const char *path = path_of(h);
    if (!path)
        return ERROR_INVALID_HANDLE;
    take();
    DWORD ns = 0, ms = 0, nv = 0, mn = 0, md = 0;
    for (const char *c; (c = child(path, ns)); ns++)
        ms = MAX(ms, (DWORD)w_strlen(c));
    int k = find_key(path);
    for (int i = 0; i < nvals && k >= 0; i++)
        if (vals[i].key == k) {
            nv++;
            mn = MAX(mn, (DWORD)w_strlen(vals[i].name));
            md = MAX(md, vals[i].len);
        }
    give();
    if (ccls) *ccls = 0;
    if (cls) *cls = 0;
    if (subkeys) *subkeys = ns;
    if (max_sub) *max_sub = ms;
    if (max_cls) *max_cls = 0;
    if (values) *values = nv;
    if (max_name) *max_name = mn;
    if (max_data) *max_data = md * 2;           /* room for the W form of strings */
    if (sec) *sec = 0;
    if (t) w_memset(t, 0, sizeof *t);
    return ERROR_SUCCESS;
}

EXPORT LSTATUS WINAPI RegGetValueA(HKEY h, LPCSTR sub, LPCSTR name, DWORD flags, LPDWORD type, PVOID data, LPDWORD cb)
{
    HKEY k = h;
    if (sub && *sub) {
        LSTATUS r = RegOpenKeyExA(h, sub, 0, 0, &k);
        if (r)
            return r;
    }
    LSTATUS r = RegQueryValueExA(k, name, NULL, type, data, cb);
    if (k != h)
        RegCloseKey(k);
    return r;
}

/* ---- the W functions: UTF-16 names, and strings converted both ways ----------------------- */

static bool is_text(DWORD type) { return type == REG_SZ || type == REG_EXPAND_SZ || type == REG_MULTI_SZ; }
static void a8(LPCWSTR w, char *out, int max) { if (w) w_to_utf8(w, -1, out, max); else out[0] = 0; }

EXPORT LSTATUS WINAPI RegOpenKeyExW(HKEY h, LPCWSTR sub, DWORD opt, REGSAM sam, PHKEY out)
{
    char s[PATH_MAX_];
    a8(sub, s, sizeof s);
    return RegOpenKeyExA(h, s, opt, sam, out);
}
EXPORT LSTATUS WINAPI RegOpenKeyW(HKEY h, LPCWSTR sub, PHKEY out) { return RegOpenKeyExW(h, sub, 0, 0, out); }
EXPORT LSTATUS WINAPI RegCreateKeyExW(HKEY h, LPCWSTR sub, DWORD res, LPWSTR cls, DWORD opt, REGSAM sam,
                                      LPSECURITY_ATTRIBUTES sa, PHKEY out, LPDWORD disp)
{
    char s[PATH_MAX_];
    a8(sub, s, sizeof s);
    return RegCreateKeyExA(h, s, res, NULL, opt, sam, sa, out, disp);
}
EXPORT LSTATUS WINAPI RegCreateKeyW(HKEY h, LPCWSTR sub, PHKEY out)
{
    return RegCreateKeyExW(h, sub, 0, NULL, 0, 0, NULL, out, NULL);
}

EXPORT LSTATUS WINAPI RegQueryValueExW(HKEY h, LPCWSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD cb)
{
    char n[256];
    a8(name, n, sizeof n);
    DWORD t, len = 0;
    LSTATUS r = RegQueryValueExA(h, n, NULL, &t, NULL, &len);
    if (r)
        return r;
    if (type)
        *type = t;
    BYTE *buf = mem(len + 2);
    if (!buf)
        return ERROR_OUTOFMEMORY;
    RegQueryValueExA(h, n, NULL, NULL, buf, &len);
    if (is_text(t)) {
        /* UTF-8 to UTF-16, keeping the zeros (REG_MULTI_SZ has several) */
        WCHAR *w = mem((len + 2) * sizeof(WCHAR));
        DWORD wn = 0;
        for (DWORD i = 0; i < len;) {
            DWORD j = i;
            while (j < len && buf[j])
                j++;
            wn += w_from_utf8((char *)buf + i, j - i, w + wn, len + 2 - wn) ;
            if (j < len)
                w[wn++] = 0;
            i = j + 1;
        }
        unmem(buf);
        buf = (BYTE *)w;
        len = wn * sizeof(WCHAR);
    }
    rval_t v = { 0, NULL, t, len, buf };
    r = give_value(&v, NULL, data, cb);
    unmem(buf);
    return r;
}

EXPORT LSTATUS WINAPI RegSetValueExW(HKEY h, LPCWSTR name, DWORD res, DWORD type, const BYTE *data, DWORD cb)
{
    char n[256];
    a8(name, n, sizeof n);
    if (!is_text(type) || !data)
        return RegSetValueExA(h, n, res, type, data, cb);
    const WCHAR *w = (const WCHAR *)data;
    DWORD wn = cb / sizeof(WCHAR), out = 0;
    char *buf = mem(wn * 3 + 2);
    for (DWORD i = 0; i < wn;) {
        DWORD j = i;
        while (j < wn && w[j])
            j++;
        out += w_to_utf8(w + i, j - i, buf + out, wn * 3 + 2 - out);
        if (j < wn)
            buf[out++] = 0;
        i = j + 1;
    }
    LSTATUS r = RegSetValueExA(h, n, res, type, (BYTE *)buf, out);
    unmem(buf);
    return r;
}

EXPORT LSTATUS WINAPI RegDeleteValueW(HKEY h, LPCWSTR name)
{
    char n[256];
    a8(name, n, sizeof n);
    return RegDeleteValueA(h, n);
}
EXPORT LSTATUS WINAPI RegDeleteTreeW(HKEY h, LPCWSTR sub)
{
    char s[PATH_MAX_];
    a8(sub, s, sizeof s);
    return RegDeleteTreeA(h, s);
}
EXPORT LSTATUS WINAPI RegDeleteKeyW(HKEY h, LPCWSTR sub) { return RegDeleteTreeW(h, sub); }
EXPORT LSTATUS WINAPI RegDeleteKeyExW(HKEY h, LPCWSTR sub, REGSAM sam, DWORD res) { return RegDeleteTreeW(h, sub); }

EXPORT LSTATUS WINAPI RegEnumKeyExW(HKEY h, DWORD index, LPWSTR name, LPDWORD cch, LPDWORD res, LPWSTR cls,
                                    LPDWORD ccls, PFILETIME t)
{
    char n[PATH_MAX_];
    DWORD c = sizeof n;
    LSTATUS r = RegEnumKeyExA(h, index, n, &c, NULL, NULL, NULL, t);
    if (r)
        return r;
    if (c + 1 > *cch) {
        *cch = c;
        return ERROR_MORE_DATA;
    }
    *cch = w_from_utf8(n, -1, name, *cch);
    if (ccls)
        *ccls = 0;
    return ERROR_SUCCESS;
}
EXPORT LSTATUS WINAPI RegEnumKeyW(HKEY h, DWORD index, LPWSTR name, DWORD cch)
{
    return RegEnumKeyExW(h, index, name, &cch, NULL, NULL, NULL, NULL);
}

EXPORT LSTATUS WINAPI RegEnumValueW(HKEY h, DWORD index, LPWSTR name, LPDWORD cch, LPDWORD res, LPDWORD type,
                                    LPBYTE data, LPDWORD cb)
{
    char n[256];
    DWORD c = sizeof n, t;
    LSTATUS r = RegEnumValueA(h, index, n, &c, NULL, &t, NULL, NULL);
    if (r)
        return r;
    if (c + 1 > *cch) {
        *cch = c;
        return ERROR_MORE_DATA;
    }
    *cch = w_from_utf8(n, -1, name, *cch);
    if (type)
        *type = t;
    WCHAR wn[256];
    w_from_utf8(n, -1, wn, 256);
    return data || cb ? RegQueryValueExW(h, wn, NULL, NULL, data, cb) : ERROR_SUCCESS;
}

EXPORT LSTATUS WINAPI RegQueryInfoKeyW(HKEY h, LPWSTR cls, LPDWORD ccls, LPDWORD res, LPDWORD subkeys,
                                       LPDWORD max_sub, LPDWORD max_cls, LPDWORD values, LPDWORD max_name,
                                       LPDWORD max_data, LPDWORD sec, PFILETIME t)
{
    return RegQueryInfoKeyA(h, NULL, ccls, res, subkeys, max_sub, max_cls, values, max_name, max_data, sec, t);
}

EXPORT LSTATUS WINAPI RegGetValueW(HKEY h, LPCWSTR sub, LPCWSTR name, DWORD flags, LPDWORD type, PVOID data, LPDWORD cb)
{
    HKEY k = h;
    if (sub && *sub) {
        LSTATUS r = RegOpenKeyExW(h, sub, 0, 0, &k);
        if (r)
            return r;
    }
    LSTATUS r = RegQueryValueExW(k, name, NULL, type, data, cb);
    if (k != h)
        RegCloseKey(k);
    return r;
}

/* ---- the rest of advapi32 that programs reach for ------------------------------------------ */

EXPORT BOOL WINAPI GetUserNameA(LPSTR buf, LPDWORD n)
{
    char name[64];
    if (!GetEnvironmentVariableA("USERNAME", name, sizeof name))
        w_strncpy0(name, "User", sizeof name);
    DWORD len = w_strlen(name) + 1;
    if (*n < len) {
        *n = len;
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }
    w_memcpy(buf, name, len);
    *n = len;
    return TRUE;
}
EXPORT BOOL WINAPI GetUserNameW(LPWSTR buf, LPDWORD n)
{
    char a[64];
    DWORD an = sizeof a;
    GetUserNameA(a, &an);
    if (*n < an) {
        *n = an;
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }
    *n = w_from_utf8(a, -1, buf, *n) + 1;
    return TRUE;
}

/* RtlGenRandom: what the C runtimes' rand_s uses */
EXPORT BOOLEAN WINAPI SystemFunction036(PVOID buf, ULONG len)
{
    BYTE *p = buf;
    for (ULONG i = 0; i < len; i += 4) {
        DWORD r = (DWORD)SYS0(SYS_RANDOM);
        for (int k = 0; k < 4 && i + k < len; k++)
            p[i + k] = (BYTE)(r >> (8 * k));
    }
    return TRUE;
}
EXPORT BOOL WINAPI CryptAcquireContextA(ULONG_PTR *prov, LPCSTR c, LPCSTR p, DWORD t, DWORD f) { *prov = 1; return TRUE; }
EXPORT BOOL WINAPI CryptAcquireContextW(ULONG_PTR *prov, LPCWSTR c, LPCWSTR p, DWORD t, DWORD f) { *prov = 1; return TRUE; }
EXPORT BOOL WINAPI CryptReleaseContext(ULONG_PTR prov, DWORD f) { return TRUE; }
EXPORT BOOL WINAPI CryptGenRandom(ULONG_PTR prov, DWORD len, BYTE *buf) { return SystemFunction036(buf, len); }
EXPORT BOOL WINAPI OpenProcessToken(HANDLE p, DWORD access, PHANDLE tok) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; }
EXPORT BOOL WINAPI OpenThreadToken(HANDLE t, DWORD access, BOOL self, PHANDLE tok) { SetLastError(ERROR_NO_TOKEN); return FALSE; }
