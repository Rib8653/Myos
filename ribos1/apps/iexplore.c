/* RibOS - Internet Explorer: a web browser.
 *
 * It fetches pages over HTTP/1.1 with RibOS's own TCP (net/tcp.c) and DNS,
 * follows redirects, understands chunked transfers, and lays out HTML:
 * headings, paragraphs, lists, links, bold and fixed-width text, simple
 * tables, horizontal rules, preformatted text and forms (text fields, check
 * boxes and buttons, sent with GET or POST). Images show as their
 * description. Secure (https) pages go over RibOS's TLS 1.3 (net/tls.c):
 * encrypted, but the site's certificate is not checked, which the status
 * bar says. Files that are not web pages are saved in Documents\Downloads.
 *
 * Everything runs from the window's tick: a page loads a little at a time
 * while the rest of RibOS carries on. */
#include "apps.h"
#include "tls.h"
#include "fs.h"
#include "net.h"

#define TOOLBAR_H  36
#define STATUS_H   22
#define MARGIN     10
#define MAX_PAGE   (4u << 20)
#define MAX_HIST   32
#define MAX_REDIRECTS 6
#define HOME_URL   "about:home"
static bool is_hex(int c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

static uint32_t hex_value(const char *s)
{
    uint32_t v = 0;
    while (*s == ' ')
        s++;
    for (; is_hex((unsigned char)*s); s++)
        v = v * 16 + (uint32_t)(*s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10);
    return v;
}

#define USER_AGENT "Mozilla/4.0 (compatible; MSIE 8.0; Windows NT 10.0; RibOS 10; Internet Explorer)"

enum { CMD_HOME = 1, CMD_BACK, CMD_FORWARD, CMD_RELOAD, CMD_STOP, CMD_SOURCE, CMD_ADDRESS, CMD_SAVE, CMD_EXIT,
       CMD_ABOUT, CMD_FAV = 50 };

static const char *const fav_urls[] = {
    HOME_URL, "http://frogfind.com/", "http://68k.news/", "http://info.cern.ch/hypertext/WWW/TheProject.html",
    "http://example.com/", "http://neverssl.com/", "http://textfiles.com/",
};

static const menu_item_t file_items[] = {
    { "Open...\tCtrl+O", CMD_ADDRESS }, { "Save As...", CMD_SAVE }, { "-", 0 }, { "Exit", CMD_EXIT },
};
static const menu_item_t view_items[] = {
    { "Stop\tEsc", CMD_STOP }, { "Refresh\tF5", CMD_RELOAD }, { "-", 0 }, { "Source", CMD_SOURCE },
};
static const menu_item_t fav_items[] = {
    { "RibOS Home Page", CMD_FAV + 0 }, { "-", 0 }, { "FrogFind!", CMD_FAV + 1 }, { "68k.news", CMD_FAV + 2 },
    { "The first web page (CERN)", CMD_FAV + 3 }, { "Example Domain", CMD_FAV + 4 }, { "NeverSSL", CMD_FAV + 5 },
    { "textfiles.com", CMD_FAV + 6 },
};
static const menu_item_t help_items[] = { { "About Internet Explorer", CMD_ABOUT } };
static const menu_t menus[] = { MENU("File", file_items), MENU("View", view_items), MENU("Favorites", fav_items),
                                MENU("Help", help_items) };

/* ---- the page's layout ------------------------------------------------------------- */

enum { F_NORMAL, F_BOLD, F_MONO, F_H1, F_H2, F_H3 };
enum { K_TEXT, K_HR, K_BULLET, K_INPUT, K_IMAGE };
enum { IN_TEXT, IN_PASSWORD, IN_SUBMIT, IN_CHECK, IN_RADIO, IN_HIDDEN, IN_TEXTAREA };

typedef struct {
    int x, y, w, h;
    uint8_t kind, font, underline;
    uint32_t color;
    int link, input;
    int text, len;                  /* in the text arena */
} item_t;

typedef struct {
    int form, type;
    char name[48], value[256];
    bool checked;
} input_t;

typedef struct { char action[512]; bool post; } form_t;

typedef struct {
    /* the address and history */
    char url[600];
    char typed[600];                /* the address bar */
    int caret;
    bool address_focus, select_all;
    char history[MAX_HIST][600];
    int nhist, hpos;
    /* loading */
    int phase;
    char host[128], path[512];
    uint16_t port;
    uint32_t ip;
    tcp_t *conn;
    tls_t *tls;                     /* https: the TLS connection (conn is then unused) */
    bool secure;
    char *post_body;
    char *resp;
    uint32_t resp_len, resp_cap;
    uint32_t last_data;
    int redirects;
    bool dns_waiting, dns_done, dns_ok;
    /* the page */
    char *source;                   /* the HTML (or text) shown */
    uint32_t source_len;
    bool is_text;
    char title[128];
    item_t *items;
    int nitems, cap_items;
    char *arena;
    int arena_len, arena_cap;
    char (*links)[512];
    int nlinks, cap_links;
    input_t *inputs;
    int ninputs, cap_inputs;
    form_t forms[16];
    int nforms;
    int doc_h, scroll, layout_w;
    uint32_t page_bg, page_fg;
    int hover_link, focus_input;
    char status[160];
} ie_t;

enum { P_IDLE, P_RESOLVE, P_CONNECT, P_RECEIVE, P_DONE };

static void navigate(window_t *w, const char *url, bool add_history);

/* the connection, plain or TLS */
static int c_state(ie_t *ie) { return ie->tls ? tls_state(ie->tls) : tcp_state(ie->conn); }
static int c_send(ie_t *ie, const void *d, int n) { return ie->tls ? tls_send(ie->tls, d, n) : tcp_send(ie->conn, d, n); }
static int c_available(ie_t *ie) { return ie->tls ? tls_available(ie->tls) : tcp_available(ie->conn); }
static int c_recv(ie_t *ie, void *b, int n) { return ie->tls ? tls_recv(ie->tls, b, n) : tcp_recv(ie->conn, b, n); }
static void show_html(window_t *w, const char *html, uint32_t len, bool text);

/* ---- URLs ---------------------------------------------------------------------------- */

static bool split_url(const char *url, char *scheme, char *host, uint16_t *port, char *path)
{
    const char *p = strstr(url, "://");
    if (!p)
        return false;
    size_t sl = MIN((size_t)(p - url), (size_t)15);
    memcpy(scheme, url, sl);
    scheme[sl] = 0;
    for (char *c = scheme; *c; c++)
        *c = tolower(*c);
    p += 3;
    size_t hl = 0;
    while (p[hl] && p[hl] != '/' && p[hl] != '?' && p[hl] != '#')
        hl++;
    char hp[160];
    hl = MIN(hl, sizeof hp - 1);
    memcpy(hp, p, hl);
    hp[hl] = 0;
    char *at = strrchr(hp, '@');                /* user@host: drop the user */
    char *h = at ? at + 1 : hp;
    char *colon = strchr(h, ':');
    *port = !strcmp(scheme, "https") ? 443 : 80;
    if (colon) {
        *colon = 0;
        *port = (uint16_t)atoi(colon + 1);
    }
    strlcpy(host, h, 128);
    for (char *c = host; *c; c++)
        *c = tolower(*c);
    const char *rest = p + hl;
    if (!*rest || *rest == '#')
        strlcpy(path, "/", 512);
    else if (*rest == '?')
        ksnprintf(path, 512, "/%s", rest);
    else
        strlcpy(path, rest, 512);
    char *hash = strchr(path, '#');
    if (hash)
        *hash = 0;
    return host[0] != 0;
}

/* a link's address, against the page's own */
static void resolve(const char *base, const char *href, char *out, size_t n)
{
    while (*href == ' ' || *href == '\n' || *href == '\t')
        href++;
    if (strstr(href, "://") || !strncasecmp(href, "about:", 6) || !strncasecmp(href, "mailto:", 7) ||
        !strncasecmp(href, "javascript:", 11)) {
        strlcpy(out, href, n);
        return;
    }
    char scheme[16], host[128], path[512];
    uint16_t port;
    if (!split_url(base, scheme, host, &port, path)) {
        strlcpy(out, href, n);
        return;
    }
    char origin[200];
    bool default_port = (port == 80 && !strcmp(scheme, "http")) || (port == 443 && !strcmp(scheme, "https"));
    if (default_port)
        ksnprintf(origin, sizeof origin, "%s://%s", scheme, host);
    else
        ksnprintf(origin, sizeof origin, "%s://%s:%u", scheme, host, port);
    if (href[0] == '/' && href[1] == '/') {
        ksnprintf(out, n, "%s:%s", scheme, href);
        return;
    }
    char full[1024];
    if (href[0] == '/') {
        strlcpy(full, href, sizeof full);
    } else if (href[0] == '?') {
        char *q = strchr(path, '?');
        if (q)
            *q = 0;
        ksnprintf(full, sizeof full, "%s%s", path, href);
    } else if (href[0] == '#' || !href[0]) {
        strlcpy(full, path, sizeof full);
    } else {
        char dir[512];
        strlcpy(dir, path, sizeof dir);
        char *q = strchr(dir, '?');
        if (q)
            *q = 0;
        char *slash = strrchr(dir, '/');
        if (slash)
            slash[1] = 0;
        ksnprintf(full, sizeof full, "%s%s", dir, href);
    }
    /* fold "." and ".." in the path (not in the query) */
    char clean[1024];
    int o = 0;
    char *query = strchr(full, '?');
    char qpart[600] = "";
    if (query) {
        strlcpy(qpart, query, sizeof qpart);
        *query = 0;
    }
    char *s = full;
    while (*s) {
        while (*s == '/')
            s++;
        char *e = s;
        while (*e && *e != '/')
            e++;
        int len = (int)(e - s);
        bool trailing = !*e;
        if (len == 1 && s[0] == '.') {
        } else if (len == 2 && s[0] == '.' && s[1] == '.') {
            while (o > 0 && clean[o - 1] != '/')
                o--;
            if (o > 0)
                o--;
        } else if (len) {
            clean[o++] = '/';
            memcpy(clean + o, s, len);
            o += len;
        }
        if (!trailing && !*(e + 1) && len)
            clean[o++] = '/';
        s = e;
        if (!*s)
            break;
    }
    if (!o)
        clean[o++] = '/';
    clean[o] = 0;
    ksnprintf(out, n, "%s%s%s", origin, clean, qpart);
}

static void url_encode(const char *in, char *out, size_t n)
{
    size_t o = 0;
    for (; *in && o + 4 < n; in++) {
        unsigned char c = *in;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            out[o++] = c;
        else if (c == ' ')
            out[o++] = '+';
        else
            o += ksnprintf(out + o, n - o, "%%%02X", c);
    }
    out[o] = 0;
}

/* ---- building the layout ------------------------------------------------------------- */

static int arena_add(ie_t *ie, const char *s, int n)
{
    if (ie->arena_len + n + 1 > ie->arena_cap) {
        int cap = MAX(ie->arena_cap * 2, ie->arena_len + n + 4096);
        char *a = krealloc(ie->arena, cap);
        if (!a)
            return -1;
        ie->arena = a;
        ie->arena_cap = cap;
    }
    memcpy(ie->arena + ie->arena_len, s, n);
    ie->arena[ie->arena_len + n] = 0;
    int at = ie->arena_len;
    ie->arena_len += n + 1;
    return at;
}

static item_t *add_item(ie_t *ie)
{
    if (ie->nitems >= 60000)
        return NULL;
    if (ie->nitems >= ie->cap_items) {
        int cap = MAX(ie->cap_items * 2, 256);
        item_t *it = krealloc(ie->items, cap * sizeof(item_t));
        if (!it)
            return NULL;
        ie->items = it;
        ie->cap_items = cap;
    }
    item_t *it = &ie->items[ie->nitems++];
    memset(it, 0, sizeof *it);
    it->link = it->input = -1;
    return it;
}

static int font_h(int f)
{
    switch (f) {
    case F_H1: return font_huge.height;
    case F_H2: return font_large_bold.height;
    case F_H3: return font_title.height;
    default: return FONT_H;
    }
}

static int text_w(int f, const char *s, int n)
{
    switch (f) {
    case F_MONO: return n * FONT_W;
    case F_BOLD: {
        char tmp[256];
        int k = MIN(n, 255);
        memcpy(tmp, s, k);
        tmp[k] = 0;
        return gfx_bold_width(tmp);
    }
    case F_H1: case F_H2: case F_H3: {
        char tmp[256];
        int k = MIN(n, 255);
        memcpy(tmp, s, k);
        tmp[k] = 0;
        return gfx_font_width(f == F_H1 ? &font_huge : f == F_H2 ? &font_large_bold : &font_title, tmp);
    }
    default: return gfx_text_width_n(s, n);
    }
}

/* the layout engine's state while it walks the HTML */
typedef struct {
    ie_t *ie;
    int x, y, left, right;
    int line_start;                 /* first item on the current line */
    int line_h;
    bool center, pre, space_pending, at_line_start;
    int font, link, bold, mono, underline;
    uint32_t color;
    int list_depth, list_num[8];
    bool list_ordered[8];
    int heading;
    int indent;
    int cell;                       /* the table cell in the row */
    int form;
    bool in_title, skip;            /* <title>, <script>/<style>/<head> */
    int skip_depth;
    char skip_tag[16];
    int select_input;
} lay_t;

static void finish_line(lay_t *L)
{
    ie_t *ie = L->ie;
    int h = 0, minx = 1 << 30, maxx = 0;
    for (int i = L->line_start; i < ie->nitems; i++) {
        h = MAX(h, ie->items[i].h);
        minx = MIN(minx, ie->items[i].x);
        maxx = MAX(maxx, ie->items[i].x + ie->items[i].w);
    }
    if (ie->nitems > L->line_start) {
        int shift = L->center ? MAX((L->right - L->left - (maxx - L->left)) / 2, 0) : 0;
        for (int i = L->line_start; i < ie->nitems; i++) {
            ie->items[i].y = L->y + h - ie->items[i].h;     /* bottoms line up */
            ie->items[i].x += shift;
        }
        L->y += h + 2;
    } else if (L->line_h) {
        L->y += L->line_h;
    }
    L->line_start = ie->nitems;
    L->x = L->left;
    L->line_h = 0;
    L->space_pending = false;
    L->at_line_start = true;
}

static void new_line(lay_t *L)
{
    if (L->x > L->left || L->ie->nitems > L->line_start)
        finish_line(L);
}

static void block_gap(lay_t *L, int gap)
{
    new_line(L);
    /* no stacking of gaps */
    static int last_y = -1;
    if (L->y != last_y)
        L->y += gap;
    last_y = L->y;
}

static int cur_font(lay_t *L)
{
    if (L->heading == 1) return F_H1;
    if (L->heading == 2) return F_H2;
    if (L->heading == 3) return F_H3;
    if (L->mono) return F_MONO;
    if (L->bold || L->heading) return F_BOLD;
    return F_NORMAL;
}

static void put_word(lay_t *L, const char *s, int n)
{
    ie_t *ie = L->ie;
    int f = cur_font(L);
    int sw = text_w(f, " ", 1);
    int ww = text_w(f, s, n);
    if (L->space_pending && !L->at_line_start)
        L->x += sw;
    L->space_pending = false;
    if (L->x + ww > L->right && L->x > L->left && !L->pre) {
        finish_line(L);
    }
    /* words longer than the line are cut */
    while (ww > L->right - L->left && n > 1 && !L->pre) {
        int k = n;
        while (k > 1 && text_w(f, s, k) > L->right - L->x)
            k--;
        put_word(L, s, k);
        finish_line(L);
        s += k;
        n -= k;
        ww = text_w(f, s, n);
    }
    item_t *it = add_item(ie);
    if (!it)
        return;
    it->kind = K_TEXT;
    it->font = (uint8_t)f;
    it->x = L->x;
    it->w = ww;
    it->h = font_h(f);
    it->link = L->link;
    it->underline = L->underline || L->link >= 0;
    it->color = L->link >= 0 ? 0x0033CC : L->color;
    it->text = arena_add(ie, s, n);
    it->len = n;
    L->x += ww;
    L->line_h = MAX(L->line_h, it->h);
    L->at_line_start = false;
}

/* text between tags: words, or lines in <pre> */
static void put_text(lay_t *L, const char *s, int n)
{
    if (L->skip)
        return;
    if (L->in_title) {
        ie_t *ie = L->ie;
        int k = strlen(ie->title);
        for (int i = 0; i < n && k < (int)sizeof ie->title - 1; i++)
            ie->title[k++] = (s[i] == '\n' || s[i] == '\t') ? ' ' : s[i];
        ie->title[k] = 0;
        return;
    }
    if (L->pre) {
        int start = 0;
        for (int i = 0; i <= n; i++)
            if (i == n || s[i] == '\n') {
                if (i > start)
                    put_word(L, s + start, i - start);
                if (i < n) {
                    if (L->ie->nitems == L->line_start)
                        L->line_h = FONT_H;
                    finish_line(L);
                }
                start = i + 1;
            }
        return;
    }
    int i = 0;
    while (i < n) {
        if (s[i] == ' ' || s[i] == '\n' || s[i] == '\t' || s[i] == '\r') {
            L->space_pending = true;
            i++;
            continue;
        }
        int j = i;
        while (j < n && s[j] != ' ' && s[j] != '\n' && s[j] != '\t' && s[j] != '\r')
            j++;
        put_word(L, s + i, j - i);
        i = j;
    }
}

/* ---- HTML ---------------------------------------------------------------------------- */

/* the value of an attribute in a tag's text ("a href=x"), or false */
static bool attr(const char *tag, int tlen, const char *name, char *out, size_t n)
{
    size_t nl = strlen(name);
    for (int i = 0; i < tlen; i++) {
        if ((i == 0 || tag[i - 1] == ' ' || tag[i - 1] == '\t' || tag[i - 1] == '\n' || tag[i - 1] == '"' ||
             tag[i - 1] == '\'') && !strncasecmp(tag + i, name, nl)) {
            int j = i + (int)nl;
            while (j < tlen && (tag[j] == ' ' || tag[j] == '\t' || tag[j] == '\n'))
                j++;
            if (j < tlen && tag[j] == '=') {
                j++;
                while (j < tlen && (tag[j] == ' ' || tag[j] == '\t' || tag[j] == '\n'))
                    j++;
                char quote = (j < tlen && (tag[j] == '"' || tag[j] == '\'')) ? tag[j++] : 0;
                size_t o = 0;
                while (j < tlen && (quote ? tag[j] != quote : (tag[j] != ' ' && tag[j] != '>' && tag[j] != '\t')) &&
                       o + 1 < n)
                    out[o++] = tag[j++];
                out[o] = 0;
                return true;
            }
            if (j >= tlen || tag[j] == ' ' || tag[j] == '/') {       /* a bare attribute */
                out[0] = 0;
                return true;
            }
        }
    }
    return false;
}

/* &amp; and friends, and UTF-8, to the characters the font has */
static int decode_text(const char *s, int n, char *out, int max)
{
    int o = 0;
    for (int i = 0; i < n && o < max - 4;) {
        unsigned char c = s[i];
        uint32_t cp = c;
        if (c == '&') {
            int j = i + 1;
            while (j < n && j - i < 10 && s[j] != ';' && s[j] != '&' && s[j] != ' ' && s[j] != '<')
                j++;
            if (j < n && s[j] == ';') {
                char ent[12];
                int el = MIN(j - i - 1, 11);
                memcpy(ent, s + i + 1, el);
                ent[el] = 0;
                cp = 0;
                if (ent[0] == '#')
                    cp = (ent[1] == 'x' || ent[1] == 'X') ? hex_value(ent + 2) : (uint32_t)atoi(ent + 1);
                else if (!strcmp(ent, "amp")) cp = '&';
                else if (!strcmp(ent, "lt")) cp = '<';
                else if (!strcmp(ent, "gt")) cp = '>';
                else if (!strcmp(ent, "quot")) cp = '"';
                else if (!strcmp(ent, "apos")) cp = '\'';
                else if (!strcmp(ent, "nbsp")) cp = 0xA0;
                else if (!strcmp(ent, "copy")) cp = 0xA9;
                else if (!strcmp(ent, "reg")) cp = 0xAE;
                else if (!strcmp(ent, "mdash")) cp = 0x2014;
                else if (!strcmp(ent, "ndash")) cp = 0x2013;
                else if (!strcmp(ent, "hellip")) cp = 0x2026;
                else if (!strcmp(ent, "laquo")) cp = 0xAB;
                else if (!strcmp(ent, "raquo")) cp = 0xBB;
                else if (!strcmp(ent, "lsquo") || !strcmp(ent, "rsquo")) cp = '\'';
                else if (!strcmp(ent, "ldquo") || !strcmp(ent, "rdquo")) cp = '"';
                else if (!strcmp(ent, "bull") || !strcmp(ent, "middot")) cp = 0x2022;
                else if (!strcmp(ent, "times")) cp = 'x';
                else if (strlen(ent) > 4 && isalpha((unsigned char)ent[0]) &&
                         (!strcmp(ent + 1, "acute") || !strcmp(ent + 1, "grave") || !strcmp(ent + 1, "circ") ||
                          !strcmp(ent + 1, "uml") || !strcmp(ent + 1, "tilde") || !strcmp(ent + 1, "cedil") ||
                          !strcmp(ent + 1, "ring") || !strcmp(ent + 1, "slash")))
                    cp = (unsigned char)ent[0];          /* e.g. &eacute; as e */
                else if (!strcmp(ent, "szlig")) cp = 's';
                if (cp) {
                    i = j + 1;
                    goto have_cp;
                }
            }
            cp = '&';
            i++;
        } else if (c >= 0xC0) {
            int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            cp = c & (0x3F >> more);
            i++;
            for (; more && i < n && ((unsigned char)s[i] & 0xC0) == 0x80; more--)
                cp = (cp << 6) | ((unsigned char)s[i++] & 63);
        } else {
            i++;
        }
    have_cp:
        if (cp < 128) {
            out[o++] = (char)cp;
            continue;
        }
        const char *rep = "?";
        switch (cp) {
        case 0xA0: rep = " "; break;
        case 0xA9: rep = "(c)"; break;
        case 0xAE: rep = "(R)"; break;
        case 0xAB: rep = "<<"; break;
        case 0xBB: rep = ">>"; break;
        case 0xB7: case 0x2022: rep = "*"; break;
        case 0x2013: case 0x2014: case 0x2212: rep = "-"; break;
        case 0x2018: case 0x2019: case 0x2032: rep = "'"; break;
        case 0x201C: case 0x201D: case 0x2033: rep = "\""; break;
        case 0x2026: rep = "..."; break;
        case 0x20AC: rep = "EUR"; break;
        case 0xA3: rep = "GBP"; break;
        case 0xB0: rep = " deg"; break;
        default:
            if (cp >= 0xC0 && cp <= 0xFF) {             /* Latin-1 letters without their accents */
                static const char base[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
                char b[2] = { base[cp - 0xC0], 0 };
                out[o++] = b[0];
                continue;
            }
            break;
        }
        for (const char *r = rep; *r && o < max - 1; r++)
            out[o++] = *r;
    }
    out[o] = 0;
    return o;
}

static int add_input(lay_t *L, int type, const char *name, const char *value)
{
    ie_t *ie = L->ie;
    if (ie->ninputs >= ie->cap_inputs) {
        int cap = MAX(ie->cap_inputs * 2, 16);
        input_t *in = krealloc(ie->inputs, cap * sizeof(input_t));
        if (!in)
            return -1;
        ie->inputs = in;
        ie->cap_inputs = cap;
    }
    input_t *in = &ie->inputs[ie->ninputs];
    memset(in, 0, sizeof *in);
    in->form = L->form;
    in->type = type;
    strlcpy(in->name, name, sizeof in->name);
    decode_text(value, strlen(value), in->value, sizeof in->value);
    return ie->ninputs++;
}

static void put_box(lay_t *L, int kind, int w, int h, int input, const char *text)
{
    ie_t *ie = L->ie;
    if (L->space_pending && !L->at_line_start)
        L->x += 4;
    L->space_pending = false;
    if (L->x + w > L->right && L->x > L->left)
        finish_line(L);
    item_t *it = add_item(ie);
    if (!it)
        return;
    it->kind = (uint8_t)kind;
    it->x = L->x;
    it->w = w;
    it->h = h;
    it->input = input;
    it->link = L->link;
    it->color = 0x606060;
    if (text) {
        it->text = arena_add(ie, text, strlen(text));
        it->len = strlen(text);
    }
    L->x += w + 2;
    L->line_h = MAX(L->line_h, h);
    L->at_line_start = false;
}

static int add_link(ie_t *ie, const char *href)
{
    if (ie->nlinks >= ie->cap_links) {
        int cap = MAX(ie->cap_links * 2, 32);
        char (*l)[512] = krealloc(ie->links, cap * sizeof *l);
        if (!l)
            return -1;
        ie->links = l;
        ie->cap_links = cap;
    }
    resolve(ie->url, href, ie->links[ie->nlinks], 512);
    return ie->nlinks++;
}

static uint32_t parse_color(const char *s, uint32_t def)
{
    static const struct { const char *n; uint32_t c; } named[] = {
        { "black", 0 }, { "white", 0xFFFFFF }, { "red", 0xFF0000 }, { "green", 0x008000 }, { "blue", 0x0000FF },
        { "navy", 0x000080 }, { "gray", 0x808080 }, { "grey", 0x808080 }, { "silver", 0xC0C0C0 }, { "maroon", 0x800000 },
        { "purple", 0x800080 }, { "teal", 0x008080 }, { "olive", 0x808000 }, { "yellow", 0xFFFF00 }, { "orange", 0xFFA500 },
    };
    if (s[0] == '#' || is_hex((unsigned char)s[0])) {
        const char *h = s[0] == '#' ? s + 1 : s;
        if (strlen(h) == 3) {
            uint32_t v = hex_value(h);
            return ((v >> 8 & 15) * 17) << 16 | ((v >> 4 & 15) * 17) << 8 | (v & 15) * 17;
        }
        if (strlen(h) >= 6)
            return hex_value(h) & 0xFFFFFF;
    }
    for (unsigned i = 0; i < ARRAY_SIZE(named); i++)
        if (!strcasecmp(s, named[i].n))
            return named[i].c;
    return def;
}

static void open_tag(lay_t *L, const char *name, const char *tag, int tlen)
{
    ie_t *ie = L->ie;
    char v[512];
    if (!strcmp(name, "title")) { L->in_title = true; ie->title[0] = 0; return; }
    if (!strcmp(name, "script") || !strcmp(name, "style") || !strcmp(name, "head") || !strcmp(name, "svg") ||
        !strcmp(name, "iframe") || !strcmp(name, "object") || !strcmp(name, "template") || !strcmp(name, "option")) {
        if (!strcmp(name, "option") && L->select_input >= 0 && L->select_input < ie->ninputs) {
            input_t *in = &ie->inputs[L->select_input];
            if (attr(tag, tlen, "value", v, sizeof v) && (!in->value[0] || attr(tag, tlen, "selected", v + 256, 8)))
                strlcpy(in->value, v, sizeof in->value);
        }
        if (!strcmp(name, "head"))
            return;                         /* <title> inside it still counts */
        L->skip = true;
        strlcpy(L->skip_tag, name, sizeof L->skip_tag);
        return;
    }
    if (!strcmp(name, "body")) {
        if (attr(tag, tlen, "bgcolor", v, sizeof v))
            ie->page_bg = parse_color(v, ie->page_bg);
        if (attr(tag, tlen, "text", v, sizeof v))
            L->color = ie->page_fg = parse_color(v, ie->page_fg);
        return;
    }
    if (!strcmp(name, "br")) {
        if (ie->nitems == L->line_start)
            L->line_h = FONT_H;
        finish_line(L);
        return;
    }
    if (!strcmp(name, "p") || !strcmp(name, "div") || !strcmp(name, "section") || !strcmp(name, "article") ||
        !strcmp(name, "header") || !strcmp(name, "footer") || !strcmp(name, "nav") || !strcmp(name, "main") ||
        !strcmp(name, "aside") || !strcmp(name, "center") || !strcmp(name, "dl") || !strcmp(name, "figure") ||
        !strcmp(name, "address") || !strcmp(name, "table")) {
        block_gap(L, !strcmp(name, "p") ? 8 : 2);
        if (!strcmp(name, "center") || (attr(tag, tlen, "align", v, sizeof v) && !strcasecmp(v, "center")))
            L->center = true;
        return;
    }
    if (name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && !name[2]) {
        block_gap(L, name[1] <= '2' ? 14 : 10);
        L->heading = name[1] - '0';
        if (attr(tag, tlen, "align", v, sizeof v) && !strcasecmp(v, "center"))
            L->center = true;
        return;
    }
    if (!strcmp(name, "ul") || !strcmp(name, "ol") || !strcmp(name, "menu") || !strcmp(name, "dir")) {
        block_gap(L, L->list_depth ? 0 : 6);
        if (L->list_depth < 7) {
            L->list_depth++;
            L->list_num[L->list_depth] = 0;
            L->list_ordered[L->list_depth] = !strcmp(name, "ol");
        }
        L->left = MARGIN + L->indent + L->list_depth * 26;
        L->x = L->left;
        return;
    }
    if (!strcmp(name, "li")) {
        new_line(L);
        L->x = L->left;
        int d = MAX(L->list_depth, 1);
        if (L->list_ordered[d]) {
            char num[12];
            int n = ksnprintf(num, sizeof num, "%d.", ++L->list_num[d]);
            int save = L->x;
            L->x = L->left - text_w(F_NORMAL, num, n) - 5;
            put_word(L, num, n);
            L->x = save;
        } else {
            item_t *it = add_item(ie);
            if (it) {
                it->kind = K_BULLET;
                it->x = L->left - 14;
                it->w = 6;
                it->h = FONT_H;
                it->color = L->color;
            }
        }
        L->at_line_start = true;
        return;
    }
    if (!strcmp(name, "dt")) { new_line(L); L->bold++; return; }
    if (!strcmp(name, "dd")) { new_line(L); L->left = MARGIN + L->indent + 30; L->x = L->left; return; }
    if (!strcmp(name, "blockquote")) {
        block_gap(L, 6);
        L->indent += 30;
        L->left += 30;
        L->right -= 20;
        L->x = L->left;
        return;
    }
    if (!strcmp(name, "pre") || !strcmp(name, "listing") || !strcmp(name, "xmp") || !strcmp(name, "plaintext")) {
        block_gap(L, 6);
        L->pre = true;
        L->mono++;
        return;
    }
    if (!strcmp(name, "hr")) {
        new_line(L);
        item_t *it = add_item(ie);
        if (it) {
            it->kind = K_HR;
            it->x = L->left;
            it->w = L->right - L->left;
            it->h = 10;
        }
        L->line_h = 10;
        finish_line(L);
        return;
    }
    if (!strcmp(name, "tr")) { new_line(L); L->cell = 0; return; }
    if (!strcmp(name, "td") || !strcmp(name, "th")) {
        if (L->cell++ > 0) {
            L->x += 16;
            L->space_pending = false;
        }
        if (!strcmp(name, "th"))
            L->bold++;
        return;
    }
    if (!strcmp(name, "a")) {
        if (attr(tag, tlen, "href", v, sizeof v))
            L->link = add_link(ie, v);
        return;
    }
    if (!strcmp(name, "b") || !strcmp(name, "strong")) { L->bold++; return; }
    if (!strcmp(name, "u") || !strcmp(name, "ins")) { L->underline++; return; }
    if (!strcmp(name, "code") || !strcmp(name, "tt") || !strcmp(name, "kbd") || !strcmp(name, "samp")) { L->mono++; return; }
    if (!strcmp(name, "font")) {
        if (attr(tag, tlen, "color", v, sizeof v))
            L->color = parse_color(v, L->color);
        return;
    }
    if (!strcmp(name, "img")) {
        char alt[128] = "";
        if (attr(tag, tlen, "alt", v, sizeof v)) {
            decode_text(v, strlen(v), alt, sizeof alt);
        }
        char label[140];
        if (alt[0])
            ksnprintf(label, sizeof label, "[%s]", alt);
        else
            strlcpy(label, L->link >= 0 ? "[image]" : "", sizeof label);
        if (label[0])
            put_box(L, K_IMAGE, gfx_text_width(label) + 6, FONT_H + 2, -1, label);
        return;
    }
    if (!strcmp(name, "form")) {
        new_line(L);
        if (ie->nforms < 16) {
            form_t *f = &ie->forms[ie->nforms];
            f->post = attr(tag, tlen, "method", v, sizeof v) && !strcasecmp(v, "post");
            if (attr(tag, tlen, "action", v, sizeof v) && v[0])
                resolve(ie->url, v, f->action, sizeof f->action);
            else
                strlcpy(f->action, ie->url, sizeof f->action);
            L->form = ie->nforms++;
        }
        return;
    }
    if (!strcmp(name, "input") || !strcmp(name, "button") || !strcmp(name, "textarea") || !strcmp(name, "select")) {
        char type[16] = "text", nm[48] = "", val[256] = "";
        attr(tag, tlen, "type", type, sizeof type);
        attr(tag, tlen, "name", nm, sizeof nm);
        attr(tag, tlen, "value", val, sizeof val);
        if (!strcmp(name, "button")) {
            if (!attr(tag, tlen, "type", type, sizeof type) || !strcasecmp(type, "submit"))
                strlcpy(type, "submit", sizeof type);
            if (!val[0])
                strlcpy(val, "Submit", sizeof val);
            L->skip = true;                 /* its contents are its label */
            strlcpy(L->skip_tag, "button", sizeof L->skip_tag);
        }
        if (!strcmp(name, "select")) {
            int i = add_input(L, IN_HIDDEN, nm, "");
            L->select_input = i;
            return;
        }
        int t = !strcmp(name, "textarea") ? IN_TEXTAREA : !strcasecmp(type, "password") ? IN_PASSWORD :
                (!strcasecmp(type, "submit") || !strcasecmp(type, "image")) ? IN_SUBMIT :
                !strcasecmp(type, "checkbox") ? IN_CHECK : !strcasecmp(type, "radio") ? IN_RADIO :
                (!strcasecmp(type, "hidden") || !strcasecmp(type, "reset") || !strcasecmp(type, "button") ||
                 !strcasecmp(type, "file")) ? IN_HIDDEN : IN_TEXT;
        if (t == IN_SUBMIT && !val[0])
            strlcpy(val, "Submit", sizeof val);
        int i = add_input(L, t, nm, val);
        if (i < 0)
            return;
        ie->inputs[i].checked = attr(tag, tlen, "checked", v, sizeof v);
        if (t == IN_TEXTAREA) {
            L->skip = true;                 /* the text inside becomes its value */
            strlcpy(L->skip_tag, "textarea", sizeof L->skip_tag);
        }
        int size = attr(tag, tlen, "size", v, sizeof v) ? CLAMP(atoi(v), 4, 60) : 20;
        switch (t) {
        case IN_TEXT: case IN_PASSWORD: put_box(L, K_INPUT, size * 8 + 8, 22, i, NULL); break;
        case IN_TEXTAREA: put_box(L, K_INPUT, MIN(360, L->right - L->left), 80, i, NULL); break;
        case IN_SUBMIT: put_box(L, K_INPUT, gfx_text_width(ie->inputs[i].value) + 24, 24, i, NULL); break;
        case IN_CHECK: case IN_RADIO: put_box(L, K_INPUT, 14, 16, i, NULL); break;
        }
        return;
    }
}

static void close_tag(lay_t *L, const char *name)
{
    if (L->skip) {
        if (!strcmp(name, L->skip_tag)) {
            L->skip = false;
            if (!strcmp(name, "button"))
                return;
        }
        return;
    }
    if (!strcmp(name, "title")) { L->in_title = false; return; }
    if (!strcmp(name, "select")) { L->select_input = -1; return; }
    if (!strcmp(name, "a")) { L->link = -1; return; }
    if (!strcmp(name, "b") || !strcmp(name, "strong") || !strcmp(name, "th") || !strcmp(name, "dt")) {
        if (L->bold) L->bold--;
        return;
    }
    if (!strcmp(name, "u") || !strcmp(name, "ins")) { if (L->underline) L->underline--; return; }
    if (!strcmp(name, "code") || !strcmp(name, "tt") || !strcmp(name, "kbd") || !strcmp(name, "samp")) {
        if (L->mono) L->mono--;
        return;
    }
    if (!strcmp(name, "font")) { L->color = L->ie->page_fg; return; }
    if (name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && !name[2]) {
        new_line(L);
        L->heading = 0;
        L->center = false;
        block_gap(L, 6);
        return;
    }
    if (!strcmp(name, "p") || !strcmp(name, "div") || !strcmp(name, "center") || !strcmp(name, "table") ||
        !strcmp(name, "section") || !strcmp(name, "article") || !strcmp(name, "header") || !strcmp(name, "footer") ||
        !strcmp(name, "nav") || !strcmp(name, "main") || !strcmp(name, "aside") || !strcmp(name, "dl") ||
        !strcmp(name, "form") || !strcmp(name, "figure") || !strcmp(name, "address")) {
        new_line(L);
        if (!strcmp(name, "p"))
            block_gap(L, 6);
        L->center = false;
        if (!strcmp(name, "form"))
            L->form = -1;
        return;
    }
    if (!strcmp(name, "ul") || !strcmp(name, "ol") || !strcmp(name, "menu") || !strcmp(name, "dir")) {
        new_line(L);
        if (L->list_depth)
            L->list_depth--;
        L->left = MARGIN + L->indent + L->list_depth * 26;
        L->x = L->left;
        if (!L->list_depth)
            block_gap(L, 6);
        return;
    }
    if (!strcmp(name, "dd")) { new_line(L); L->left = MARGIN + L->indent + L->list_depth * 26; L->x = L->left; return; }
    if (!strcmp(name, "blockquote")) {
        new_line(L);
        L->indent -= 30;
        L->left -= 30;
        L->right += 20;
        L->x = L->left;
        block_gap(L, 6);
        return;
    }
    if (!strcmp(name, "pre") || !strcmp(name, "listing") || !strcmp(name, "xmp")) {
        new_line(L);
        L->pre = false;
        if (L->mono) L->mono--;
        block_gap(L, 6);
        return;
    }
    if (!strcmp(name, "tr")) { new_line(L); return; }
}

static void free_layout(ie_t *ie)
{
    kfree(ie->items);
    kfree(ie->arena);
    kfree(ie->links);
    kfree(ie->inputs);
    ie->items = NULL;
    ie->arena = NULL;
    ie->links = NULL;
    ie->inputs = NULL;
    ie->nitems = ie->cap_items = ie->arena_len = ie->arena_cap = 0;
    ie->nlinks = ie->cap_links = ie->ninputs = ie->cap_inputs = ie->nforms = 0;
}

/* lay the page out for a width; keeps what was typed into forms */
static void layout(window_t *w, int width)
{
    ie_t *ie = w->data;
    input_t saved[32];
    int nsaved = MIN(ie->ninputs, 32);
    if (ie->inputs)
        memcpy(saved, ie->inputs, nsaved * sizeof(input_t));
    free_layout(ie);
    ie->layout_w = width;
    ie->page_bg = COL_WHITE;
    ie->page_fg = COL_BLACK;
    lay_t L;
    memset(&L, 0, sizeof L);
    L.ie = ie;
    L.left = L.x = MARGIN;
    L.right = MAX(width - MARGIN, MARGIN + 80);
    L.y = MARGIN;
    L.link = -1;
    L.form = -1;
    L.select_input = -1;
    L.color = COL_BLACK;
    L.at_line_start = true;
    const char *s = ie->source;
    uint32_t n = ie->source_len;
    if (ie->is_text) {
        L.pre = true;
        L.mono = 1;
        char buf[512];
        uint32_t start = 0;
        for (uint32_t i = 0; i <= n; i++)
            if (i == n || s[i] == '\n' || i - start >= 400) {
                int k = decode_text(s + start, (int)(i - start), buf, sizeof buf);
                int o = 0;
                for (int j = 0; j < k; j++)
                    if (buf[j] != '\r')
                        buf[o++] = buf[j] == '\t' ? ' ' : buf[j];
                if (o)
                    put_word(&L, buf, o);
                if (!ie->nitems || ie->nitems == L.line_start)
                    L.line_h = FONT_H;
                finish_line(&L);
                start = i + 1;
            }
    } else {
        static char text[8192];
        uint32_t i = 0;
        while (i < n) {
            if (s[i] == '<') {
                if (i + 3 < n && !strncmp(s + i, "<!--", 4)) {         /* a comment */
                    const char *e = NULL;
                    for (uint32_t j = i + 4; j + 2 < n; j++)
                        if (s[j] == '-' && s[j + 1] == '-' && s[j + 2] == '>') {
                            e = s + j;
                            break;
                        }
                    i = e ? (uint32_t)(e - s) + 3 : n;
                    continue;
                }
                uint32_t j = i + 1;
                char quote = 0;
                while (j < n && (quote || s[j] != '>')) {
                    if (s[j] == '"' || s[j] == '\'')
                        quote = quote == s[j] ? 0 : quote ? quote : s[j];
                    j++;
                }
                const char *tag = s + i + 1;
                int tlen = (int)(j - i - 1);
                bool closing = tlen > 0 && tag[0] == '/';
                if (closing)
                    tag++, tlen--;
                char name[16];
                int k = 0;
                while (k < tlen && k < 15 && (isalnum((unsigned char)tag[k]) || tag[k] == '!'))
                    name[k] = (char)tolower(tag[k]), k++;
                name[k] = 0;
                /* <script> and friends end only at their own closing tag */
                if (closing)
                    close_tag(&L, name);
                else if (name[0] && name[0] != '!')
                    open_tag(&L, name, tag, tlen);
                if (L.skip && (!strcmp(L.skip_tag, "script") || !strcmp(L.skip_tag, "style") ||
                               !strcmp(L.skip_tag, "textarea"))) {
                    char endtag[24];
                    int el = ksnprintf(endtag, sizeof endtag, "</%s", L.skip_tag);
                    uint32_t e = j + 1;
                    while (e + el < n && strncasecmp(s + e, endtag, el))
                        e++;
                    if (!strcmp(L.skip_tag, "textarea") && ie->ninputs) {
                        input_t *in = &ie->inputs[ie->ninputs - 1];
                        decode_text(s + j + 1, (int)MIN(e - j - 1, (uint32_t)255), in->value, sizeof in->value);
                    }
                    L.skip = false;
                    while (e < n && s[e] != '>')
                        e++;
                    i = e + 1;
                    continue;
                }
                i = j + 1;
                continue;
            }
            uint32_t j = i;
            while (j < n && s[j] != '<')
                j++;
            uint32_t at = i;
            while (at < j) {
                uint32_t chunk = MIN(j - at, 4000u);
                int k = decode_text(s + at, (int)chunk, text, sizeof text);
                put_text(&L, text, k);
                at += chunk;
            }
            i = j;
        }
    }
    finish_line(&L);
    ie->doc_h = L.y + MARGIN;
    for (int i = 0; i < nsaved && i < ie->ninputs; i++)
        if (saved[i].type == ie->inputs[i].type && !strcmp(saved[i].name, ie->inputs[i].name)) {
            strlcpy(ie->inputs[i].value, saved[i].value, sizeof ie->inputs[i].value);
            ie->inputs[i].checked = saved[i].checked;
        }
}

/* ---- loading -------------------------------------------------------------------------- */

static void update_title(window_t *w)
{
    ie_t *ie = w->data;
    char t[160];
    ksnprintf(t, sizeof t, "%s - Internet Explorer", ie->title[0] ? ie->title : ie->url);
    wm_set_title(w, t);
}

static void stop_loading(ie_t *ie)
{
    if (ie->conn)
        tcp_close(ie->conn);
    ie->conn = NULL;
    if (ie->tls)
        tls_close(ie->tls);
    ie->tls = NULL;
    if (ie->dns_waiting)
        dns_cancel(ie);
    ie->dns_waiting = false;
    ie->phase = P_IDLE;
    kfree(ie->resp);
    ie->resp = NULL;
    ie->resp_len = ie->resp_cap = 0;
}

static void show_html(window_t *w, const char *html, uint32_t len, bool text)
{
    ie_t *ie = w->data;
    char *copy = kmalloc(len + 1);
    if (!copy)
        return;
    memcpy(copy, html, len);
    copy[len] = 0;
    kfree(ie->source);
    ie->source = copy;
    ie->source_len = len;
    ie->is_text = text;
    ie->title[0] = 0;
    ie->scroll = 0;
    ie->hover_link = -1;
    ie->focus_input = -1;
    ie->ninputs = 0;
    layout(w, w->cw - SCROLLBAR_W);
    update_title(w);
    wm_invalidate();
}

static void show_message(window_t *w, const char *title, const char *body)
{
    char page[2048];
    int n = ksnprintf(page, sizeof page,
                      "<html><head><title>%s</title></head><body><h2>%s</h2>%s"
                      "<hr><p><a href=\"" HOME_URL "\">Go to the RibOS home page</a></p></body></html>",
                      title, title, body);
    show_html(w, page, n, false);
}

static const char home_page[] =
    "<html><head><title>RibOS Home Page</title></head><body>"
    "<h1>Welcome to the Internet</h1>"
    "<p>This is <b>Internet Explorer for RibOS 10</b>. It opens web pages over plain HTTP. Type an address in the "
    "bar above, or search the web here:</p>"
    "<form action=\"http://frogfind.com/\" method=\"get\"><input type=\"text\" name=\"q\" size=\"34\"> "
    "<input type=\"submit\" value=\"Search with FrogFind\"></form>"
    "<h3>Places to visit</h3><ul>"
    "<li><a href=\"http://frogfind.com/\">FrogFind!</a> - a search engine for old browsers; it can also show "
    "secure (https) pages in a simple form</li>"
    "<li><a href=\"http://68k.news/\">68k.news</a> - today's headlines, made for old computers</li>"
    "<li><a href=\"http://info.cern.ch/hypertext/WWW/TheProject.html\">The first web page</a>, from CERN in 1991</li>"
    "<li><a href=\"http://textfiles.com/\">textfiles.com</a> - writing from the early days of computers</li>"
    "<li><a href=\"http://example.com/\">Example Domain</a></li>"
    "<li><a href=\"http://neverssl.com/\">NeverSSL</a></li>"
    "</ul><h3>Good to know</h3><ul>"
    "<li>Pictures are shown as their descriptions, in [brackets].</li>"
    "<li>Secure pages (https://) are encrypted with TLS 1.3, but Internet Explorer for RibOS doesn't check the "
    "site's certificate, so it can't tell an impostor from the real site. Don't type passwords into them.</li>"
    "<li>Files that are not web pages, such as programs, are saved in <b>Documents\\Downloads</b>. Windows "
    "programs made for ARM64 run on RibOS.</li>"
    "<li>Backspace goes back, F5 reloads, and Favorites has the places above.</li>"
    "</ul></body></html>";

static void finish_download(window_t *w, const char *ctype, const char *body, uint32_t len)
{
    ie_t *ie = w->data;
    /* a name for it: the last part of the path */
    char name[FS_NAME_MAX + 1] = "download";
    const char *slash = strrchr(ie->path, '/');
    if (slash && slash[1]) {
        int k = 0;
        for (const char *p = slash + 1; *p && *p != '?' && k < FS_NAME_MAX; p++) {
            char c = *p;
            if (c == '%' && is_hex((unsigned char)p[1]) && is_hex((unsigned char)p[2])) {
                char hex[3] = { p[1], p[2], 0 };
                c = (char)hex_value(hex);
                p += 2;
            }
            name[k++] = (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
                         c == '>' || c == '|') ? '_' : c;
        }
        name[k] = 0;
    }
    char path[FS_PATH_MAX];
    fs_mkdir("Documents/Downloads");
    fs_join("Documents/Downloads", name, path);
    char msg[700];
    if (fs_write(path, body, len)) {
        files_changed();
        char size[32];
        format_size(len, size, sizeof size);
        ksnprintf(msg, sizeof msg, "<p><b>%s</b> (%s, %s) was saved in Documents\\Downloads.</p>"
                                   "<p>Open it from <a href=\"file:///Documents/Downloads\">the Downloads folder</a>. "
                                   "Windows programs for ARM64 run with a double-click.</p>", name, size, ctype);
        show_message(w, "Download complete", msg);
    } else {
        show_message(w, "The download could not be saved", "<p>There is not enough room on the disk.</p>");
    }
}

/* the whole response is here: what to do with it */
static void response_done(window_t *w)
{
    ie_t *ie = w->data;
    const char *cipher = ie->tls ? tls_cipher(ie->tls) : NULL;     /* the connection closes below */
    char *r = ie->resp;
    uint32_t n = ie->resp_len;
    char *end = NULL;
    for (uint32_t i = 0; i + 3 < n; i++)
        if (r[i] == '\r' && r[i + 1] == '\n' && r[i + 2] == '\r' && r[i + 3] == '\n') {
            end = r + i;
            break;
        }
    if (!end || n < 12 || strncmp(r, "HTTP/", 5)) {
        stop_loading(ie);
        show_message(w, "Internet Explorer cannot display the webpage",
                     "<p>The server did not answer as a web server should.</p>");
        return;
    }
    *end = 0;
    char *body = end + 4;
    uint32_t blen = n - (uint32_t)(body - r);
    int status = atoi(strchr(r, ' ') ? strchr(r, ' ') + 1 : "0");
    char ctype[64] = "text/html", location[600] = "";
    bool chunked = false;
    for (char *line = strstr(r, "\r\n"); line && line < end; line = strstr(line + 2, "\r\n")) {
        char *h = line + 2;
        char *colon = strchr(h, ':');
        char *eol = strstr(h, "\r\n");
        if (!colon || (eol && colon > eol))
            continue;
        char *v = colon + 1;
        while (*v == ' ')
            v++;
        size_t vlen = eol ? (size_t)(eol - v) : strlen(v);
        if (!strncasecmp(h, "Content-Type:", 13)) {
            memcpy(ctype, v, MIN(vlen, sizeof ctype - 1));
            ctype[MIN(vlen, sizeof ctype - 1)] = 0;
        } else if (!strncasecmp(h, "Location:", 9)) {
            memcpy(location, v, MIN(vlen, sizeof location - 1));
            location[MIN(vlen, sizeof location - 1)] = 0;
        } else if (!strncasecmp(h, "Transfer-Encoding:", 18) && strstr(v, "chunked") && strstr(v, "chunked") < v + vlen) {
            chunked = true;
        }
    }
    if (chunked) {                          /* join the chunks in place */
        char *in = body, *out = body, *lim = body + blen;
        while (in < lim) {
            uint32_t size = hex_value(in);
            char *crlf = strstr(in, "\r\n");
            if (!crlf || !size)
                break;
            in = crlf + 2;
            size = MIN(size, (uint32_t)(lim - in));
            memmove(out, in, size);
            out += size;
            in += size + 2;
        }
        blen = (uint32_t)(out - body);
    }
    if (status >= 300 && status < 400 && location[0] && ie->redirects < MAX_REDIRECTS) {
        char next[600];
        resolve(ie->url, location, next, sizeof next);
        int redirects = ie->redirects + 1;
        bool post = ie->post_body != NULL;
        stop_loading(ie);
        if (post) {
            kfree(ie->post_body);
            ie->post_body = NULL;
        }
        ie->redirects = redirects;
        navigate(w, next, false);
        /* the address that was asked for becomes this one in the history */
        if (ie->nhist)
            strlcpy(ie->history[ie->hpos], ie->url, sizeof ie->history[0]);
        return;
    }
    for (char *c = ctype; *c; c++)
        *c = tolower(*c);
    bool html = strstr(ctype, "html") || strstr(ctype, "xml");
    bool text = !html && strstr(ctype, "text/");
    char *copy = NULL;
    if (html || text) {
        copy = kmalloc(blen + 1);
        if (copy)
            memcpy(copy, body, blen);
    } else {
        finish_download(w, ctype, body, blen);
    }
    stop_loading(ie);
    ie->redirects = 0;
    if (copy) {
        show_html(w, copy, blen, text);
        kfree(copy);
    }
    ie->phase = P_DONE;
    if (status >= 400 && !ie->title[0]) {
        ksnprintf(ie->title, sizeof ie->title, "Error %d", status);
        update_title(w);
    }
    ksnprintf(ie->status, sizeof ie->status, status >= 400 ? "The server said: error %d" : "Done", status);
    if (cipher && status < 400)
        ksnprintf(ie->status, sizeof ie->status, "Done - encrypted (%s), certificate not checked", cipher);
}

static void fail(window_t *w, const char *what)
{
    ie_t *ie = w->data;
    stop_loading(ie);
    ie->redirects = 0;
    char body[600];
    ksnprintf(body, sizeof body, "<p>%s</p><p>What you can try:</p><ul><li>Check the address: <tt>%s</tt></li>"
                                 "<li>Make sure the computer is connected to a network (the network icon at the "
                                 "bottom right of the screen)</li><li><a href=\"%s\">Try again</a></li></ul>",
              what, ie->url, ie->url);
    show_message(w, "Internet Explorer cannot display the webpage", body);
    strlcpy(ie->status, "Error", sizeof ie->status);
}

static void on_dns(void *ctx, const char *name, bool ok, uint32_t ip)
{
    window_t *w = ctx;
    ie_t *ie = w->data;
    ie->dns_waiting = false;
    ie->dns_done = true;
    ie->dns_ok = ok;
    ie->ip = ip;
}

static void start_request(window_t *w)
{
    ie_t *ie = w->data;
    if (ie->secure)
        ie->tls = tls_connect(ie->ip, ie->port, ie->host);
    else
        ie->conn = tcp_connect(ie->ip, ie->port);
    if (!ie->conn && !ie->tls) {
        fail(w, "RibOS could not open a connection.");
        return;
    }
    ie->phase = P_CONNECT;
    ie->last_data = timer_ms();
    ksnprintf(ie->status, sizeof ie->status, "Connecting to %s...", ie->host);
}

static void tick(window_t *w)
{
    ie_t *ie = w->data;
    uint32_t now = timer_ms();
    switch (ie->phase) {
    case P_RESOLVE:
        if (ie->dns_done) {
            if (!ie->dns_ok) {
                char m[200];
                ksnprintf(m, sizeof m, "The name <b>%s</b> could not be found.", ie->host);
                fail(w, m);
                return;
            }
            start_request(w);
        } else if (!ie->dns_waiting) {      /* the resolver was busy: ask again */
            if (dns_resolve(ie->host, on_dns, w))
                ie->dns_waiting = true;
            else if (now - ie->last_data > 10000)
                fail(w, "There is no network connection, or no name server.");
        }
        break;
    case P_CONNECT: {
        int st = c_state(ie);
        if (st == TCP_ERROR) {
            if (ie->tls) {
                char m[300];
                ksnprintf(m, sizeof m, "A secure connection could not be made. %s", tls_error(ie->tls));
                fail(w, m);
            } else {
                fail(w, "The server did not accept the connection.");
            }
            return;
        }
        if (st == TCP_CONNECTING) {
            if (now - ie->last_data > 20000)
                fail(w, "The server did not answer.");
            return;
        }
        char req[1400];
        int n = ksnprintf(req, sizeof req,
                          "%s %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: " USER_AGENT "\r\n"
                          "Accept: text/html, text/plain, */*\r\nAccept-Language: en\r\nConnection: close\r\n",
                          ie->post_body ? "POST" : "GET", ie->path, ie->host);
        if (ie->post_body)
            n += ksnprintf(req + n, sizeof req - n,
                           "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: %u\r\n",
                           (unsigned)strlen(ie->post_body));
        n += ksnprintf(req + n, sizeof req - n, "\r\n");
        c_send(ie, req, n);
        if (ie->post_body)
            c_send(ie, ie->post_body, strlen(ie->post_body));
        ie->phase = P_RECEIVE;
        ie->last_data = now;
        ksnprintf(ie->status, sizeof ie->status, "Waiting for %s...", ie->host);
        break;
    }
    case P_RECEIVE: {
        int avail;
        while ((avail = c_available(ie)) > 0) {
            if (ie->resp_len + avail + 1 > ie->resp_cap) {
                uint32_t cap = MAX(ie->resp_cap * 2, ie->resp_len + avail + 65536);
                if (cap > MAX_PAGE + 65536) {
                    fail(w, "The page is too big for RibOS.");
                    return;
                }
                char *nr = krealloc(ie->resp, cap);
                if (!nr) {
                    fail(w, "There is not enough memory for this page.");
                    return;
                }
                ie->resp = nr;
                ie->resp_cap = cap;
            }
            ie->resp_len += c_recv(ie, ie->resp + ie->resp_len, avail);
            ie->resp[ie->resp_len] = 0;
            ie->last_data = now;
            char size[24];
            format_size(ie->resp_len, size, sizeof size);
            ksnprintf(ie->status, sizeof ie->status, "Opening page %s (%s)...", ie->url, size);
        }
        int st = c_state(ie);
        /* done when the server closes, or when Content-Length bytes are here */
        bool complete = st == TCP_CLOSED;
        if (!complete && ie->resp) {
            char *hend = strstr(ie->resp, "\r\n\r\n");
            if (hend) {
                char *cl = NULL;
                for (char *p = ie->resp; p < hend && !cl; p++)
                    if ((p == ie->resp || p[-1] == '\n') && !strncasecmp(p, "Content-Length:", 15))
                        cl = p + 15;
                if (cl && ie->resp_len - (uint32_t)(hend + 4 - ie->resp) >= (uint32_t)atoi(cl + (*cl == ' ')))
                    complete = true;
                if (!cl && strstr(ie->resp, "chunked") && strstr(ie->resp, "chunked") < hend &&
                    ie->resp_len >= 5 && !memcmp(ie->resp + ie->resp_len - 5, "0\r\n\r\n", 5))
                    complete = true;
            }
        }
        if (complete || (st == TCP_ERROR && ie->resp_len)) {
            response_done(w);
            return;
        }
        if (st == TCP_ERROR) {
            fail(w, "The connection was broken.");
            return;
        }
        if (now - ie->last_data > 30000)
            fail(w, "The server stopped sending the page.");
        break;
    }
    }
    if (ie->phase != P_IDLE && ie->phase != P_DONE)
        wm_invalidate();
}

static void navigate(window_t *w, const char *url_in, bool add_history)
{
    ie_t *ie = w->data;
    char url[600];
    while (*url_in == ' ')
        url_in++;
    strlcpy(url, url_in, sizeof url);
    if (!url[0])
        return;
    /* "example.com" means http://example.com/ */
    if (!strstr(url, "://") && strncasecmp(url, "about:", 6) && strncasecmp(url, "file:", 5)) {
        char tmp[600];
        if (strchr(url, '.') && !strchr(url, ' '))
            ksnprintf(tmp, sizeof tmp, "http://%s", url);
        else {                              /* words: search for them */
            char q[400];
            url_encode(url, q, sizeof q);
            ksnprintf(tmp, sizeof tmp, "http://frogfind.com/?q=%s", q);
        }
        strlcpy(url, tmp, sizeof url);
    }
    bool redirected = ie->redirects > 0;
    stop_loading(ie);
    ie->redirects = redirected ? ie->redirects : 0;
    if (!redirected && ie->post_body && add_history) {
        kfree(ie->post_body);
        ie->post_body = NULL;
    }
    strlcpy(ie->url, url, sizeof ie->url);
    strlcpy(ie->typed, url, sizeof ie->typed);
    ie->caret = strlen(ie->typed);
    ie->address_focus = false;
    if (add_history) {
        if (ie->nhist && ie->hpos < ie->nhist - 1)
            ie->nhist = ie->hpos + 1;       /* forget what was ahead */
        if (ie->nhist == MAX_HIST) {
            memmove(ie->history[0], ie->history[1], sizeof ie->history[0] * (MAX_HIST - 1));
            ie->nhist--;
        }
        strlcpy(ie->history[ie->nhist++], url, sizeof ie->history[0]);
        ie->hpos = ie->nhist - 1;
    }
    if (!strncasecmp(url, "about:", 6)) {
        if (!strcasecmp(url, "about:blank"))
            show_html(w, "", 0, false);
        else
            show_html(w, home_page, sizeof home_page - 1, false);
        strlcpy(ie->status, "Done", sizeof ie->status);
        return;
    }
    if (!strncasecmp(url, "file:", 5)) {     /* a file on C: */
        const char *p = url + 5;
        while (*p == '/')
            p++;
        if (p[0] && p[1] == ':')
            p += 2;
        char path[FS_PATH_MAX];
        fs_normalize(p, path);
        if (fs_is_dir(path)) {
            explorer_open(path);
            show_html(w, home_page, sizeof home_page - 1, false);
            return;
        }
        file_t *f = fs_find(path);
        if (!f || f->dir) {
            show_message(w, "The file could not be found", "<p>Check the file name and try again.</p>");
            return;
        }
        const char *dot = strrchr(path, '.');
        bool html = dot && (!strcasecmp(dot, ".html") || !strcasecmp(dot, ".htm"));
        show_html(w, (const char *)f->data, f->size, !html);
        strlcpy(ie->status, "Done", sizeof ie->status);
        return;
    }
    char scheme[16];
    if (!split_url(url, scheme, ie->host, &ie->port, ie->path)) {
        show_message(w, "That is not a web address", "<p>Type an address like <tt>http://example.com</tt>.</p>");
        return;
    }
    ie->secure = !strcmp(scheme, "https");
    if (strcmp(scheme, "http") && !ie->secure) {
        show_message(w, "Internet Explorer cannot open this address",
                     "<p>Only http:// addresses (and about:home) can be opened.</p>");
        return;
    }
    if (!net_if || !net_if->ip) {
        fail(w, "This computer is not connected to a network.");
        return;
    }
    ie->last_data = timer_ms();
    ie->dns_done = false;
    if (ip_parse(ie->host, &ie->ip)) {
        start_request(w);
    } else {
        ie->phase = P_RESOLVE;
        ie->dns_waiting = dns_resolve(ie->host, on_dns, w);
        ksnprintf(ie->status, sizeof ie->status, "Finding %s...", ie->host);
    }
    wm_invalidate();
}

/* a form's fields, as name=value&... */
static void submit(window_t *w, int input)
{
    ie_t *ie = w->data;
    if (input < 0 || input >= ie->ninputs)
        return;
    int form = ie->inputs[input].form;
    if (form < 0 || form >= ie->nforms)
        return;
    char *q = kmalloc(4096);
    if (!q)
        return;
    int n = 0;
    q[0] = 0;
    for (int i = 0; i < ie->ninputs; i++) {
        input_t *in = &ie->inputs[i];
        if (in->form != form || !in->name[0])
            continue;
        if ((in->type == IN_CHECK || in->type == IN_RADIO) && !in->checked)
            continue;
        if (in->type == IN_SUBMIT && i != input)
            continue;
        char name[160], value[800];
        url_encode(in->name, name, sizeof name);
        url_encode(in->type == IN_CHECK && !in->value[0] ? "on" : in->value, value, sizeof value);
        n += ksnprintf(q + n, 4096 - n, "%s%s=%s", n ? "&" : "", name, value);
    }
    form_t *f = &ie->forms[form];
    if (f->post) {
        navigate(w, f->action, true);
        kfree(ie->post_body);
        ie->post_body = q;                  /* sent once the connection is open */
        return;
    }
    char url[1200];
    char base[600];
    strlcpy(base, f->action, sizeof base);
    char *hash = strchr(base, '?');
    if (hash)
        *hash = 0;
    ksnprintf(url, sizeof url, "%s?%s", base, q);
    kfree(q);
    navigate(w, url, true);
}

/* ---- drawing ---------------------------------------------------------------------- */

static void round_button(int x, int y, int r, bool enabled, bool back)
{
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++)
            if (i * i + j * j <= r * r) {
                int t = (j + r) * 256 / (2 * r);
                uint32_t c = enabled ? color_mix(0x5DA8F0, 0x0D4BA8, t) : color_mix(0xE8ECF2, 0xB8C2D0, t);
                gfx_pixel(x + i, y + j, c);
            }
    gfx_circle(x, y, r, enabled ? 0x1A3E78 : 0x9AA6B6);
    gfx_round_alpha(x - r + 3, y - r + 2, 2 * r - 6, r - 1, r - 4, COL_WHITE, 90);
    uint32_t a = COL_WHITE;
    int d = back ? -1 : 1;
    for (int k = 0; k < 6; k++)
        gfx_vline(x - d * 2 + d * k - (back ? 0 : 0), y - 5 + k, 11 - 2 * k, a);
    gfx_fill(back ? x : x - 6, y - 2, 6, 5, a);
}

static void paint(window_t *w)
{
    ie_t *ie = w->data;
    int cw = w->cw, ch = w->ch;
    /* the toolbar: back and forward, the address bar, refresh and stop */
    gfx_gradient(0, 0, cw, TOOLBAR_H, 0xEAF2FB, 0xCFDEEF);
    gfx_hline(0, TOOLBAR_H - 1, cw, 0x8DA2BD);
    round_button(18, 18, 13, ie->hpos > 0, true);
    round_button(46, 18, 11, ie->hpos < ie->nhist - 1, false);
    int ax = 64, aw = cw - ax - 64;
    gfx_fill(ax, 7, aw, 22, COL_WHITE);
    gfx_rect(ax, 7, aw, 22, ie->address_focus ? 0x3C7FB1 : 0x8DA2BD);
    icon_draw_small(ICON_IE, ax + 4, 10);
    gfx_set_view(w->cx + ax + 24, w->cy + 10, aw - 28, 18);
    if (ie->address_focus && ie->select_all) {
        gfx_fill(0, 0, gfx_text_width(ie->typed) + 2, 17, 0x3399FF);
        gfx_text(1, 1, ie->typed, COL_WHITE, COL_NONE);
    } else if (ie->address_focus) {
        int tw = gfx_text_width_n(ie->typed, ie->caret);
        int off = MAX(0, tw - (aw - 36));
        gfx_text(-off, 1, ie->typed, COL_BLACK, COL_NONE);
        gfx_vline(tw - off, 1, 15, COL_BLACK);
    } else {
        gfx_text_ellipsis(0, 1, aw - 30, ie->url, false, COL_BLACK);
    }
    gfx_reset_view();
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    bool loading = ie->phase != P_IDLE && ie->phase != P_DONE;
    int bx = cw - 58;
    ui_tool_button(bx, 7, 24, 22, ICON_NONE, false, false);
    gfx_circle(bx + 12, 18, 6, 0x2A8A2A);           /* refresh: a green arrow round */
    gfx_fill(bx + 12, 11, 5, 4, 0xEAF2FB);
    gfx_fill(bx + 15, 10, 3, 4, 0x2A8A2A);
    ui_tool_button(bx + 28, 7, 24, 22, ICON_NONE, false, false);
    uint32_t xc = loading ? 0xD03020 : 0xA8B0BC;    /* stop: a red X */
    gfx_thick_line(bx + 34, 13, bx + 45, 24, 2, xc);
    gfx_thick_line(bx + 45, 13, bx + 34, 24, 2, xc);

    /* the page */
    int top = TOOLBAR_H, view_h = ch - TOOLBAR_H - STATUS_H, view_w = cw - SCROLLBAR_W;
    gfx_set_view(w->cx, w->cy + top, view_w, view_h);
    gfx_fill(0, 0, view_w, view_h, ie->page_bg);
    for (int i = 0; i < ie->nitems; i++) {
        item_t *it = &ie->items[i];
        int y = it->y - ie->scroll;
        if (y + it->h < 0 || y > view_h)
            continue;
        const char *t = it->text >= 0 && ie->arena ? ie->arena + it->text : "";
        bool hover = it->link >= 0 && it->link == ie->hover_link;
        uint32_t color = hover ? 0xE04020 : it->color;
        switch (it->kind) {
        case K_TEXT: {
            char buf[512];
            int n = MIN(it->len, 511);
            memcpy(buf, t, n);
            buf[n] = 0;
            switch (it->font) {
            case F_BOLD: gfx_text_bold(it->x, y, buf, color); break;
            case F_MONO: gfx_mono(it->x, y, buf, color, COL_NONE); break;
            case F_H1: gfx_text_font(&font_huge, it->x, y, buf, color); break;
            case F_H2: gfx_text_font(&font_large_bold, it->x, y, buf, color); break;
            case F_H3: gfx_text_font(&font_title, it->x, y, buf, color); break;
            default: gfx_text(it->x, y, buf, color, COL_NONE); break;
            }
            if (it->underline)
                gfx_hline(it->x, y + it->h - 2, it->w, color);
            /* a space between linked words on a line looks like part of the link */
            if (it->link >= 0 && i + 1 < ie->nitems && ie->items[i + 1].link == it->link &&
                ie->items[i + 1].y == it->y && ie->items[i + 1].x > it->x + it->w)
                gfx_hline(it->x + it->w, y + it->h - 2, ie->items[i + 1].x - it->x - it->w, color);
            break;
        }
        case K_HR:
            gfx_hline(it->x, y + 4, it->w, 0xA0A0A0);
            gfx_hline(it->x, y + 5, it->w, 0xE8E8E8);
            break;
        case K_BULLET:
            gfx_fill_circle(it->x + 3, y + 9, 2, it->color);
            break;
        case K_IMAGE:
            gfx_rect(it->x, y, it->w, it->h, 0xC0C0C0);
            gfx_text(it->x + 3, y + 1, t, it->link >= 0 ? 0x0033CC : 0x707070, COL_NONE);
            break;
        case K_INPUT: {
            input_t *in = it->input >= 0 && it->input < ie->ninputs ? &ie->inputs[it->input] : NULL;
            if (!in)
                break;
            bool focused = it->input == ie->focus_input;
            if (in->type == IN_SUBMIT) {
                ui_button(it->x, y, it->w, it->h, in->value, false, focused);
            } else if (in->type == IN_CHECK || in->type == IN_RADIO) {
                gfx_fill(it->x, y + 1, 13, 13, COL_WHITE);
                gfx_rect(it->x, y + 1, 13, 13, 0x707070);
                if (in->checked)
                    gfx_fill(it->x + 3, y + 4, 7, 7, 0x2050A0);
            } else {
                gfx_fill(it->x, y, it->w, it->h, COL_WHITE);
                gfx_rect(it->x, y, it->w, it->h, focused ? 0x3C7FB1 : 0xABADB3);
                char shown[256];
                strlcpy(shown, in->value, sizeof shown);
                if (in->type == IN_PASSWORD)
                    for (char *c = shown; *c; c++)
                        *c = '*';
                gfx_set_view(w->cx + it->x + 3, w->cy + top + y + 3, it->w - 6, it->h - 6);
                int tw = gfx_text_width(shown), off = MAX(0, tw - (it->w - 10));
                gfx_text(-off, 0, shown, COL_BLACK, COL_NONE);
                if (focused)
                    gfx_vline(tw - off, 0, 15, COL_BLACK);
                gfx_set_view(w->cx, w->cy + top, view_w, view_h);
            }
            break;
        }
        }
    }
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    ui_scrollbar(view_w, top, view_h, MAX(ie->doc_h, 1), view_h, ie->scroll);

    /* the status bar */
    int sy = ch - STATUS_H;
    gfx_gradient(0, sy, cw, STATUS_H, 0xF4F7FB, 0xDCE4EE);
    gfx_hline(0, sy, cw, 0xA0AEC0);
    const char *st = ie->hover_link >= 0 && ie->hover_link < ie->nlinks ? ie->links[ie->hover_link] : ie->status;
    gfx_set_view(w->cx + 6, w->cy + sy + 3, cw - 150, 16);
    gfx_text(0, 0, st, 0x202020, COL_NONE);
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    icon_draw_small(ICON_NETHOOD, cw - 140, sy + 3);
    gfx_text(cw - 120, sy + 3, "Internet", 0x202020, COL_NONE);
    if (loading) {                          /* a moving bar while it loads */
        int px = cw - 60, pw = 50;
        gfx_rect(px, sy + 5, pw, 12, 0x8DA2BD);
        int pos = (int)(timer_ms() / 40) % (pw + 20) - 20;
        gfx_set_view(w->cx + px + 1, w->cy + sy + 6, pw - 2, 10);
        gfx_gradient(pos, 0, 18, 10, 0x7FD07F, 0x2E9A2E);
        gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    }
}

/* ---- input ------------------------------------------------------------------------- */

static int view_h(window_t *w) { return w->ch - TOOLBAR_H - STATUS_H; }

static void scroll_to(window_t *w, int y)
{
    ie_t *ie = w->data;
    ie->scroll = CLAMP(y, 0, MAX(ie->doc_h - view_h(w), 0));
    wm_invalidate();
}

static int item_at(ie_t *ie, int x, int y)
{
    for (int i = 0; i < ie->nitems; i++) {
        item_t *it = &ie->items[i];
        if (x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h)
            return i;
    }
    return -1;
}

static void go_history(window_t *w, int delta)
{
    ie_t *ie = w->data;
    int p = ie->hpos + delta;
    if (p < 0 || p >= ie->nhist)
        return;
    ie->hpos = p;
    char url[600];
    strlcpy(url, ie->history[p], sizeof url);
    navigate(w, url, false);
}

static void edit_text(char *s, size_t cap, int *caret, int key)
{
    int len = strlen(s);
    if (key == KEY_BACKSPACE) {
        if (*caret > 0) {
            memmove(s + *caret - 1, s + *caret, len - *caret + 1);
            (*caret)--;
        }
    } else if (key == KEY_DELETE) {
        if (*caret < len)
            memmove(s + *caret, s + *caret + 1, len - *caret);
    } else if (key == KEY_LEFT) {
        if (*caret > 0) (*caret)--;
    } else if (key == KEY_RIGHT) {
        if (*caret < len) (*caret)++;
    } else if (key == KEY_HOME) {
        *caret = 0;
    } else if (key == KEY_END) {
        *caret = len;
    } else if (key >= 32 && key < 127 && len + 1 < (int)cap) {
        memmove(s + *caret + 1, s + *caret, len - *caret + 1);
        s[(*caret)++] = (char)key;
    }
}

static void key(window_t *w, int k, int mods)
{
    ie_t *ie = w->data;
    if ((mods & MOD_CTRL) && (k == 'l' || k == 'L' || k == 'o' || k == 'O')) {
        ie->address_focus = true;
        ie->select_all = true;
        ie->focus_input = -1;
        ie->caret = strlen(ie->typed);
        wm_invalidate();
        return;
    }
    if (ie->address_focus) {
        if (k == KEY_ENTER) {
            char url[600];
            strlcpy(url, ie->typed, sizeof url);
            navigate(w, url, true);
        } else if (k == KEY_ESC) {
            ie->address_focus = false;
            strlcpy(ie->typed, ie->url, sizeof ie->typed);
        } else {
            if (ie->select_all && ((k >= 32 && k < 127) || k == KEY_BACKSPACE || k == KEY_DELETE)) {
                ie->typed[0] = 0;           /* typing replaces the whole address */
                ie->caret = 0;
                if (k == KEY_BACKSPACE || k == KEY_DELETE)
                    k = 0;
            }
            ie->select_all = false;
            edit_text(ie->typed, sizeof ie->typed, &ie->caret, k);
        }
        wm_invalidate();
        return;
    }
    if (ie->focus_input >= 0 && ie->focus_input < ie->ninputs) {
        input_t *in = &ie->inputs[ie->focus_input];
        if (in->type == IN_TEXT || in->type == IN_PASSWORD || in->type == IN_TEXTAREA) {
            if (k == KEY_ENTER) {
                submit(w, ie->focus_input);
                return;
            }
            if (k == KEY_TAB) {
                for (int i = ie->focus_input + 1; i < ie->ninputs; i++)
                    if (ie->inputs[i].type == IN_TEXT || ie->inputs[i].type == IN_PASSWORD) {
                        ie->focus_input = i;
                        break;
                    }
                wm_invalidate();
                return;
            }
            int caret = strlen(in->value);
            if (k != KEY_LEFT && k != KEY_RIGHT && k != KEY_HOME && k != KEY_END)
                edit_text(in->value, sizeof in->value, &caret, k);
            wm_invalidate();
            return;
        }
        if (k == KEY_ENTER || k == ' ') {
            submit(w, ie->focus_input);
            return;
        }
    }
    int vh = view_h(w);
    switch (k) {
    case KEY_UP: scroll_to(w, ie->scroll - 40); break;
    case KEY_DOWN: scroll_to(w, ie->scroll + 40); break;
    case KEY_PGUP: scroll_to(w, ie->scroll - vh + 30); break;
    case KEY_PGDN: case ' ': scroll_to(w, ie->scroll + vh - 30); break;
    case KEY_HOME: scroll_to(w, 0); break;
    case KEY_END: scroll_to(w, ie->doc_h); break;
    case KEY_BACKSPACE: go_history(w, -1); break;
    case KEY_LEFT: if (mods & MOD_ALT) go_history(w, -1); break;
    case KEY_RIGHT: if (mods & MOD_ALT) go_history(w, 1); break;
    case KEY_F5: navigate(w, ie->url, false); break;
    case KEY_ESC: stop_loading(ie); strlcpy(ie->status, "Stopped", sizeof ie->status); wm_invalidate(); break;
    }
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    ie_t *ie = w->data;
    int top = TOOLBAR_H, vw = w->cw - SCROLLBAR_W;
    if (ev == EV_MOVE) {
        int link = -1;
        if (y >= top && y < top + view_h(w) && x < vw) {
            int i = item_at(ie, x, y - top + ie->scroll);
            if (i >= 0)
                link = ie->items[i].link;
        }
        if (link != ie->hover_link) {
            ie->hover_link = link;
            wm_invalidate();
        }
        if (buttons & MOUSE_LEFT) {         /* dragging the scroll bar */
            if (x >= vw && y >= top && y < top + view_h(w))
                scroll_to(w, (y - top) * ie->doc_h / MAX(view_h(w), 1) - view_h(w) / 2);
        }
        return;
    }
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    if (y < top) {
        if (x < 32) go_history(w, -1);
        else if (x < 60) go_history(w, 1);
        else if (x >= w->cw - 58 && x < w->cw - 30) navigate(w, ie->url, false);
        else if (x >= w->cw - 30) { stop_loading(ie); strlcpy(ie->status, "Stopped", sizeof ie->status); }
        else {
            ie->select_all = !ie->address_focus;      /* the first click selects it all */
            ie->address_focus = true;
            ie->focus_input = -1;
            ie->caret = strlen(ie->typed);
        }
        wm_invalidate();
        return;
    }
    ie->address_focus = false;
    if (x >= vw && y < top + view_h(w)) {
        int pos = ui_scrollbar_click(x, y, vw, top, view_h(w), MAX(ie->doc_h, 1), view_h(w), ie->scroll);
        if (pos >= 0)
            scroll_to(w, pos);
        return;
    }
    if (y >= top + view_h(w))
        return;
    int i = item_at(ie, x, y - top + ie->scroll);
    ie->focus_input = -1;
    if (i >= 0) {
        item_t *it = &ie->items[i];
        if (it->kind == K_INPUT && it->input >= 0 && it->input < ie->ninputs) {
            input_t *in = &ie->inputs[it->input];
            ie->focus_input = it->input;
            if (in->type == IN_SUBMIT) {
                submit(w, it->input);
                return;
            }
            if (in->type == IN_CHECK)
                in->checked = !in->checked;
            if (in->type == IN_RADIO) {
                for (int k = 0; k < ie->ninputs; k++)
                    if (ie->inputs[k].type == IN_RADIO && !strcmp(ie->inputs[k].name, in->name))
                        ie->inputs[k].checked = false;
                in->checked = true;
            }
        } else if (it->link >= 0 && it->link < ie->nlinks) {
            char url[600];
            strlcpy(url, ie->links[it->link], sizeof url);
            if (!strncasecmp(url, "javascript:", 11) || !strncasecmp(url, "mailto:", 7)) {
                strlcpy(ie->status, "Internet Explorer for RibOS cannot follow that kind of link.", sizeof ie->status);
            } else {
                navigate(w, url, true);
                return;
            }
        }
    }
    wm_invalidate();
}

static void save_as_done(void *ctx, bool ok, const char *path)
{
    window_t *w = ctx;
    ie_t *ie = w->data;
    if (ok && path && ie->source) {
        fs_write(path, ie->source, ie->source_len);
        files_changed();
    }
}

static void command(window_t *w, int cmd)
{
    ie_t *ie = w->data;
    if (cmd >= CMD_FAV && cmd < CMD_FAV + (int)ARRAY_SIZE(fav_urls)) {
        navigate(w, fav_urls[cmd - CMD_FAV], true);
        return;
    }
    switch (cmd) {
    case CMD_HOME: navigate(w, HOME_URL, true); break;
    case CMD_BACK: go_history(w, -1); break;
    case CMD_FORWARD: go_history(w, 1); break;
    case CMD_RELOAD: navigate(w, ie->url, false); break;
    case CMD_STOP: stop_loading(ie); break;
    case CMD_ADDRESS:
        ie->address_focus = true;
        ie->select_all = true;
        ie->caret = strlen(ie->typed);
        wm_invalidate();
        break;
    case CMD_SOURCE:
        if (ie->source) {
            fs_mkdir("Temp");
            fs_write("Temp/Page source.txt", ie->source, ie->source_len);
            app_run("NOTEPAD.EXE", "Temp/Page source.txt");
        }
        break;
    case CMD_SAVE: {
        char name[64];
        ksnprintf(name, sizeof name, "%s.html", ie->title[0] ? "Saved page" : "page");
        wm_file_dialog(true, "Save Webpage", "Documents", name, save_as_done, w);
        break;
    }
    case CMD_EXIT: wm_close(w); break;
    case CMD_ABOUT:
        wm_message_icon("About Internet Explorer",
                        "Internet Explorer for RibOS 10\n\nA web browser written from scratch for RibOS: HTTP over "
                        "RibOS's own TCP/IP, TLS 1.3 for https (the site's certificate is not checked), and its "
                        "own HTML layout. Pictures are not shown yet.", ICON_IE);
        break;
    }
}

static void on_tick(window_t *w)
{
    ie_t *ie = w->data;
    if (ie->layout_w != w->cw - SCROLLBAR_W && ie->source) {     /* the window was resized */
        int keep = ie->scroll;
        layout(w, w->cw - SCROLLBAR_W);
        ie->scroll = keep;
        scroll_to(w, keep);
    }
    tick(w);
}

static void destroy(window_t *w)
{
    ie_t *ie = w->data;
    stop_loading(ie);
    free_layout(ie);
    kfree(ie->source);
    kfree(ie->post_body);
    kfree(ie);
}

window_t *iexplore_launch(const char *arg)
{
    window_t *w = wm_create("Internet Explorer", ICON_IE);
    if (!w)
        return NULL;
    ie_t *ie = kzalloc(sizeof *ie);
    if (!ie) {
        wm_destroy(w);
        return NULL;
    }
    w->data = ie;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->bg = COL_WHITE;
    w->on_paint = paint;
    w->on_key = key;
    w->on_mouse = mouse;
    w->on_command = command;
    w->on_tick = on_tick;
    w->on_destroy = destroy;
    w->want_moves = true;
    w->min_w = 300;
    w->min_h = 200;
    ie->hover_link = -1;
    ie->focus_input = -1;
    int wx, wy, ww, wh;
    wm_work_area(&wx, &wy, &ww, &wh);
    wm_set_client_size(w, MIN(620, ww - 40), MIN(420, wh - 90));
    navigate(w, arg && arg[0] ? arg : HOME_URL, true);
    return w;
}
