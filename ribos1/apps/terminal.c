/* RibOS - Command Prompt: typed commands, a current folder, network tools. */
#include "apps.h"
#include "fs.h"
#include "net.h"
#include "proc.h"
#include "ntos.h"

#define MAX_LINES 300
#define LINE_LEN  160
#define HISTORY   16

typedef struct {
    char lines[MAX_LINES][LINE_LEN];
    int  first, count;            /* ring buffer */
    char input[LINE_LEN - 8];
    int  scroll;                  /* visual rows scrolled back */
    char history[HISTORY][LINE_LEN - 8];
    int  nhistory, hpos;
    char cwd[FS_PATH_MAX];        /* "" is C:\ */

    /* background job: ping / nslookup */
    enum { JOB_NONE, JOB_RESOLVE, JOB_PING, JOB_PROGRAM } job;
    bool open_line;               /* the last line was printed without a newline */
    bool standalone;              /* a console window opened for a program */
    bool     job_then_ping;
    uint32_t ping_ip;
    int      ping_total, ping_sent, ping_recv;
    uint32_t ping_next, ping_times[16];
    uint16_t ping_id;
    uint32_t rtt_min, rtt_max, rtt_sum;
} term_t;

static void prompt_text(term_t *t, char *buf, size_t n)
{
    char shown[FS_PATH_MAX + 8];
    fs_display_path(t->cwd, shown, sizeof shown);
    ksnprintf(buf, n, "%s>%s", shown, t->input);
}

/* a name typed at the prompt, made into a path from the top folder:
 * relative to the current folder, with "." and ".." worked out */
static bool resolve(term_t *t, const char *arg, char *out)
{
    char full[FS_PATH_MAX * 2], tmp[FS_PATH_MAX];
    const char *a = arg;
    bool absolute = false;
    if ((a[0] == 'c' || a[0] == 'C') && a[1] == ':') {
        a += 2;
        absolute = true;
    }
    if (a[0] == '\\' || a[0] == '/')
        absolute = true;
    if (absolute || !t->cwd[0])
        strlcpy(full, a, sizeof full);
    else
        ksnprintf(full, sizeof full, "%s/%s", t->cwd, a);
    char parts[16][FS_NAME_MAX + 1];
    int n = 0;
    for (char *p = full; *p;) {
        while (*p == '/' || *p == '\\')
            p++;
        if (!*p)
            break;
        char *e = p;
        while (*e && *e != '/' && *e != '\\')
            e++;
        int len = MIN((int)(e - p), FS_NAME_MAX);
        char part[FS_NAME_MAX + 1];
        memcpy(part, p, len);
        part[len] = 0;
        p = e;
        if (!strcmp(part, "."))
            continue;
        if (!strcmp(part, "..")) {
            if (n)
                n--;
            continue;
        }
        if (n == 16)
            return false;
        strlcpy(parts[n++], part, sizeof parts[0]);
    }
    tmp[0] = 0;
    for (int i = 0; i < n; i++) {
        if (i)
            strlcat(tmp, "/", sizeof tmp);
        strlcat(tmp, parts[i], sizeof tmp);
    }
    fs_normalize(tmp, out);
    return true;
}

/* ---- output ---------------------------------------------------------------- */

static char *new_line(term_t *t)
{
    int idx;
    if (t->count < MAX_LINES) {
        idx = (t->first + t->count) % MAX_LINES;
        t->count++;
    } else {
        idx = t->first;
        t->first = (t->first + 1) % MAX_LINES;
    }
    t->lines[idx][0] = 0;
    return t->lines[idx];
}

static char *line(term_t *t, int i) { return t->lines[(t->first + i) % MAX_LINES]; }

static void print(term_t *t, const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    const char *p = buf;
    for (;;) {
        const char *nl = strchr(p, '\n');
        int n = nl ? nl - p : (int)strlen(p);
        char *l = new_line(t);
        int len = MIN(n, LINE_LEN - 1);
        memcpy(l, p, len);
        l[len] = 0;
        if (!nl)
            break;
        p = nl + 1;
        if (!*p)
            break;
    }
    t->scroll = 0;
    wm_invalidate();
}

static void paint(window_t *w)
{
    term_t *t = w->data;
    int cols = MAX((w->cw - 8) / FONT_W, 1), vis = MAX((w->ch - 8) / FONT_H, 1);
    char prompt[LINE_LEN + FS_PATH_MAX];
    bool busy = t->job != JOB_NONE && t->job != JOB_PROGRAM;
    int merged = 0;
    if (t->job == JOB_PROGRAM) {               /* what is being typed for the program */
        if (t->open_line && t->count) {
            ksnprintf(prompt, sizeof prompt, "%s%s", line(t, t->count - 1), t->input);
            merged = 1;
        } else {
            strlcpy(prompt, t->input, sizeof prompt);
        }
        busy = false;
    } else {
        prompt_text(t, prompt, sizeof prompt);
    }
    if (t->job == JOB_NONE && t->standalone)
        busy = true;                            /* the program has finished */
    int stored = t->count - merged;
    int total = stored + (busy ? 0 : 1);
    int row = vis - 1 + t->scroll;
    for (int i = total - 1; i >= 0 && row >= 0; i--) {
        const char *s = i < stored ? line(t, i) : prompt;
        bool is_prompt = i >= stored;
        int len = strlen(s), nrows = len ? (len + cols - 1) / cols : 1;
        if (is_prompt && len % cols == 0 && len)
            nrows++;    /* room for the cursor */
        for (int r = nrows - 1; r >= 0; r--, row--) {
            if (row >= vis || row < 0)
                continue;
            int y = 4 + row * FONT_H;
            int start = r * cols, n = MAX(MIN(cols, len - start), 0);
            gfx_mono_n(4, y, s + start, n, is_prompt ? COL_WHITE : COL_LIGHTGRAY, COL_NONE);
            if (is_prompt && r == nrows - 1 && w == wm_focused() && t->scroll == 0)
                gfx_fill(4 + n * FONT_W, y + FONT_H - 3, FONT_W, 2, COL_WHITE);
        }
    }
}

/* ---- network jobs ------------------------------------------------------------ */

static void ping_reply(void *ctx, uint32_t from, uint16_t id, uint16_t seq, uint8_t ttl, uint16_t bytes)
{
    window_t *w = ctx;
    term_t *t = w->data;
    if (t->job != JOB_PING || id != t->ping_id || seq == 0 || seq > (uint16_t)t->ping_total || from != t->ping_ip)
        return;
    uint32_t rtt = timer_ms() - t->ping_times[seq - 1];
    t->ping_recv++;
    t->rtt_sum += rtt;
    t->rtt_min = MIN(t->rtt_min, rtt);
    t->rtt_max = MAX(t->rtt_max, rtt);
    char ip[16];
    ip_to_str(from, ip);
    if (rtt < 1)
        print(t, "Reply from %s: bytes=%u time<1ms TTL=%u", ip, bytes, ttl);
    else
        print(t, "Reply from %s: bytes=%u time=%ums TTL=%u", ip, bytes, (unsigned)rtt, ttl);
}

static void start_ping(window_t *w, uint32_t ip, int count)
{
    term_t *t = w->data;
    char s[16];
    ip_to_str(ip, s);
    print(t, "Pinging %s with 32 bytes of data:", s);
    t->job = JOB_PING;
    t->ping_ip = ip;
    t->ping_total = CLAMP(count, 1, 16);
    t->ping_sent = t->ping_recv = 0;
    t->ping_next = timer_ms();
    t->ping_id = rand32() & 0xFFFF;
    t->rtt_min = 0xFFFFFFFF;
    t->rtt_max = t->rtt_sum = 0;
    icmp_add_ping_handler(ping_reply, w);
}

static void end_job(term_t *t)
{
    t->job = JOB_NONE;
    print(t, "");
}

static void finish_ping(window_t *w)
{
    term_t *t = w->data;
    char ip[16];
    ip_to_str(t->ping_ip, ip);
    int lost = t->ping_sent - t->ping_recv;
    print(t, "");
    print(t, "Ping statistics for %s:", ip);
    print(t, "  Packets: sent %d, received %d, lost %d (%d%% loss)", t->ping_sent, t->ping_recv, lost,
          t->ping_sent ? lost * 100 / t->ping_sent : 0);
    if (t->ping_recv)
        print(t, "  Round trip: min %ums, max %ums, average %ums", (unsigned)t->rtt_min,
              (unsigned)t->rtt_max, (unsigned)(t->rtt_sum / t->ping_recv));
    icmp_clear_ping_handler(w);
    end_job(t);
}

static void resolved(void *ctx, const char *name, bool ok, uint32_t ip)
{
    window_t *w = ctx;
    term_t *t = w->data;
    if (t->job != JOB_RESOLVE)
        return;
    if (!ok) {
        print(t, "Could not find host %s.", name);
        end_job(t);
        return;
    }
    char s[16];
    ip_to_str(ip, s);
    if (t->job_then_ping) {
        print(t, "%s is %s", name, s);
        start_ping(w, ip, t->ping_total);
    } else {
        print(t, "Name:    %s", name);
        print(t, "Address: %s", s);
        end_job(t);
    }
}

static void tick(window_t *w)
{
    term_t *t = w->data;
    if (t->job != JOB_PING)
        return;
    uint32_t now = timer_ms();
    if (t->ping_sent < t->ping_total && (int32_t)(now - t->ping_next) >= 0) {
        t->ping_times[t->ping_sent] = now;
        t->ping_sent++;
        icmp_ping(t->ping_ip, t->ping_id, t->ping_sent);
        t->ping_next = now + 1000;
    } else if (t->ping_sent == t->ping_total &&
               (t->ping_recv == t->ping_total || now - t->ping_times[t->ping_sent - 1] > 2000)) {
        finish_ping(w);
    }
}

/* ---- commands ------------------------------------------------------------------ */

static bool need_net(term_t *t)
{
    if (!net_if) {
        print(t, "There is no network adapter.");
        return false;
    }
    if (!net_if->ip) {
        print(t, "The network is not configured yet (%s).", dhcp_state_name());
        return false;
    }
    return true;
}

static void cmd_ipconfig(term_t *t, const char *arg)
{
    if (!net_if) {
        print(t, "No network adapter was found.");
        return;
    }
    if (!strcasecmp(arg, "/renew")) {
        dhcp_start();
        print(t, "Requesting a new address from DHCP...");
        return;
    }
    char mac[18], ip[16], mask[16], gw[16], dns[16];
    mac_to_str(net_if->mac, mac);
    ip_to_str(net_if->ip, ip);
    ip_to_str(net_if->netmask, mask);
    ip_to_str(net_if->gateway, gw);
    ip_to_str(net_if->dns, dns);
    print(t, "Ethernet adapter: %s", net_if->name);
    print(t, "   Link . . . . . . : %s", net_if->link_up(net_if) ? "connected" : "disconnected");
    print(t, "   Physical address : %s", mac);
    print(t, "   IP address . . . : %s", ip);
    print(t, "   Subnet mask  . . : %s", mask);
    print(t, "   Default gateway  : %s", gw);
    print(t, "   DNS server . . . : %s", dns);
    print(t, "   DHCP . . . . . . : %s", dhcp_state_name());
    print(t, "   Packets  . . . . : %u received, %u sent", (unsigned)net_if->rx_packets, (unsigned)net_if->tx_packets);
}

static void cmd_dir(term_t *t, const char *arg)
{
    char dir[FS_PATH_MAX], shown[FS_PATH_MAX + 8];
    if (!resolve(t, arg, dir) || !fs_is_dir(dir)) {
        print(t, "File not found");
        return;
    }
    fs_display_path(dir, shown, sizeof shown);
    print(t, " Volume in drive C is RIBOS");
    print(t, " Directory of %s", shown);
    print(t, "");
    file_t *list[FS_MAX_FILES];
    int n = fs_list(dir, list, FS_MAX_FILES, false), files = 0, dirs = 0;
    uint32_t bytes = 0;
    for (int i = 0; i < n; i++) {
        file_t *f = list[i];
        char date[32];
        format_date(f->mtime, date, sizeof date);
        if (f->dir) {
            print(t, "%-18s   <DIR>         %s", date, fs_basename(f->name));
            dirs++;
        } else {
            print(t, "%-18s %13u   %s", date, (unsigned)f->size, fs_basename(f->name));
            files++;
            bytes += f->size;
        }
    }
    char free_s[24];
    format_size(fs_bytes_total() - fs_bytes_used(), free_s, sizeof free_s);
    print(t, "%16d file(s) %13u bytes", files, (unsigned)bytes);
    print(t, "%16d dir(s)  %13s free", dirs, free_s);
}

static void cmd_type(term_t *t, const char *name)
{
    char path[FS_PATH_MAX];
    file_t *f = resolve(t, name, path) ? fs_find(path) : NULL;
    if (!f || f->dir) {
        print(t, "File not found: %s", name);
        return;
    }
    print(t, "%s", f->size ? (const char *)f->data : "");
}

static void cmd_mem(term_t *t)
{
    size_t total, used;
    uint32_t blocks;
    mm_stats(&total, &used, &blocks);
    print(t, "Installed memory : %u KB", (unsigned)boot_info.mem_kb);
    print(t, "Kernel heap      : %u KB", (unsigned)(total / 1024));
    print(t, "  in use         : %u KB (%u blocks)", (unsigned)(used / 1024), (unsigned)blocks);
    print(t, "  free           : %u KB", (unsigned)((total - used) / 1024));
}

static void cmd_devices(term_t *t)
{
    char buf[100];
    for (int i = 0; i < hw_device_count(); i++) {
        hw_device_describe(i, buf, sizeof buf);
        print(t, "  %s", buf);
    }
}

static void cmd_help(term_t *t)
{
    static const char *const help[] = {
        "CLS                  Clear the screen",
        "DIR [folder]         List the files in a folder",
        "CD folder            Change folder (CD .. goes up)",
        "MD folder            Make a folder",
        "RD folder            Remove an empty folder",
        "TYPE file            Show a text file",
        "COPY from to         Copy a file",
        "REN old new          Rename a file or folder",
        "DEL file             Delete a file",
        "                     (put names with spaces in \"quotes\")",
        "ECHO text [> file]   Print text, or write it to a file",
        "START program|file   Start a program (NOTEPAD, PAINT, ...) or open a file",
        "MEM                  Memory usage",
        "DEVICES              List hardware devices",
        "DRIVERQUERY          List the drivers (.sys) RibOS loaded",
        "MODE [width height]  Show or change the screen size",
        "DISKS                List disks",
        "FORMAT               Prepare the first disk for RibFS",
        "IPCONFIG [/renew]    Network settings, or renew DHCP",
        "PING host [count]    Test a network connection",
        "NSLOOKUP host        Look up a host name with DNS",
        "ARP                  Show the ARP cache",
        "TIME, DATE, UPTIME   Clock information",
        "VER                  RibOS version",
        "REBOOT, SHUTDOWN     Restart or turn off the computer",
        "EXIT                 Close this window",
    };
    print(t, "RibOS commands:");
    for (size_t i = 0; i < ARRAY_SIZE(help); i++)
        print(t, "  %s", help[i]);
}

static void shutdown_cb(void *ctx, bool ok)
{
    if (ok)
        wm_end_session(ctx != NULL);
}

static void format_cb(void *ctx, bool ok)
{
    window_t *w = ctx;
    if (ok)
        print(w->data, fs_format() ? "Disk formatted." : "No disk found, or it could not be written.");
}

static void start_program(window_t *w, const char *path, int argc, char **argv);

static void execute(window_t *w, char *cmdline)
{
    term_t *t = w->data;
    char *argv[32];
    int argc = 0;
    char *redirect = NULL;
    bool append = false;
    char *gt = strchr(cmdline, '>');
    if (gt) {
        append = gt[1] == '>';
        *gt = 0;
        redirect = gt + (append ? 2 : 1);
        while (isspace(*redirect))
            redirect++;
        char *e = redirect + strlen(redirect);
        while (e > redirect && isspace(e[-1]))
            *--e = 0;
    }
    char *echo_text = NULL;
    for (char *p = cmdline; *p && argc < 32;) {
        while (isspace(*p))
            p++;
        if (!*p)
            break;
        if (argc == 1 && !strcasecmp(argv[0], "echo")) {
            echo_text = p;
            char *e = p + strlen(p);
            while (e > p && isspace(e[-1]))
                *--e = 0;
            break;
        }
        if (*p == '"') {                    /* "a name with spaces" */
            argv[argc++] = ++p;
            while (*p && *p != '"')
                p++;
        } else {
            argv[argc++] = p;
            while (*p && !isspace(*p))
                p++;
        }
        if (*p)
            *p++ = 0;
    }
    if (!argc)
        return;
    const char *c = argv[0];
    const char *a1 = argc > 1 ? argv[1] : "";

    if (!strcasecmp(c, "help") || !strcmp(c, "?")) {
        cmd_help(t);
    } else if (!strcasecmp(c, "cls") || !strcasecmp(c, "clear")) {
        t->count = 0;
    } else if (!strcasecmp(c, "ver")) {
        print(t, "RibOS Version " RIBOS_VERSION " for %s", arch_name());
    } else if (!strcasecmp(c, "dir") || !strcasecmp(c, "ls")) {
        cmd_dir(t, a1);
    } else if (!strcasecmp(c, "cd") || !strcasecmp(c, "chdir") || !strncasecmp(c, "cd\\", 3) || !strcasecmp(c, "cd..")) {
        const char *target = !strcasecmp(c, "cd..") ? ".." : !strncasecmp(c, "cd\\", 3) ? c + 2 : a1;
        char path[FS_PATH_MAX], shown[FS_PATH_MAX + 8];
        if (!target[0]) {
            fs_display_path(t->cwd, shown, sizeof shown);
            print(t, "%s", shown);
        } else if (!resolve(t, target, path) || !fs_is_dir(path) || path[0] == '$') {
            print(t, "Invalid directory");
        } else {
            file_t *f = fs_find(path);
            strlcpy(t->cwd, f ? f->name : "", sizeof t->cwd);
        }
    } else if (!strcasecmp(c, "md") || !strcasecmp(c, "mkdir")) {
        char path[FS_PATH_MAX];
        if (argc < 2) print(t, "Usage: MD folder");
        else if (!resolve(t, a1, path) || fs_find(path) || !fs_mkdir(path)) print(t, "Unable to create directory");
        files_changed();
    } else if (!strcasecmp(c, "rd") || !strcasecmp(c, "rmdir")) {
        char path[FS_PATH_MAX];
        file_t *list[2];
        if (argc < 2) print(t, "Usage: RD folder");
        else if (!resolve(t, a1, path) || !fs_is_dir(path) || !path[0]) print(t, "Invalid path");
        else if (fs_list(path, list, 2, true)) print(t, "The directory is not empty.");
        else fs_delete(path);
        files_changed();
    } else if (!strcasecmp(c, "type") || !strcasecmp(c, "cat")) {
        if (argc < 2) print(t, "Usage: TYPE file");
        else cmd_type(t, a1);
    } else if (!strcasecmp(c, "del") || !strcasecmp(c, "rm") || !strcasecmp(c, "erase")) {
        char path[FS_PATH_MAX];
        if (argc < 2) print(t, "Usage: DEL file");
        else if (!resolve(t, a1, path) || fs_is_dir(path) || !fs_delete(path)) print(t, "File not found");
        files_changed();
    } else if (!strcasecmp(c, "ren") || !strcasecmp(c, "rename") || !strcasecmp(c, "mv")) {
        char from[FS_PATH_MAX], to[FS_PATH_MAX], dir[FS_PATH_MAX];
        if (argc < 3) {
            print(t, "Usage: REN old new");
        } else if (resolve(t, a1, from) && fs_find(from)) {
            fs_dirname(from, dir);
            fs_join(dir, argv[2], to);
            if (!fs_valid_name(argv[2]) || !fs_rename(from, to))
                print(t, "Duplicate file name or file not found");
        } else {
            print(t, "File not found");
        }
        files_changed();
    } else if (!strcasecmp(c, "copy") || !strcasecmp(c, "cp")) {
        char from[FS_PATH_MAX], to[FS_PATH_MAX];
        file_t *f = argc >= 3 && resolve(t, a1, from) ? fs_find(from) : NULL;
        if (argc < 3) {
            print(t, "Usage: COPY from to");
        } else if (!f || f->dir) {
            print(t, "File not found - %s", a1);
        } else {
            resolve(t, argv[2], to);
            if (fs_is_dir(to)) {                    /* into a folder */
                char into[FS_PATH_MAX];
                fs_join(to, fs_basename(from), into);
                strlcpy(to, into, sizeof to);
            }
            if (!fs_write(to, f->data, f->size)) print(t, "Cannot write %s", argv[2]);
            else print(t, "        1 file(s) copied.");
        }
        files_changed();
    } else if (!strcasecmp(c, "echo")) {
        const char *text = echo_text ? echo_text : "";
        char target[FS_PATH_MAX];
        if (redirect && *redirect && resolve(t, redirect, target)) {
            redirect = target;
            file_t *f = append ? fs_find(redirect) : NULL;
            uint32_t old = f ? f->size : 0, n = strlen(text);
            char *buf = kmalloc(old + n + 2);
            if (old)
                memcpy(buf, f->data, old);
            memcpy(buf + old, text, n);
            buf[old + n] = '\n';
            if (!fs_write(redirect, buf, old + n + 1))
                print(t, "Cannot write %s", redirect);
            kfree(buf);
            files_changed();
        } else {
            print(t, "%s", text);
        }
    } else if (!strcasecmp(c, "start") || !strcasecmp(c, "run")) {
        char path[FS_PATH_MAX];
        if (argc < 2) print(t, "Usage: START program [file]");
        else if (app_find(a1)) app_run(a1, argc > 2 && resolve(t, argv[2], path) ? path : NULL);
        else if (proc_find(a1, t->cwd, path) && proc_check(path) == PROG_OK) proc_spawn(path, argc > 2 ? argv[2] : NULL, NULL);
        else if (resolve(t, a1, path) && fs_find(path)) app_open_file(path);
        else print(t, "Bad command or file name: %s", a1);
    } else if (!strcasecmp(c, "mem")) {
        cmd_mem(t);
    } else if (!strcasecmp(c, "devices") || !strcasecmp(c, "pci") || !strcasecmp(c, "lspci")) {
        cmd_devices(t);
    } else if (!strcasecmp(c, "disks")) {
        for (int i = 0; i < block_count(); i++) {
            blockdev_t *d = block_get(i);
            print(t, "disk%d: %s, %u MB", i, d->name, (unsigned)(d->sectors / 2048));
        }
        if (!block_count()) print(t, "No disks found.");
        print(t, "File system: %s", fs_disk_status());
    } else if (!strcasecmp(c, "format")) {
        wm_confirm("Format disk", "Format the first disk for RibOS? Everything on it will be erased.", format_cb, w);
    } else if (!strcasecmp(c, "ipconfig") || !strcasecmp(c, "ifconfig")) {
        cmd_ipconfig(t, a1);
    } else if (!strcasecmp(c, "ping")) {
        if (argc < 2) {
            print(t, "Usage: PING host [count]");
        } else if (need_net(t)) {
            uint32_t ip;
            int count = argc > 2 ? atoi(argv[2]) : 4;
            if (ip_parse(a1, &ip)) {
                t->ping_total = count;
                start_ping(w, ip, count);
            } else if (dns_resolve(a1, resolved, w)) {
                t->job = JOB_RESOLVE;
                t->job_then_ping = true;
                t->ping_total = count;
            } else {
                print(t, "Cannot look up %s right now.", a1);
            }
        }
    } else if (!strcasecmp(c, "nslookup")) {
        if (argc < 2) {
            print(t, "Usage: NSLOOKUP host");
        } else if (need_net(t)) {
            char dns[16];
            ip_to_str(net_if->dns, dns);
            print(t, "Server:  %s", dns);
            if (dns_resolve(a1, resolved, w)) {
                t->job = JOB_RESOLVE;
                t->job_then_ping = false;
            } else {
                print(t, "The resolver is busy.");
            }
        }
    } else if (!strcasecmp(c, "arp")) {
        int n = arp_count();
        if (!n) print(t, "The ARP cache is empty.");
        for (int i = 0; i < n; i++) {
            uint32_t ip;
            uint8_t mac[6];
            char s[16], m[18];
            if (arp_entry(i, &ip, mac)) {
                ip_to_str(ip, s);
                mac_to_str(mac, m);
                print(t, "  %-16s %s", s, m);
            }
        }
    } else if (!strcasecmp(c, "time") || !strcasecmp(c, "date")) {
        rtc_time_t tm;
        local_time(&tm);
        print(t, "%s %d %s %d, %02d:%02d:%02d", rtc_day_names[tm.weekday], tm.day, rtc_month_names[tm.month - 1],
              tm.year, tm.hour, tm.min, tm.sec);
    } else if (!strcasecmp(c, "mode")) {
        if (argc < 3) {
            print(t, "Screen: %d by %d pixels (%s)", scr_w, scr_h, gfx_driver_name());
        } else if (!wm_set_screen(atoi(argv[1]), atoi(argv[2]))) {
            print(t, "The display can't change to that size.");
        } else {
            settings_save();
            print(t, "Screen: %d by %d pixels", scr_w, scr_h);
        }
    } else if (!strcasecmp(c, "driverquery")) {
        print(t, "%-16s %-26s %-18s %s", "Module Name", "Display Name", "Load Address", "State");
        print(t, "%-16s %-26s %-18s %s", "================", "==========================", "==================",
              "=======");
        for (int i = 0; i < ntos_driver_count(); i++) {
            const char *file, *desc, *status;
            uint64_t base;
            uint32_t size;
            ntos_driver_info(i, &file, &desc, &status, &base, &size);
            print(t, "%-16s %-26s 0x%016llx %s", file, desc, (unsigned long long)base, status);
        }
        if (!ntos_driver_count())
            print(t, "No drivers in C:\\Windows\\System32\\drivers.");
    } else if (!strcasecmp(c, "uptime")) {
        char buf[24];
        format_uptime(timer_ms(), buf, sizeof buf);
        print(t, "Up %s", buf);
    } else if (!strcasecmp(c, "reboot") || !strcasecmp(c, "restart")) {
        wm_confirm("Restart", "Restart the computer?", shutdown_cb, (void *)1);
    } else if (!strcasecmp(c, "shutdown")) {
        wm_confirm("Shut down", "Turn off the computer?", shutdown_cb, NULL);
    } else if (!strcasecmp(c, "exit")) {
        wm_close(w);
    } else if (app_find(c)) {
        app_run(c, a1[0] ? a1 : NULL);
    } else {
        char path[FS_PATH_MAX];
        if (proc_find(c, t->cwd, path) && !strcasecmp(strrchr(path, '.') ? strrchr(path, '.') : "", ".exe"))
            start_program(w, path, argc, argv);
        else
            print(t, "Bad command or file name: %s", c);
    }
}

/* ---- programs using this window as their console ------------------------------ */

static proc_t *my_program(window_t *w)
{
    for (int i = 0; i < proc_count(); i++) {
        proc_t *p = proc_get(i);
        if (proc_console_is(p, w))
            return p;
    }
    return NULL;
}

void terminal_write(window_t *w, const char *s, int n)
{
    term_t *t = w->data;
    for (int i = 0; i < n; i++) {
        char c = s[i];
        if (c == '\r')
            continue;
        if (c == '\n') {
            if (!t->open_line)
                new_line(t);
            t->open_line = false;
            continue;
        }
        if (!t->open_line) {
            new_line(t);
            t->open_line = true;
        }
        char *l = line(t, t->count - 1);
        int len = strlen(l);
        if (c == '\b') {
            if (len)
                l[len - 1] = 0;
        } else if (len < LINE_LEN - 1) {
            l[len] = c == '\t' ? ' ' : c;
            l[len + 1] = 0;
        }
    }
    t->scroll = 0;
    wm_invalidate();
}

void terminal_program_ended(window_t *w, proc_t *p, int code)
{
    term_t *t = w->data;
    (void)p;
    if (t->open_line) {
        t->open_line = false;
    }
    t->job = JOB_NONE;
    t->input[0] = 0;
    if (t->standalone) {
        print(t, "");
        print(t, code < 0 ? "[The program was stopped. Close this window when you are done.]"
                          : "[The program has finished. Close this window when you are done.]");
        char title[80];
        ksnprintf(title, sizeof title, "Finished - %s", w->title);
        if (strncmp(w->title, "Finished - ", 11))
            wm_set_title(w, title);
    } else {
        print(t, "");
    }
    wm_invalidate();
}

static void start_program(window_t *w, const char *path, int argc, char **argv)
{
    term_t *t = w->data;
    char args[LINE_LEN] = "";
    for (int i = 1; i < argc; i++) {
        if (i > 1)
            strlcat(args, " ", sizeof args);
        bool quote = !argv[i][0] || strchr(argv[i], ' ');      /* keep "two words" as one argument */
        if (quote)
            strlcat(args, "\"", sizeof args);
        strlcat(args, argv[i], sizeof args);
        if (quote)
            strlcat(args, "\"", sizeof args);
    }
    proc_spawn_cwd = t->cwd;                /* a console program works in the prompt's folder */
    proc_t *started = proc_spawn(path, args, w);
    proc_spawn_cwd = NULL;
    if (started) {
        t->job = JOB_PROGRAM;
        t->open_line = false;
    } else {
        char msg[200];
        print(t, "%s", proc_problem(proc_check(path), fs_basename(path), msg, sizeof msg));
    }
}

static void key(window_t *w, int k, int mods)
{
    term_t *t = w->data;
    int len = strlen(t->input);
    if (t->job == JOB_PROGRAM) {
        proc_t *p = my_program(w);
        if (!p) {
            t->job = JOB_NONE;
        } else if ((mods & MOD_CTRL) && (k == 'c' || k == 'C')) {
            terminal_write(w, "^C\n", 3);
            proc_kill(p);
            return;
        } else if (k == KEY_ENTER) {
            char line_in[sizeof t->input + 1];
            strlcpy(line_in, t->input, sizeof line_in);
            terminal_write(w, line_in, strlen(line_in));
            terminal_write(w, "\n", 1);
            t->input[0] = 0;
            proc_console_input(p, line_in);
            return;
        } else if (k == KEY_BACKSPACE) {
            if (len)
                t->input[len - 1] = 0;
            return;
        } else if (k >= 32 && k < 127 && len < (int)sizeof t->input - 1 && !(mods & (MOD_CTRL | MOD_ALT))) {
            t->input[len] = k;
            t->input[len + 1] = 0;
            return;
        } else if (k != KEY_PGUP && k != KEY_PGDN) {
            return;
        }
    }
    if (t->standalone && t->job == JOB_NONE)
        return;                                 /* the program has finished */
    if ((mods & MOD_CTRL) && (k == 'c' || k == 'C')) {
        if (t->job == JOB_PING) {
            print(t, "^C");
            finish_ping(w);
        } else if (t->job == JOB_RESOLVE) {
            dns_cancel(w);
            print(t, "^C");
            end_job(t);
        } else {
            char p[LINE_LEN + FS_PATH_MAX];
            prompt_text(t, p, sizeof p);
            print(t, "%s^C", p);
            t->input[0] = 0;
        }
        return;
    }
    if (k == KEY_PGUP) { t->scroll += 5; return; }
    if (k == KEY_PGDN) { t->scroll = MAX(t->scroll - 5, 0); return; }
    if (t->job != JOB_NONE)
        return;
    if (k == KEY_ENTER) {
        char p[LINE_LEN + FS_PATH_MAX];
        prompt_text(t, p, sizeof p);
        print(t, "%s", p);
        if (t->input[0]) {
            if (t->nhistory == HISTORY) {
                memmove(t->history[0], t->history[1], sizeof t->history[0] * (HISTORY - 1));
                t->nhistory--;
            }
            strlcpy(t->history[t->nhistory++], t->input, sizeof t->history[0]);
        }
        t->hpos = t->nhistory;
        char cmd[sizeof t->input];
        strlcpy(cmd, t->input, sizeof cmd);
        t->input[0] = 0;
        execute(w, cmd);
        if (!w->dead && t->job == JOB_NONE && strcasecmp(cmd, "cls") && strcasecmp(cmd, "clear") && cmd[0])
            print(t, "");
    } else if (k == KEY_BACKSPACE) {
        if (len)
            t->input[len - 1] = 0;
    } else if (k == KEY_ESC) {
        t->input[0] = 0;
    } else if (k == KEY_UP || k == KEY_DOWN) {
        t->hpos = CLAMP(t->hpos + (k == KEY_UP ? -1 : 1), 0, t->nhistory);
        strlcpy(t->input, t->hpos < t->nhistory ? t->history[t->hpos] : "", sizeof t->input);
    } else if (k >= 32 && k < 256 && len < (int)sizeof t->input - 1 && !(mods & (MOD_CTRL | MOD_ALT))) {
        t->input[len] = k;
        t->input[len + 1] = 0;
    }
    t->scroll = 0;
}

static void destroy(window_t *w)
{
    icmp_clear_ping_handler(w);
    dns_cancel(w);
    proc_console_closed(w);
    kfree(w->data);
}

static window_t *make_terminal(const char *title)
{
    window_t *w = wm_create(title, ICON_TERMINAL);
    if (!w)
        return NULL;
    term_t *t = kzalloc(sizeof *t);
    w->data = t;
    w->bg = COL_BLACK;
    w->on_paint = paint;
    w->on_key = key;
    w->on_tick = tick;
    w->on_destroy = destroy;
    wm_set_client_size(w, 80 * FONT_W + 8, 24 * FONT_H + 8);
    return w;
}

window_t *terminal_console(const char *title)
{
    window_t *w = make_terminal(title);
    if (!w)
        return NULL;
    term_t *t = w->data;
    t->standalone = true;
    t->job = JOB_PROGRAM;
    return w;
}

window_t *terminal_launch(const char *arg)
{
    window_t *w = make_terminal("Command Prompt");
    if (!w)
        return NULL;
    term_t *t = w->data;
    (void)arg;
    print(t, "RibOS " RIBOS_VERSION " Command Prompt");
    print(t, "Type HELP for a list of commands.");
    print(t, "");
    return w;
}
