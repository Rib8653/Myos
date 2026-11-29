/* RibOS - the program loader and process manager.
 *
 * proc_spawn reads a static ELF program from the file system into memory of
 * its own (code, data, a heap and a stack in one block), maps that block at
 * RIBOS_USER_BASE in a new address space and queues the process. The event
 * loop calls proc_schedule, which runs each process that is ready for a time
 * slice of SLICE_MS in user mode; the timer interrupt ends slices that run
 * too long, so a busy program cannot freeze the desktop. Processes that wait
 * (for an event, a line of input, a timer) are skipped until they can go on.
 *
 * Windows that programs open are ordinary window_t windows: the program
 * draws into a picture in its own memory and hands it to the kernel with
 * SYS_WIN_UPDATE; clicks, keys and the close button become events in the
 * process's queue. */
#include "proc.h"
#include "user.h"
#include "abi.h"
#include "apps.h"
#include "fs.h"
#include "pe.h"
#include "net.h"

#define MAX_PROCS   64                  /* programs and their threads */
#define MAX_PWIN    16
#define SLICE_MS    10
#define BUDGET_MS   24              /* per pass of the event loop */
#define QLEN        64
#define HEAP_BYTES  (16u << 20)
#define STACK_BYTES (1u << 20)
#define WIN_HEAP_BYTES (48u << 20)     /* Windows programs: the heap */

enum { P_READY, P_WAIT_EVENT, P_SLEEP, P_WAIT_INPUT, P_WAIT_DIALOG, P_DEAD };
static const char *const state_names[] = { "Running", "Waiting", "Sleeping", "Reading", "Waiting", "Ending" };

typedef struct pwin {
    proc_t *p;
    int id;
    window_t *w;
    uint32_t *pix;
    int width, height;
    int seen_w, seen_h;             /* the client size the program was last told */
    bool resizable;
    void *menu_mem, *bar_mem, *popup_mem;   /* the menu bar and an open popup menu, as RibOS menus */
    bool popup_open;
} pwin_t;

struct proc {
    uint8_t frame[USER_FRAME_MAX] __attribute__((aligned(16)));
    int pid, state;
    char name[64];
    char path[FS_PATH_MAX];
    void *as, *raw;
    uintptr_t mem;                  /* where its memory really is */
    size_t size;
    uint64_t brk, brk_start, brk_limit;
    uint32_t wake_at;
    bool timed;
    uint64_t wait_ptr;
    ribos_event_t q[QLEN];
    int qh, qt;
    window_t *console;
    char in[256];
    int inlen;
    bool inready;
    uint64_t read_ptr, read_max;
    pwin_t *wins[MAX_PWIN];
    uint32_t cpu_ms;
    int exit_code;
    /* Windows programs */
    bool windows, gui;
    char **missing;
    int nmissing, last_missing;
    char box_title[64], box_text[512];
    int box_type, box_result;
    bool box_pending;
    uint64_t pe_start;              /* the ribos_pe_start_t the loader made */
    uint64_t x64_end, x64_enter;    /* an x64 program: its code, and the emulator */
    /* threads: a thread is a proc_t that shares its leader's memory, windows,
     * events and console; it has its own registers and waits */
    proc_t *leader;
    bool thread_exit;
    /* sockets (ws2_32.dll): TCP connections, and one name being looked up */
    tcp_t *socks[RIBOS_MAX_SOCKS];
    char dns_name[128];
    int dns_state;                  /* 0 looking, 1 found, -1 not found */
    uint32_t dns_ip;
    bool on_cpu;                    /* running on some processor right now */
};

#define LEADER(p) ((p)->leader ? (p)->leader : (p))

static proc_t *procs[MAX_PROCS];
static int nprocs, next_pid = 100, rr;
static proc_t *running_on[MAX_CPUS];  /* what each processor is running */
#define current (running_on[cpu_id()])
static uint32_t cpu_total;

/* programs, not counting their extra threads */
int proc_count(void)
{
    int n = 0;
    for (int i = 0; i < nprocs; i++)
        n += !procs[i]->leader;
    return n;
}

proc_t *proc_get(int i)
{
    for (int k = 0; k < nprocs; k++)
        if (!procs[k]->leader && i-- == 0)
            return procs[k];
    return NULL;
}

static int thread_count(proc_t *p)
{
    int n = 1;
    for (int i = 0; i < nprocs; i++)
        n += procs[i]->leader == p && procs[i]->state != P_DEAD;
    return n;
}
uint32_t proc_cpu_ms_total(void) { return cpu_total; }

static bool alive(proc_t *p)
{
    for (int i = 0; i < nprocs; i++)
        if (procs[i] == p)
            return p->state != P_DEAD;
    return false;
}

/* ---- checking a file ----------------------------------------------------------- */

typedef struct {
    uint8_t  ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} __attribute__((packed)) elf64_hdr_t;

typedef struct {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
} __attribute__((packed)) elf64_phdr_t;

#define PT_LOAD 1
#define EM_AARCH64 183

int proc_check(const char *path)
{
    file_t *f = fs_find(path);
    if (!f || f->dir)
        return PROG_NOT_FOUND;
    if (f->size >= 2 && f->data[0] == 'M' && f->data[1] == 'Z') {
        switch (pe_check(f->data, f->size)) {
        case PE_ARM64: return arch_user_supported() ? PROG_OK : PROG_UNSUPPORTED;
        case PE_X64:   return arch_user_supported() ? PROG_OK : PROG_UNSUPPORTED;
        case PE_X86:   return PROG_WINDOWS_X86;
        case PE_DOS:   return PROG_DOS;
        case PE_DLL:   return PROG_DLL;
        case PE_OTHER: return PROG_OTHER_CPU;
        default:       return PROG_NOT_PROGRAM;
        }
    }
    if (f->size < sizeof(elf64_hdr_t) || memcmp(f->data, "\x7f" "ELF", 4))
        return PROG_NOT_PROGRAM;
    const elf64_hdr_t *h = (const elf64_hdr_t *)f->data;
    if (h->ident[4] != 2 || h->ident[5] != 1 || h->machine != EM_AARCH64)
        return PROG_OTHER_CPU;
    if (h->type != 2)
        return PROG_NOT_PROGRAM;
    if (!arch_user_supported())
        return PROG_UNSUPPORTED;
    return PROG_OK;
}

const char *proc_problem(int check, const char *name, char *buf, size_t n)
{
    switch (check) {
    case PROG_NOT_FOUND:
        ksnprintf(buf, n, "Cannot find '%s'.", name);
        break;
    case PROG_WINDOWS_X64:
        ksnprintf(buf, n, "%s is a Windows program for x64 (Intel and AMD) PCs. RibOS runs Windows programs made "
                          "for ARM64, the kind of processor in this computer; look for an ARM64 version of it.", name);
        break;
    case PROG_WINDOWS_X86:
        ksnprintf(buf, n, "%s is a 32-bit Windows program for x86 PCs. RibOS runs Windows programs made for ARM64, "
                          "the kind of processor in this computer; look for an ARM64 version of it.", name);
        break;
    case PROG_DOS:
        ksnprintf(buf, n, "%s is an MS-DOS program. RibOS cannot run MS-DOS programs.", name);
        break;
    case PROG_DLL:
        ksnprintf(buf, n, "%s is a DLL: it holds code for other programs and cannot be started by itself.", name);
        break;
    case PROG_OTHER_CPU:
        ksnprintf(buf, n, "%s was made for a different kind of processor.", name);
        break;
    case PROG_UNSUPPORTED:
        ksnprintf(buf, n, "%s cannot run here yet: programs from disk run on the arm64 version of RibOS.", name);
        break;
    default:
        ksnprintf(buf, n, "%s is not a valid RibOS program.", name);
        break;
    }
    return buf;
}

bool proc_find(const char *name, const char *cwd, char *out)
{
    char file[FS_PATH_MAX], tries[5][FS_PATH_MAX];
    strlcpy(file, name, sizeof file);
    const char *dot = strrchr(fs_basename(file), '.');
    if (!dot && strlen(file) + 4 < sizeof file)
        strlcat(file, ".exe", sizeof file);
    fs_join(cwd ? cwd : "", file, tries[0]);
    fs_normalize(file, tries[1]);
    fs_join(PROGRAMS_DIR, file, tries[2]);
    fs_join(WIN_PROGRAMS_DIR, file, tries[3]);
    fs_join("Windows/System32", file, tries[4]);
    for (int i = 0; i < 5; i++) {
        file_t *f = fs_find(tries[i]);
        if (f && !f->dir) {
            strlcpy(out, f->name, FS_PATH_MAX);
            return true;
        }
    }
    return false;
}

/* ---- starting ---------------------------------------------------------------------- */

static void fail(const char *name, const char *why)
{
    char msg[300];
    ksnprintf(msg, sizeof msg, "%s could not be started: %s", name, why);
    wm_message_icon(name, msg, ICON_ERROR);
}

/* a process with size bytes of memory, mapped at RIBOS_USER_BASE */
static proc_t *new_proc(const char *name, size_t size)
{
    size = ALIGN_UP(size, USER_REGION_ALIGN);
    proc_t *p = kzalloc(sizeof *p);
    void *raw = kmalloc(size + USER_REGION_ALIGN);
    if (!p || !raw) {
        kfree(p);
        kfree(raw);
        fail(name, "there is not enough memory.");
        return NULL;
    }
    p->raw = raw;
    p->mem = ALIGN_UP((uintptr_t)raw, USER_REGION_ALIGN);
    p->size = size;
    memset((void *)p->mem, 0, size);
    p->as = arch_as_create(p->mem, size);
    if (!p->as) {
        kfree(raw);
        kfree(p);
        fail(name, "there is not enough memory.");
        return NULL;
    }
    return p;
}

static void queue(proc_t *p, const char *name, file_t *f, window_t *console)
{
    p->pid = next_pid++;
    p->state = P_READY;
    p->console = console;
    strlcpy(p->name, name, sizeof p->name);
    strlcpy(p->path, f->name, sizeof p->path);
    procs[nprocs++] = p;
    kprintf("proc: started %s (pid %d, %u KB)\n", p->name, p->pid, (unsigned)(p->size / 1024));
    wm_invalidate();
}

/* a Windows program: see kernel/pe.c */
static proc_t *spawn_pe(const char *name, file_t *f, const char *args, window_t *console)
{
    char err[200] = "";
    pe_plan_t *pl = pe_plan(f->name, err, sizeof err);
    if (!pl) {
        fail(name, err);
        return NULL;
    }
    size_t images = pe_plan_size(pl);
    uint32_t stack = pe_plan_stack(pl);
    proc_t *p = new_proc(name, images + WIN_HEAP_BYTES + stack);
    if (!p) {
        pe_plan_free(pl);
        return NULL;
    }
    uint64_t top = RIBOS_USER_BASE + p->size;
    pe_result_t r;
    if (!pe_load(pl, (uint8_t *)p->mem, RIBOS_USER_BASE, p->size, args, next_pid, top, &r, err, sizeof err)) {
        pe_plan_free(pl);
        if (!p->leader) {                       /* threads share their leader's memory */
            arch_as_destroy(p->as);
            pe_free_missing(p->missing, p->nmissing);
            kfree(p->raw);
        }
        kfree(p);
        fail(name, err);
        return NULL;
    }
    p->gui = pe_plan_gui(pl);
    size_t x64 = pe_plan_x64(pl);
    pe_plan_free(pl);
    if (x64) {                              /* ARM64 code may not run the x64 code: see ribx64.c */
        arch_as_set_noexec(p->as, 0, x64);
        p->x64_end = RIBOS_USER_BASE + x64;
        p->x64_enter = r.x64_enter;
    }
    arch_sync_icache((void *)p->mem, images);
    arch_frame_init(p->frame, r.entry, (top - 64) & ~15ULL, r.start, 0);
    arch_frame_set_reg(p->frame, 18, r.teb);        /* Windows on ARM keeps the TEB in x18 */
    p->windows = true;
    p->pe_start = r.start;
    ribos_pe_start_t *st = (ribos_pe_start_t *)(uintptr_t)(p->mem + (uintptr_t)(r.start - RIBOS_USER_BASE));
    st->ncpus = cpu_count();
    if (proc_spawn_cwd)                     /* "/" then the folder: "/" alone is the top folder */
        ksnprintf(st->cwd, sizeof st->cwd, "/%s", proc_spawn_cwd);
    p->missing = r.missing;
    p->nmissing = r.nmissing;
    p->last_missing = -1;
    p->brk = p->brk_start = ALIGN_UP(r.images_end, 65536);
    p->brk_limit = top - stack;
    queue(p, name, f, p->gui ? NULL : console);
    return p;
}

const char *proc_spawn_cwd;

proc_t *proc_spawn(const char *path, const char *args, window_t *console)
{
    char msg[300];
    const char *name = fs_basename(path);
    int check = proc_check(path);
    if (check != PROG_OK) {
        bool win = check == PROG_WINDOWS_X64 || check == PROG_WINDOWS_X86 || check == PROG_DOS || check == PROG_DLL;
        wm_message_icon(name, proc_problem(check, name, msg, sizeof msg), win ? ICON_WARNING : ICON_ERROR);
        return NULL;
    }
    if (nprocs >= MAX_PROCS) {
        fail(name, "too many programs are running.");
        return NULL;
    }
    file_t *f = fs_find(path);
    if (f->data[0] == 'M')
        return spawn_pe(name, f, args, console);
    const elf64_hdr_t *h = (const elf64_hdr_t *)f->data;
    if (h->phoff + (uint64_t)h->phnum * sizeof(elf64_phdr_t) > f->size || h->phentsize != sizeof(elf64_phdr_t)) {
        fail(name, "the file is damaged.");
        return NULL;
    }
    const elf64_phdr_t *ph = (const elf64_phdr_t *)(f->data + h->phoff);
    uint64_t end = RIBOS_USER_BASE;
    for (int i = 0; i < h->phnum; i++) {
        if (ph[i].type != PT_LOAD)
            continue;
        if (ph[i].vaddr < RIBOS_USER_BASE || ph[i].filesz > ph[i].memsz || ph[i].offset + ph[i].filesz > f->size ||
            ph[i].memsz > (256u << 20)) {
            fail(name, "the file is damaged.");
            return NULL;
        }
        end = MAX(end, ph[i].vaddr + ph[i].memsz);
    }
    uint64_t image = end - RIBOS_USER_BASE;
    if (image > (256u << 20) || h->entry < RIBOS_USER_BASE || h->entry >= end) {
        fail(name, "the file is damaged.");
        return NULL;
    }
    proc_t *p = new_proc(name, image + HEAP_BYTES + STACK_BYTES);
    if (!p)
        return NULL;
    size_t size = p->size;
    for (int i = 0; i < h->phnum; i++)
        if (ph[i].type == PT_LOAD)
            memcpy((void *)(p->mem + (uintptr_t)(ph[i].vaddr - RIBOS_USER_BASE)), f->data + ph[i].offset, ph[i].filesz);
    arch_sync_icache((void *)p->mem, image);

    /* argv: the program's name and, if given, its argument, at the top of the stack */
    uint64_t top = RIBOS_USER_BASE + size;
    char *mem_top = (char *)(p->mem + size);
    size_t nlen = strlen(name) + 1, alen = args && *args ? strlen(args) + 1 : 0;
    char *s0 = mem_top - 256 - 512;
    memcpy(s0, name, MIN(nlen, 255));
    s0[255] = 0;
    char *s1 = s0 + 256;
    if (alen) {
        memcpy(s1, args, MIN(alen, 511));
        s1[511] = 0;
    }
    uint64_t argv_va = top - 256 - 512 - 32;
    uint64_t *argv = (uint64_t *)(p->mem + (uintptr_t)(argv_va - RIBOS_USER_BASE));
    argv[0] = top - 256 - 512;
    argv[1] = alen ? top - 512 : 0;
    argv[2] = 0;
    uint64_t sp = (argv_va - 64) & ~15ULL;
    arch_frame_init(p->frame, h->entry, sp, alen ? 2 : 1, argv_va);

    p->brk = p->brk_start = ALIGN_UP(end, 16);
    p->brk_limit = top - STACK_BYTES;
    queue(p, name, f, console);
    return p;
}

/* ---- events ---------------------------------------------------------------------------- */

static void push(proc_t *p, const ribos_event_t *e)
{
    int last = (p->qt + QLEN - 1) % QLEN;
    if (e->type == RIBOS_EV_MOUSE_MOVE && p->qh != p->qt && p->q[last].type == RIBOS_EV_MOUSE_MOVE &&
        p->q[last].win == e->win) {
        p->q[last] = *e;                        /* moves are merged */
        return;
    }
    int next = (p->qt + 1) % QLEN;
    if (next == p->qh)
        p->qh = (p->qh + 1) % QLEN;             /* full: forget the oldest */
    p->q[p->qt] = *e;
    p->qt = next;
}

static bool pop(proc_t *p, ribos_event_t *e)
{
    if (p->qh == p->qt)
        return false;
    *e = p->q[p->qh];
    p->qh = (p->qh + 1) % QLEN;
    return true;
}

/* ---- program windows ---------------------------------------------------------------------- */

static void pwin_paint(window_t *w)
{
    pwin_t *pw = w->data;
    gfx_blit(0, 0, MIN(pw->width, w->cw), MIN(pw->height, w->ch), pw->pix, pw->width);
    if (pw->p && pw->resizable && (w->cw != pw->seen_w || w->ch != pw->seen_h)) {
        pw->seen_w = w->cw;
        pw->seen_h = w->ch;
        ribos_event_t e = { RIBOS_EV_RESIZE, pw->id, 0, 0, w->cw, w->ch, 0, 0 };
        push(pw->p, &e);
    }
}

static void pwin_key(window_t *w, int key, int mods)
{
    pwin_t *pw = w->data;
    if (!pw->p)
        return;
    ribos_event_t e = { RIBOS_EV_KEY, pw->id, key, mods, 0, 0, 0, 0 };
    push(pw->p, &e);
}

static void pwin_mouse(window_t *w, int ev, int x, int y, int buttons)
{
    pwin_t *pw = w->data;
    if (!pw->p)
        return;
    int type = ev == EV_UP ? RIBOS_EV_MOUSE_UP : ev == EV_MOVE ? RIBOS_EV_MOUSE_MOVE : RIBOS_EV_MOUSE_DOWN;
    ribos_event_t e = { type, pw->id, 0, input_mods(), x, y, buttons, ev == EV_DBLCLICK ? 2 : 1 };
    push(pw->p, &e);
}

static bool pwin_close(window_t *w)
{
    pwin_t *pw = w->data;
    if (!pw->p)
        return true;
    ribos_event_t e = { RIBOS_EV_CLOSE, pw->id, 0, 0, 0, 0, 0, 0 };
    push(pw->p, &e);
    return false;                               /* the program decides */
}

static void pwin_destroy(window_t *w)
{
    pwin_t *pw = w->data;
    if (pw->popup_open)
        menu_close();
    kfree(pw->menu_mem);
    kfree(pw->bar_mem);
    kfree(pw->popup_mem);
    if (pw->p && pw->id >= 1 && pw->id <= MAX_PWIN && pw->p->wins[pw->id - 1] == pw)
        pw->p->wins[pw->id - 1] = NULL;
    kfree(pw->pix);
    kfree(pw);
}

proc_t *proc_of_window(window_t *w)
{
    if (!w || w->on_paint != pwin_paint)
        return NULL;
    pwin_t *pw = w->data;
    return pw->p;
}

/* a name lookup for a program finished; ctx is its pid */
static void dns_done(void *ctx, const char *name, bool ok, uint32_t ip)
{
    int pid = (int)(intptr_t)ctx;
    for (int i = 0; i < nprocs; i++) {
        proc_t *p = procs[i];
        if (p->pid == pid && !p->leader && !strcasecmp(p->dns_name, name)) {
            p->dns_state = ok ? 1 : -1;
            p->dns_ip = ip;
        }
    }
}

static tcp_t *sock_get(proc_t *p, uint64_t i) { return i < RIBOS_MAX_SOCKS ? p->socks[i] : NULL; }

/* ---- menus from programs (SYS_WIN_MENU, SYS_POPUP_MENU) ------------------------------
 * The program's records become RibOS menus in one block of memory: the
 * menu_t and menu_item_t arrays first, then the labels. */
typedef struct { const uint8_t *p, *end; int count; } mreader_t;

static bool mrec(mreader_t *r, int *kind, int *flags, uint32_t *id, const char **text, int *len)
{
    if (r->p + 8 > r->end)
        return false;
    *kind = r->p[0];
    *flags = r->p[1];
    memcpy(id, r->p + 2, 4);
    *len = r->p[6] | r->p[7] << 8;
    *text = (const char *)r->p + 8;
    if (r->p + 8 + *len > r->end)
        return false;
    r->p += 8 + *len;
    return true;
}

/* how many items the menu starting at r has (stopping at its END) */
static int count_items(const uint8_t *p, const uint8_t *end)
{
    mreader_t r = { p, end, 0 };
    int n = 0, depth = 0, kind, flags, len;
    uint32_t id;
    const char *t;
    while (mrec(&r, &kind, &flags, &id, &t, &len)) {
        if (kind == RIBOS_MENU_END) {
            if (depth-- == 0)
                break;
            continue;
        }
        if (depth == 0)
            n++;
        if (kind == RIBOS_MENU_SUB)
            depth++;
    }
    return n;
}

typedef struct { uint8_t *at, *end; } arena_t;
static void *take(arena_t *a, size_t n)
{
    n = ALIGN_UP(n, 8);
    if (a->at + n > a->end)
        return NULL;
    void *p = a->at;
    a->at += n;
    return p;
}

/* a label: the text without Windows' "&" mnemonic marks ("&&" is one "&") */
static const char *label(arena_t *a, const char *t, int len)
{
    char *s = take(a, len + 1);
    if (!s)
        return "";
    int n = 0;
    for (int i = 0; i < len; i++) {
        if (t[i] == '&' && i + 1 < len && t[i + 1] != '&')
            continue;
        if (t[i] == '&' && i + 1 < len)
            i++;
        s[n++] = t[i];
    }
    s[n] = 0;
    return s;
}

/* builds the items of one menu level into m; r is just after its opening */
static void build_menu(arena_t *a, mreader_t *r, menu_t *m, const char *title)
{
    int n = count_items(r->p, r->end);
    menu_item_t *items = take(a, sizeof(menu_item_t) * MAX(n, 1));
    m->title = title;
    m->items = items;
    m->count = 0;
    int kind = RIBOS_MENU_ITEM, flags, len;
    uint32_t id;
    const char *t;
    while (items && m->count < n && mrec(r, &kind, &flags, &id, &t, &len)) {
        if (kind == RIBOS_MENU_END)
            break;
        menu_item_t *it = &items[m->count++];
        memset(it, 0, sizeof *it);
        it->icon = ICON_NONE;
        it->cmd = (int)id;
        it->flags = (flags & RIBOS_MF_CHECKED ? MI_CHECKED : 0) | (flags & RIBOS_MF_DISABLED ? MI_DISABLED : 0) |
                    (flags & RIBOS_MF_RADIO ? MI_RADIO : 0) | (flags & RIBOS_MF_DEFAULT ? MI_DEFAULT : 0);
        if (kind == RIBOS_MENU_SEP) {
            it->label = "-";
            continue;
        }
        it->label = label(a, t, len);
        if (kind == RIBOS_MENU_SUB) {
            menu_t *sub = take(a, sizeof *sub);
            if (sub) {
                build_menu(a, r, sub, it->label);
                it->sub = sub;
            }
        }
    }
    if (kind != RIBOS_MENU_END) {               /* skip to this level's END */
        int depth = 0;
        while (mrec(r, &kind, &flags, &id, &t, &len)) {
            if (kind == RIBOS_MENU_SUB) depth++;
            if (kind == RIBOS_MENU_END && depth-- == 0) break;
        }
    }
}

/* a whole menu: the top level is a pretend submenu around the records */
static menu_t *make_menu(const uint8_t *buf, size_t n, void **mem)
{
    size_t size = n * 4 + 4096;
    uint8_t *block = kzalloc(size);
    if (!block)
        return NULL;
    arena_t a = { block, block + size };
    menu_t *top = take(&a, sizeof *top);
    mreader_t r = { buf, buf + n, 0 };
    build_menu(&a, &r, top, "");
    *mem = block;
    return top;
}

static void pwin_command(window_t *w, int cmd)
{
    pwin_t *pw = w->data;
    if (!pw->p)
        return;
    pw->popup_open = false;
    ribos_event_t e = { RIBOS_EV_COMMAND, pw->id, cmd, 0, 0, 0, 0, 0 };
    push(pw->p, &e);
}

static int win_create(proc_t *p, const char *title, int width, int height, int flags, int x, int y)
{
    int slot = -1;
    for (int i = 0; i < MAX_PWIN && slot < 0; i++)
        if (!p->wins[i])
            slot = i;
    if (slot < 0)
        return -1;
    width = CLAMP(width, 16, 1024);
    height = CLAMP(height, 16, 768);
    pwin_t *pw = kzalloc(sizeof *pw);
    if (!pw)
        return -1;
    pw->pix = kmalloc(width * height * 4);
    if (!pw->pix) {
        kfree(pw);
        return -1;
    }
    memset32(pw->pix, COL_WHITE, width * height);
    window_t *w = wm_create(title, ICON_APP);
    if (!w) {
        kfree(pw->pix);
        kfree(pw);
        return -1;
    }
    pw->p = p;
    pw->id = slot + 1;
    pw->w = w;
    pw->width = width;
    pw->height = height;
    p->wins[slot] = pw;
    w->data = pw;
    w->bg = COL_WHITE;
    pw->resizable = flags & RIBOS_WIN_RESIZABLE;
    w->resizable = pw->resizable;
    w->no_maximize = !pw->resizable;
    w->no_minimize = (flags & RIBOS_WIN_NO_MIN) != 0;
    w->want_moves = (flags & RIBOS_WIN_MOVES) != 0;
    w->min_w = MIN(width, 80);
    w->min_h = MIN(height, 20);
    if (p->windows)
        w->icon = ICON_EXE;
    w->on_paint = pwin_paint;
    w->on_key = pwin_key;
    w->on_mouse = pwin_mouse;
    w->on_close = pwin_close;
    w->on_destroy = pwin_destroy;
    w->on_command = pwin_command;
    wm_set_client_size(w, width, height);
    pw->seen_w = w->cw;
    pw->seen_h = w->ch;
    if (flags & RIBOS_WIN_AT)
        wm_move(w, CLAMP(x, -w->w + 40, scr_w - 40), CLAMP(y, 0, scr_h - 60));
    wm_invalidate();
    return pw->id;
}

static pwin_t *pwin_get(proc_t *p, int64_t id)
{
    return id >= 1 && id <= MAX_PWIN ? p->wins[id - 1] : NULL;
}

/* ---- memory a program hands us --------------------------------------------------------------- */

static void *uptr(proc_t *p, uint64_t va, uint64_t len)
{
    if (va < RIBOS_USER_BASE || len > p->size || va - RIBOS_USER_BASE > p->size - len)
        return NULL;
    return (void *)(p->mem + (uintptr_t)(va - RIBOS_USER_BASE));
}

static bool ustr(proc_t *p, uint64_t va, char *out, size_t max)
{
    if (va < RIBOS_USER_BASE || va - RIBOS_USER_BASE >= p->size)
        return false;
    const char *s = (const char *)(p->mem + (uintptr_t)(va - RIBOS_USER_BASE));
    size_t avail = p->size - (va - RIBOS_USER_BASE);
    for (size_t i = 0; i < max && i < avail; i++) {
        out[i] = s[i];
        if (!s[i])
            return true;
    }
    out[max - 1] = 0;
    return max > 0 && avail >= max;
}

/* ---- console ------------------------------------------------------------------------------------ */

static bool console_alive(window_t *w)
{
    for (int i = 0; i < wm_count(); i++)
        if (wm_get(i) == w)
            return true;
    return false;
}

static window_t *console_of(proc_t *p)
{
    if (!p->console || !console_alive(p->console))
        p->console = terminal_console(p->name);
    return p->console;
}

void proc_console_input(proc_t *p, const char *line)
{
    if (!alive(p))
        return;
    int n = strlen(line);
    if (p->inlen + n + 1 >= (int)sizeof p->in)
        n = sizeof p->in - p->inlen - 2;
    if (n < 0)
        return;
    memcpy(p->in + p->inlen, line, n);
    p->inlen += n;
    p->in[p->inlen++] = '\n';
    p->inready = true;
}

bool proc_console_is(proc_t *p, window_t *console) { return alive(p) && p->console == console; }

void proc_console_closed(window_t *console)
{
    for (int i = 0; i < nprocs; i++)
        if (procs[i]->console == console) {
            procs[i]->console = NULL;
            if (procs[i]->state == P_WAIT_INPUT && procs[i] != current)
                proc_kill(procs[i]);            /* reading from a closed console: end it */
        }
}

/* ---- system calls ---------------------------------------------------------------------------------- */

static int64_t sys_list(proc_t *p, const char *path, char *buf, uint64_t max)
{
    file_t *list[FS_MAX_FILES];
    char dir[FS_PATH_MAX];
    fs_normalize(path, dir);
    if (!fs_is_dir(dir))
        return -1;
    int n = fs_list(dir, list, FS_MAX_FILES, false);
    uint64_t used = 0;
    for (int i = 0; i < n; i++) {
        const char *b = fs_basename(list[i]->name);
        size_t len = strlen(b);
        if (used + len + 2 > max)
            break;
        memcpy(buf + used, b, len);
        used += len;
        if (list[i]->dir)
            buf[used++] = '/';
        buf[used++] = '\n';
    }
    if (used < max)
        buf[used] = 0;
    (void)p;
    return used;
}

/* ARM64 code jumped into an x64 program's code: on to the emulator */
bool proc_exec_fault(uint64_t pc, uint64_t *to)
{
    proc_t *p = current ? LEADER(current) : NULL;
    if (!p || !p->x64_enter || pc < RIBOS_USER_BASE || pc >= p->x64_end)
        return false;
    *to = p->x64_enter;
    return true;
}

int proc_syscall(uint64_t nr, uint64_t *a)
{
    proc_t *t = current, *p = t ? LEADER(t) : NULL;     /* the thread, and its process */
    if (!p)
        return SYSCALL_EXIT;
    int64_t r = -1;
    char s1[FS_PATH_MAX], s2[512];
    switch (nr) {
    case SYS_EXIT:
        p->exit_code = (int)a[0];
        return SYSCALL_EXIT;
    case SYS_WRITE: {
        const char *buf = uptr(p, a[1], a[2]);
        if ((a[0] == 1 || a[0] == 2) && buf && p->gui && !p->console) {
            r = a[2];                           /* a Windows GUI program: no console */
        } else if ((a[0] == 1 || a[0] == 2) && buf) {
            window_t *c = console_of(p);
            if (c)
                terminal_write(c, buf, (int)a[2]);
            r = a[2];
        }
        break;
    }
    case SYS_READ:
        if (a[0] != 0 || !uptr(p, a[1], a[2]) || !a[2])
            break;
        console_of(p);
        t->read_ptr = a[1];
        t->read_max = a[2];
        t->state = P_WAIT_INPUT;
        return SYSCALL_BLOCK;
    case SYS_TIME_MS:
        r = timer_ms();
        break;
    case SYS_SLEEP:
        t->wake_at = timer_ms() + (uint32_t)MIN(a[0], 86400000ULL);
        t->state = P_SLEEP;
        arch_frame_set_result(t->frame, 0);
        a[0] = 0;
        return SYSCALL_BLOCK;
    case SYS_LOCALTIME: {
        ribos_time_t *t = uptr(p, a[0], sizeof *t);
        if (t) {
            rtc_time_t now;
            local_time(&now);
            *t = (ribos_time_t){ now.sec, now.min, now.hour, now.day, now.month, now.year, now.weekday };
            r = 0;
        }
        break;
    }
    case SYS_RANDOM:
        r = rand32();
        break;
    case SYS_SBRK: {
        int64_t inc = (int64_t)a[0];
        uint64_t nb = p->brk + inc;
        if (nb >= p->brk_start && nb <= p->brk_limit) {
            r = p->brk;
            p->brk = nb;
        }
        break;
    }
    case SYS_WIN_CREATE:
        if (ustr(p, a[0], s2, 64))
            r = win_create(p, s2, (int)a[1], (int)a[2], (int)a[3], (int)a[4], (int)a[5]);
        break;
    case SYS_WIN_PRESENT: {
        pwin_t *pw = pwin_get(p, a[0]);
        int64_t wd = (int64_t)a[2], ht = (int64_t)a[3];
        if (!pw || wd < 1 || ht < 1 || wd > 4096 || ht > 4096)
            break;
        const uint32_t *src = uptr(p, a[1], (uint64_t)wd * ht * 4);
        if (!src)
            break;
        if (wd != pw->width || ht != pw->height) {
            uint32_t *pix = kmalloc(wd * ht * 4);
            if (!pix)
                break;
            kfree(pw->pix);
            pw->pix = pix;
            pw->width = (int)wd;
            pw->height = (int)ht;
            if (wd != pw->seen_w || ht != pw->seen_h) {     /* the program changed its size */
                wm_set_client_size(pw->w, (int)wd, (int)ht);
                pw->seen_w = pw->w->cw;
                pw->seen_h = pw->w->ch;
            }
        }
        memcpy(pw->pix, src, wd * ht * 4);
        wm_invalidate();
        r = 0;
        break;
    }
    case SYS_WIN_PLACE: {
        pwin_t *pw = pwin_get(p, a[0]);
        if (!pw)
            break;
        window_t *w = pw->w;
        int32_t x = (int32_t)a[1], y = (int32_t)a[2], wd = (int32_t)a[3], ht = (int32_t)a[4];
        if (wd > 0 && ht > 0 && !w->maximized) {
            wm_set_client_size(w, MIN(wd, 4096), MIN(ht, 4096));
            pw->seen_w = w->cw;
            pw->seen_h = w->ch;
        }
        if (x != -1 || y != -1)
            wm_move(w, x != -1 ? x : w->x, y != -1 ? y : w->y);
        wm_invalidate();
        r = 0;
        break;
    }
    case SYS_WIN_INFO: {
        int32_t *o = uptr(p, a[1], 32);
        if (!o)
            break;
        if ((int64_t)a[0] == -1) {
            int32_t v[8];
            wm_frame_extents(true, &v[0], &v[1], &v[2], &v[3]);
            wm_frame_extents(false, &v[4], &v[5], &v[6], &v[7]);
            memcpy(o, v, 32);
            r = 0;
            break;
        }
        if (a[0] == 0) {
            int wx, wy, ww, wh;
            wm_work_area(&wx, &wy, &ww, &wh);
            int mx, my;
            wm_pointer(&mx, &my);
            int32_t v[8] = { scr_w, scr_h, wx, wy, ww, wh, mx, my };
            memcpy(o, v, 32);
            r = 0;
            break;
        }
        pwin_t *pw = pwin_get(p, a[0]);
        if (!pw)
            break;
        window_t *w = pw->w;
        int32_t v[8] = { w->x, w->y, w->w, w->h, w->cx, w->cy, w->cw, w->ch };
        memcpy(o, v, 32);
        r = w->minimized ? 2 : wm_focused() == w ? 1 : 0;
        break;
    }
    case SYS_WIN_STATE: {
        pwin_t *pw = pwin_get(p, a[0]);
        if (!pw)
            break;
        switch (a[1]) {
        case RIBOS_SHOW_NORMAL:   if (pw->w->minimized || pw->w->maximized) wm_restore(pw->w); break;
        case RIBOS_SHOW_MINIMIZE: wm_minimize(pw->w); break;
        case RIBOS_SHOW_MAXIMIZE: if (!pw->w->maximized && pw->resizable) wm_maximize(pw->w); break;
        case RIBOS_SHOW_FOCUS:    wm_switch_to(pw->w); break;
        }
        r = 0;
        break;
    }
    case SYS_MSGBOX: {
        if (!ustr(p, a[0], t->box_title, sizeof t->box_title) || !ustr(p, a[1], t->box_text, sizeof t->box_text))
            break;
        t->box_type = (int)a[2];
        t->box_pending = true;
        t->box_result = 0;
        t->state = P_WAIT_DIALOG;
        return SYSCALL_BLOCK;
    }
    case SYS_MKDIR:
        if (ustr(p, a[0], s1, sizeof s1)) {
            r = fs_is_dir(s1) || fs_mkdir(s1) ? 0 : -1;
            files_changed();
        }
        break;
    case SYS_W32_MISSING: {
        int i = (int)a[16];
        if (p->missing && i >= 0 && i < p->nmissing) {
            p->last_missing = i;
            kprintf("proc: %s called %s, which RibOS does not have\n", p->name, p->missing[i]);
        }
        r = 0;
        break;
    }
    case SYS_CLIPBOARD: {
        if (a[2]) {
            const char *buf = uptr(p, a[0], a[1]);
            if (buf) {
                clipboard_set(buf, (int)a[1]);
                r = 0;
            }
        } else {
            int n;
            const char *c = clipboard_get(&n);
            char *buf = a[1] ? uptr(p, a[0], a[1]) : NULL;
            if (buf)
                memcpy(buf, c, MIN((uint64_t)n, a[1]));
            r = n;
        }
        break;
    }
    case SYS_WIN_UPDATE: {
        pwin_t *pw = pwin_get(p, a[0]);
        uint64_t stride = a[2] ? a[2] : (pw ? (uint64_t)pw->width : 0);
        if (!pw || stride < (uint64_t)pw->width)
            break;
        const uint32_t *src = uptr(p, a[1], ((uint64_t)(pw->height - 1) * stride + pw->width) * 4);
        if (!src)
            break;
        for (int y = 0; y < pw->height; y++)
            memcpy(pw->pix + y * pw->width, src + y * stride, pw->width * 4);
        wm_invalidate();
        r = 0;
        break;
    }
    case SYS_WIN_CLOSE: {
        pwin_t *pw = pwin_get(p, a[0]);
        if (pw) {
            p->wins[pw->id - 1] = NULL;
            pw->p = NULL;
            wm_destroy(pw->w);
            r = 0;
        }
        break;
    }
    case SYS_WIN_TITLE: {
        pwin_t *pw = pwin_get(p, a[0]);
        if (pw && ustr(p, a[1], s2, 64)) {
            wm_set_title(pw->w, s2);
            r = 0;
        }
        break;
    }
    case SYS_WAIT_EVENT:
    case SYS_POLL_EVENT: {
        ribos_event_t *e = uptr(p, a[0], sizeof *e);
        if (!e)
            break;
        if (pop(p, e)) {
            r = 1;
            break;
        }
        int64_t timeout = nr == SYS_POLL_EVENT ? 0 : (int64_t)a[1];
        if (timeout == 0) {
            r = 0;
            break;
        }
        t->wait_ptr = a[0];
        t->timed = timeout > 0;
        t->wake_at = timer_ms() + (uint32_t)MIN((uint64_t)MAX(timeout, 0), 86400000ULL);
        t->state = P_WAIT_EVENT;
        return SYSCALL_BLOCK;
    }
    case SYS_FILE_READ: {
        void *buf = uptr(p, a[1], a[2]);
        file_t *f = ustr(p, a[0], s1, sizeof s1) ? fs_find(s1) : NULL;
        if (buf && f && !f->dir) {
            r = MIN((uint64_t)f->size, a[2]);
            memcpy(buf, f->data, r);
        }
        break;
    }
    case SYS_FILE_WRITE: {
        void *buf = uptr(p, a[1], a[2]);
        if ((buf || !a[2]) && ustr(p, a[0], s1, sizeof s1) && fs_write(s1, buf, a[2])) {
            files_changed();
            r = 0;
        }
        break;
    }
    case SYS_FILE_SIZE: {
        file_t *f = ustr(p, a[0], s1, sizeof s1) ? fs_find(s1) : NULL;
        r = !f ? -1 : f->dir ? -2 : (int64_t)f->size;
        if (!f && ustr(p, a[0], s1, sizeof s1) && fs_is_dir(s1))
            r = -2;                             /* the top folder */
        break;
    }
    case SYS_FILE_DELETE:
        if (ustr(p, a[0], s1, sizeof s1) && fs_trash(s1)) {
            files_changed();
            r = 0;
        }
        break;
    case SYS_LIST_DIR: {
        char *buf = uptr(p, a[1], a[2]);
        if (buf && ustr(p, a[0], s1, sizeof s1))
            r = sys_list(p, s1, buf, a[2]);
        break;
    }
    case SYS_MESSAGE: {
        char text[512];
        if (ustr(p, a[0], s2, 64) && ustr(p, a[1], text, sizeof text)) {
            wm_message_icon(s2, text, ICON_INFO);
            r = 0;
        }
        break;
    }
    case SYS_THREAD_CREATE: {
        if (nprocs >= MAX_PROCS || !p->windows)
            break;
        proc_t *n = kzalloc(sizeof *n);
        if (!n)
            break;
        n->leader = p;
        n->as = p->as;
        n->mem = p->mem;
        n->size = p->size;
        n->windows = true;
        n->pid = next_pid++;
        n->state = P_READY;
        n->last_missing = -1;
        strlcpy(n->name, p->name, sizeof n->name);
        arch_frame_init(n->frame, a[0], a[2] & ~15ULL, a[1], 0);
        arch_frame_set_reg(n->frame, 18, a[3]);
        procs[nprocs++] = n;
        r = n->pid;
        break;
    }
    case SYS_THREAD_EXIT:
        if (t == p) {                           /* the first thread: the process ends */
            p->exit_code = 0;
            return SYSCALL_EXIT;
        }
        t->thread_exit = true;
        return SYSCALL_EXIT;
    case SYS_YIELD:
        r = 0;
        a[0] = 0;
        return SYSCALL_BLOCK;                   /* still ready: the next slice comes round */
    case SYS_THREAD_KILL:
        for (int i = 0; i < nprocs; i++)
            if (procs[i]->pid == (int)a[0] && procs[i]->leader == p && procs[i] != t) {
                procs[i]->state = P_DEAD;
                r = 0;
            }
        break;
    case SYS_WIN_MENU: {
        pwin_t *pw = pwin_get(p, a[0]);
        if (!pw || a[2] > 65536)
            break;
        const uint8_t *buf = a[2] ? uptr(p, a[1], a[2]) : NULL;
        if (a[2] && !buf)
            break;
        int cw = pw->w->cw, ch = pw->w->ch;
        void *mem = NULL;
        menu_t *top = buf ? make_menu(buf, a[2], &mem) : NULL;
        if (menu_bar_window(NULL) == pw->w)
            menu_close();
        /* the menu bar is the top level's submenus, copied side by side */
        menu_t *bar = top && top->count ? kzalloc(sizeof(menu_t) * top->count) : NULL;
        int n = 0;
        for (int i = 0; bar && i < top->count; i++)
            if (top->items[i].sub)
                bar[n++] = *top->items[i].sub;
        pw->w->menus = bar;
        pw->w->nmenus = n;
        kfree(pw->bar_mem);
        pw->bar_mem = bar;
        kfree(pw->menu_mem);
        pw->menu_mem = mem;
        wm_set_client_size(pw->w, cw, ch);      /* the window grows; the client area keeps its size */
        pw->seen_w = pw->w->cw;
        pw->seen_h = pw->w->ch;
        wm_invalidate();
        r = 0;
        break;
    }
    case SYS_POPUP_MENU: {
        pwin_t *pw = pwin_get(p, a[0]);
        const uint8_t *buf = pw && a[2] && a[2] <= 65536 ? uptr(p, a[1], a[2]) : NULL;
        if (!buf)
            break;
        void *mem = NULL;
        menu_t *m = make_menu(buf, a[2], &mem);
        if (!m)
            break;
        if (pw->popup_open)
            menu_close();
        kfree(pw->popup_mem);
        pw->popup_mem = mem;
        pw->popup_open = true;
        menu_popup(pw->w, m, (int)(int32_t)a[3], (int)(int32_t)a[4], POP_BELOW);
        r = 0;
        break;
    }
    case SYS_SOCK_CONNECT: {
        int slot = -1;
        for (int i = 0; i < RIBOS_MAX_SOCKS && slot < 0; i++)
            if (!p->socks[i])
                slot = i;
        if (slot < 0 || !net_if || !net_if->ip)
            break;
        p->socks[slot] = tcp_connect((uint32_t)a[0], (uint16_t)a[1]);
        r = p->socks[slot] ? slot : -1;
        break;
    }
    case SYS_SOCK_STATE: {
        tcp_t *c = sock_get(p, a[0]);
        r = c ? tcp_state(c) : RIBOS_TCP_ERROR;
        break;
    }
    case SYS_SOCK_SEND: {
        tcp_t *c = sock_get(p, a[0]);
        const void *buf = uptr(p, a[1], a[2]);
        if (c && buf)
            r = tcp_send(c, buf, (int)MIN(a[2], 65536ULL));
        break;
    }
    case SYS_SOCK_RECV: {
        tcp_t *c = sock_get(p, a[0]);
        void *buf = uptr(p, a[1], a[2]);
        if (c && buf)
            r = tcp_recv(c, buf, (int)MIN(a[2], 65536ULL));
        break;
    }
    case SYS_SOCK_AVAIL: {
        tcp_t *c = sock_get(p, a[0]);
        r = c ? tcp_available(c) : -1;
        break;
    }
    case SYS_SOCK_CLOSE: {
        tcp_t *c = sock_get(p, a[0]);
        if (c) {
            tcp_close(c);
            p->socks[a[0]] = NULL;
            r = 0;
        }
        break;
    }
    case SYS_DNS: {
        uint32_t *out = uptr(p, a[1], 4);
        if (!out || !ustr(p, a[0], s2, sizeof p->dns_name))
            break;
        uint32_t ip;
        if (ip_parse(s2, &ip)) {
            *out = ip;
            r = 1;
            break;
        }
        if (strcasecmp(s2, p->dns_name) || p->dns_state == -2) {    /* a new lookup */
            if (!net_if || !net_if->ip)
                break;
            strlcpy(p->dns_name, s2, sizeof p->dns_name);
            p->dns_state = 0;
            if (!dns_resolve(s2, dns_done, (void *)(intptr_t)p->pid)) {
                p->dns_name[0] = 0;             /* the resolver is busy: try again later */
                r = 0;
                break;
            }
        }
        if (p->dns_state == 1)
            *out = p->dns_ip;
        r = p->dns_state;
        if (r)
            p->dns_state = -2;                  /* the answer was taken: the next call asks again */
        break;
    }
    case SYS_SOUND_WRITE: {
        const int16_t *frames = uptr(p, a[0], a[1] * 4);
        if (!sound_present())
            break;
        r = frames ? sound_write(frames, (int)MIN(a[1], 48000ULL)) : 0;
        break;
    }
    case SYS_SOUND_QUEUED:
        if (a[0])
            sound_stop();
        r = sound_present() ? sound_queued() : -1;
        break;
    case SYS_RUN: {
        char arg[FS_PATH_MAX] = "";
        if (!ustr(p, a[0], s1, sizeof s1) || (a[1] && !ustr(p, a[1], arg, sizeof arg)))
            break;
        char path[FS_PATH_MAX];
        if (app_find(s1))
            r = app_run(s1, arg[0] ? arg : NULL) ? 0 : -1;
        else if (proc_find(s1, "", path))
            r = proc_spawn(path, arg, NULL) ? 0 : -1;
        else if (fs_find(s1))
            r = app_open_file(s1) ? 0 : -1;
        break;
    }
    }
    a[0] = (uint64_t)r;
    return SYSCALL_DONE;
}

/* ---- running --------------------------------------------------------------------------------------- */

static void finish(proc_t *p, bool crashed)
{
    if (p->leader) {                            /* a thread */
        if (crashed || !p->thread_exit) {       /* a crash (or ExitProcess) takes the whole program */
            p->state = P_DEAD;
            if (p->leader->state != P_DEAD) {
                p->leader->exit_code = p->exit_code;
                finish(p->leader, crashed);
            }
            return;
        }
        p->state = P_DEAD;
        return;
    }
    for (int i = 0; i < nprocs; i++)            /* its other threads end with it */
        if (procs[i]->leader == p)
            procs[i]->state = P_DEAD;
    for (int i = 0; i < RIBOS_MAX_SOCKS; i++)   /* and its connections */
        if (p->socks[i]) {
            tcp_close(p->socks[i]);
            p->socks[i] = NULL;
        }
    for (int i = 0; i < MAX_PWIN; i++) {
        pwin_t *pw = p->wins[i];
        if (!pw)
            continue;
        p->wins[i] = NULL;
        pw->p = NULL;
        wm_destroy(pw->w);
    }
    if (p->console && console_alive(p->console))
        terminal_program_ended(p->console, p, crashed ? -1 : p->exit_code);
    if (crashed) {
        char msg[400];
        char where[96] = "";
        const ribos_pe_start_t *st = p->windows ? uptr(p, p->pe_start, sizeof *st) : NULL;
        uint64_t pc = arch_user_fault_pc();
        for (uint32_t i = 0; st && i < st->nmods && i < RIBOS_PE_MAX_MODS; i++)
            if (pc >= st->mods[i].base && pc < st->mods[i].base + st->mods[i].size)
                ksnprintf(where, sizeof where, " It was in %s, at %lx.", st->mods[i].name,
                          (unsigned long)(pc - st->mods[i].base));
        kprintf("proc: %s crashed:%s %s\n", p->name, where, arch_user_fault());
        if (p->windows && p->last_missing >= 0)
            ksnprintf(msg, sizeof msg, "%s has stopped working.\n\n%s%s\n\nIt had used %s, which RibOS does not have "
                                       "yet.", p->name, arch_user_fault(), where, p->missing[p->last_missing]);
        else
            ksnprintf(msg, sizeof msg, "%s has stopped working. We are sorry for the inconvenience.\n\n%s%s", p->name,
                      arch_user_fault(), where);
        wm_message_icon(p->name, msg, ICON_ERROR);
    }
    kprintf("proc: %s (pid %d) %s, code %d\n", p->name, p->pid, crashed ? "crashed" : "ended", p->exit_code);
    p->state = P_DEAD;
    wm_invalidate();
}

/* a dead process can go once nothing runs it: none of its threads is
 * running on a processor (they share its memory), and none is left */
static bool keep(proc_t *p)
{
    if (p->state != P_DEAD || p->on_cpu)
        return true;
    if (!p->leader)
        for (int i = 0; i < nprocs; i++)
            if (procs[i]->leader == p && (procs[i]->state != P_DEAD || procs[i]->on_cpu))
                return true;
    return false;
}

static void reap(void)
{
    int n = 0;
    bool gone[MAX_PROCS];
    for (int i = 0; i < nprocs; i++)
        gone[i] = !keep(procs[i]);
    for (int i = 0; i < nprocs; i++) {
        proc_t *p = procs[i];
        if (!gone[i]) {
            procs[n++] = p;
            continue;
        }
        if (!p->leader) {                       /* threads share these with their process */
            arch_as_destroy(p->as);
            pe_free_missing(p->missing, p->nmissing);
            kfree(p->raw);
        }
        kfree(p);
    }
    nprocs = n;
}

void proc_kill(proc_t *p)
{
    if (!alive(p))
        return;
    p->exit_code = -1;
    finish(p, false);
    reap();
}

/* MessageBox: the dialog answers later, for the process with this pid */
static void box_answer(void *ctx, int id)
{
    int pid = (int)(intptr_t)ctx;
    for (int i = 0; i < nprocs; i++)
        if (procs[i]->pid == pid && procs[i]->state == P_WAIT_DIALOG)
            procs[i]->box_result = id;
}

static void open_box(proc_t *p)
{
    static const char *const labels[][3] = {
        { "OK" }, { "OK", "Cancel" }, { "Abort", "Retry", "Ignore" }, { "Yes", "No", "Cancel" }, { "Yes", "No" },
        { "Retry", "Cancel" },
    };
    static const int ids[][3] = {
        { RIBOS_ID_OK }, { RIBOS_ID_OK, RIBOS_ID_CANCEL }, { RIBOS_ID_ABORT, RIBOS_ID_RETRY, RIBOS_ID_IGNORE },
        { RIBOS_ID_YES, RIBOS_ID_NO, RIBOS_ID_CANCEL }, { RIBOS_ID_YES, RIBOS_ID_NO }, { RIBOS_ID_RETRY, RIBOS_ID_CANCEL },
    };
    static const int counts[] = { 1, 2, 3, 3, 2, 2 };
    int kind = CLAMP(p->box_type & 0xF, 0, 5), ic = p->box_type & 0xF0;
    int icon = ic == RIBOS_MB_ICONERROR ? ICON_ERROR : ic == RIBOS_MB_ICONQUESTION ? ICON_QUESTION :
               ic == RIBOS_MB_ICONWARNING ? ICON_WARNING : ic == RIBOS_MB_ICONINFO ? ICON_INFO : ICON_NONE;
    p->box_pending = false;
    wm_msgbox(p->box_title, p->box_text, icon, counts[kind], labels[kind], ids[kind], box_answer,
              (void *)(intptr_t)p->pid);
}

static void wake(proc_t *p, uint32_t now)
{
    switch (p->state) {
    case P_SLEEP:
        if ((int32_t)(now - p->wake_at) >= 0)
            p->state = P_READY;
        break;
    case P_WAIT_EVENT: {
        ribos_event_t *e = uptr(p, p->wait_ptr, sizeof *e);
        if (e && pop(LEADER(p), e)) {
            arch_frame_set_result(p->frame, 1);
            p->state = P_READY;
        } else if (p->timed && (int32_t)(now - p->wake_at) >= 0) {
            arch_frame_set_result(p->frame, 0);
            p->state = P_READY;
        }
        break;
    }
    case P_WAIT_DIALOG:
        if (p->box_pending && !wm_dialog_open())
            open_box(p);
        else if (!p->box_pending && p->box_result) {
            arch_frame_set_result(p->frame, p->box_result);
            p->state = P_READY;
        }
        break;
    case P_WAIT_INPUT: {
        proc_t *l = LEADER(p);                  /* the console belongs to the process */
        if (l->inready) {
            char *buf = uptr(p, p->read_ptr, p->read_max);
            int n = MIN((uint64_t)l->inlen, p->read_max);
            if (buf)
                memcpy(buf, l->in, n);
            memmove(l->in, l->in + n, l->inlen - n);
            l->inlen -= n;
            l->inready = l->inlen > 0;
            arch_frame_set_result(p->frame, buf ? n : -1);
            p->state = P_READY;
        } else if (!l->console) {
            arch_frame_set_result(p->frame, 0);         /* end of input */
            p->state = P_READY;
        }
        break;
    }
    }
}

/* run p on this processor for a time slice (the kernel lock is let go while
 * it runs) */
static void run(proc_t *p)
{
    p->on_cpu = true;
    current = p;
    uint32_t t0 = timer_ms();
    int reason = arch_user_run(p->as, p->frame, SLICE_MS);
    uint32_t spent = timer_ms() - t0;
    LEADER(p)->cpu_ms += spent;
    cpu_total += spent;
    current = NULL;
    p->on_cpu = false;
    if (p->state == P_DEAD || LEADER(p)->state == P_DEAD)
        return;                                 /* ended while it ran */
    if (reason == USER_EXITED)
        finish(p, false);
    else if (reason == USER_FAULT)
        finish(p, true);
}

void proc_schedule(void)
{
    if (!nprocs)
        return;
    uint32_t now = timer_ms();
    for (int i = 0; i < nprocs; i++) {
        for (int k = 0; k < MAX_PWIN; k++) {        /* a popup menu that closed with nothing chosen */
            pwin_t *pw = procs[i]->wins[k];
            if (pw && pw->popup_open && !menu_is_open()) {
                pw->popup_open = false;
                ribos_event_t e = { RIBOS_EV_MENU_CLOSED, pw->id, 0, 0, 0, 0, 0, 0 };
                push(procs[i], &e);
            }
        }
        wake(procs[i], now);
    }
    if (cpu_count() > 1) {                      /* the other processors run the programs */
        for (int i = 0; i < nprocs; i++)
            if (procs[i]->state == P_READY && !procs[i]->on_cpu) {
                smp_kick();
                break;
            }
        reap();
        return;
    }
    uint32_t start = timer_ms();
    for (int k = 0; k < nprocs; k++) {
        int i = (rr + k) % nprocs;
        proc_t *p = procs[i];
        if (p->state != P_READY || p->on_cpu)
            continue;
        run(p);
        if (timer_ms() - start >= BUDGET_MS) {
            rr = i + 1;
            break;
        }
    }
    rr++;
    reap();
}

/* another processor: run one program that is ready and not running anywhere
 * else for a time slice; false if there was none */
static int worker_rr;
bool proc_run_one(void)
{
    for (int k = 0; k < nprocs; k++) {
        int i = (worker_rr + k) % nprocs;
        proc_t *p = procs[i];
        if (p->state != P_READY || p->on_cpu)
            continue;
        worker_rr = i + 1;
        run(p);
        return true;
    }
    return false;
}

/* the running program was ended from elsewhere: stop it at once */
bool proc_current_stopped(void)
{
    proc_t *p = current;
    return p && (p->state == P_DEAD || LEADER(p)->state == P_DEAD);
}

bool proc_busy(void)
{
    if (cpu_count() > 1)
        return false;                           /* the other processors run them */
    for (int i = 0; i < nprocs; i++)
        if (procs[i]->state == P_READY)
            return true;
    return false;
}

void proc_info(proc_t *p, proc_info_t *out)
{
    memset(out, 0, sizeof *out);
    out->pid = p->pid;
    strlcpy(out->name, p->name, sizeof out->name);
    out->mem_kb = (uint32_t)((p->brk - RIBOS_USER_BASE) / 1024 + 64);
    out->cpu_ms = p->cpu_ms;
    out->state = state_names[CLAMP(p->state, 0, 5)];
    for (int i = 0; i < MAX_PWIN; i++)
        out->windows += p->wins[i] != NULL;
    out->threads = thread_count(p);
}

/* ---- the samples built into the kernel ----------------------------------------------------------------- */

void proc_install_samples(void)
{
    bool changed = false;
    for (int i = 0; i < embedded_program_count; i++) {
        const embedded_prog_t *e = &embedded_programs[i];
        char path[FS_PATH_MAX];
        if (strchr(e->name, '/'))
            strlcpy(path, e->name, sizeof path);
        else
            fs_join(PROGRAMS_DIR, e->name, path);
        uint32_t size = e->end - e->start;
        file_t *f = fs_find(path);
        if (f && f->size == size && !memcmp(f->data, e->start, size))
            continue;
        fs_write_nosync(path, e->start, size);
        changed = true;
    }
    if (changed)
        fs_sync();
}
