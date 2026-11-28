/* RibOS - WordPad: a word processor. Text can be bold, underlined, in three
 * sizes and eight colours, and paragraphs can be aligned left, centred or
 * right. Documents are saved as Rich Text (.rtf), which other word
 * processors open too, or as plain text.
 *
 * Every character carries its own style (attr). A paragraph's alignment is
 * the one on its first character. Lines are worked out from the text when
 * it changes or the window's width does. */
#include "apps.h"
#include "fs.h"

#define TOOL_H   34
#define PAGE_M   24                 /* the grey around the page */
#define TEXT_M   20                 /* the page's own margin */
#define MAX_LEN  (128 * 1024)

/* attr bits */
#define A_BOLD   0x001
#define A_UNDER  0x002
#define A_SIZE   0x00C               /* 0 normal, 1 large, 2 heading */
#define A_COLOR  0x070
#define A_ALIGN  0x300               /* 0 left, 1 centre, 2 right */
#define SIZE_OF(a)  (((a) & A_SIZE) >> 2)
#define COLOR_OF(a) (((a) & A_COLOR) >> 4)
#define ALIGN_OF(a) (((a) & A_ALIGN) >> 8)

static const uint32_t palette[8] = { 0x000000, 0xC00000, 0x00803A, 0x1F4E9C, 0xE26B0A, 0x7030A0, 0x7F7F7F, 0x00A0C0 };

enum { CMD_NEW = 1, CMD_OPEN, CMD_SAVE, CMD_SAVEAS, CMD_EXIT, CMD_BOLD, CMD_UNDER, CMD_SIZE0, CMD_SIZE1, CMD_SIZE2,
       CMD_LEFT, CMD_CENTER, CMD_RIGHT, CMD_SELALL, CMD_ABOUT, CMD_DATE, CMD_COLOR = 40 };
static const menu_item_t file_items[] = {
    { "New\tCtrl+N", CMD_NEW }, { "Open...\tCtrl+O", CMD_OPEN }, { "Save\tCtrl+S", CMD_SAVE },
    { "Save As...", CMD_SAVEAS }, { "-", 0 }, { "Exit", CMD_EXIT },
};
static const menu_item_t edit_items[] = { { "Select All\tCtrl+A", CMD_SELALL }, { "Date and Time", CMD_DATE } };
static const menu_item_t colour_items[] = {
    { "Black", CMD_COLOR + 0 }, { "Red", CMD_COLOR + 1 }, { "Green", CMD_COLOR + 2 }, { "Blue", CMD_COLOR + 3 },
    { "Orange", CMD_COLOR + 4 }, { "Purple", CMD_COLOR + 5 }, { "Grey", CMD_COLOR + 6 }, { "Teal", CMD_COLOR + 7 },
};
static const menu_t colour_menu = MENU("", colour_items);
static const menu_item_t format_items[] = {
    { "Bold\tCtrl+B", CMD_BOLD }, { "Underline\tCtrl+U", CMD_UNDER }, { "-", 0 },
    { "Normal Text", CMD_SIZE0, NULL, ICON_NONE, MI_RADIO }, { "Large Text", CMD_SIZE1, NULL, ICON_NONE, MI_RADIO },
    { "Heading", CMD_SIZE2, NULL, ICON_NONE, MI_RADIO }, { "-", 0 }, { "Text Colour", 0, &colour_menu }, { "-", 0 },
    { "Align Left", CMD_LEFT, NULL, ICON_NONE, MI_RADIO }, { "Centre", CMD_CENTER, NULL, ICON_NONE, MI_RADIO },
    { "Align Right", CMD_RIGHT, NULL, ICON_NONE, MI_RADIO },
};
static const menu_item_t help_items[] = { { "About WordPad", CMD_ABOUT } };
static const menu_t menus[] = { MENU("File", file_items), MENU("Edit", edit_items), MENU("Format", format_items),
                                MENU("Help", help_items) };

typedef struct { int start, end, y, h, x0; } line_t;

typedef struct {
    char *text;
    uint16_t *attr;
    int len, cap;
    int caret, anchor;
    uint16_t typing;                /* the style new text gets */
    int scroll;
    char filename[FS_PATH_MAX];
    bool modified;
    line_t *lines;
    int nlines, cap_lines, layout_w, doc_h;
    bool dirty;
} wp_t;

/* ---- characters and their sizes --------------------------------------------------------- */

static const big_font_t *big_of(uint16_t a)
{
    switch (SIZE_OF(a)) {
    case 1: return (a & A_BOLD) ? &font_large_bold : &font_large;
    case 2: return &font_huge;
    default: return NULL;
    }
}

static int char_h(uint16_t a)
{
    const big_font_t *f = big_of(a);
    return f ? f->height : FONT_H;
}

static int char_w(char c, uint16_t a)
{
    const big_font_t *f = big_of(a);
    unsigned char ch = (unsigned char)c;
    if (ch < 32 || ch > 126)
        ch = ch == '\t' ? ' ' : '?';
    if (f)
        return f->glyphs[ch - 32].adv * (c == '\t' ? 4 : 1);
    char s[2] = { (char)ch, 0 };
    return ((a & A_BOLD) ? gfx_bold_width(s) : gfx_text_width(s)) * (c == '\t' ? 4 : 1);
}

static void draw_char(int x, int y, char c, uint16_t a, uint32_t color)
{
    if (c == '\t' || c == '\n')
        return;
    char s[2] = { c, 0 };
    if ((unsigned char)c < 32 || (unsigned char)c > 126)
        s[0] = '?';
    const big_font_t *f = big_of(a);
    if (f)
        gfx_text_font(f, x, y, s, color);
    else if (a & A_BOLD)
        gfx_text_bold(x, y, s, color);
    else
        gfx_text(x, y, s, color, COL_NONE);
}

/* ---- the text ---------------------------------------------------------------------------- */

static bool grow(wp_t *p, int need)
{
    if (need <= p->cap)
        return true;
    if (need > MAX_LEN)
        return false;
    int cap = MAX(need, p->cap * 2);
    char *t = krealloc(p->text, cap + 1);
    if (!t)
        return false;
    p->text = t;
    uint16_t *a = krealloc(p->attr, (cap + 1) * 2);
    if (!a)
        return false;
    p->attr = a;
    p->cap = cap;
    return true;
}

static int para_start(wp_t *p, int pos)
{
    while (pos > 0 && p->text[pos - 1] != '\n')
        pos--;
    return pos;
}

static void insert(wp_t *p, const char *s, int n, uint16_t a)
{
    if (!grow(p, p->len + n))
        return;
    memmove(p->text + p->caret + n, p->text + p->caret, p->len - p->caret);
    memmove(p->attr + p->caret + n, p->attr + p->caret, (p->len - p->caret) * 2);
    /* new text keeps its paragraph's alignment */
    int ps = para_start(p, p->caret);
    uint16_t align = ps < p->len ? (p->attr[ps] & A_ALIGN) : (a & A_ALIGN);
    for (int i = 0; i < n; i++) {
        p->text[p->caret + i] = s[i];
        p->attr[p->caret + i] = (a & ~A_ALIGN) | align;
    }
    p->len += n;
    p->caret += n;
    p->anchor = p->caret;
    p->modified = p->dirty = true;
}

static void sel(wp_t *p, int *a, int *b)
{
    *a = MIN(p->caret, p->anchor);
    *b = MAX(p->caret, p->anchor);
}

static void delete_range(wp_t *p, int a, int b)
{
    if (b <= a)
        return;
    memmove(p->text + a, p->text + b, p->len - b);
    memmove(p->attr + a, p->attr + b, (p->len - b) * 2);
    p->len -= b - a;
    p->caret = p->anchor = a;
    p->modified = p->dirty = true;
}

/* change the selection's style (or what will be typed next) */
static void apply(wp_t *p, uint16_t mask, uint16_t value, bool toggle)
{
    int a, b;
    sel(p, &a, &b);
    if (toggle) {                           /* on unless all of it has it */
        bool all = true;
        for (int i = a; i < b; i++)
            all &= (p->attr[i] & mask) == mask;
        if (a == b)
            all = (p->typing & mask) == mask;
        value = all ? 0 : mask;
    }
    if (mask == A_ALIGN) {                  /* whole paragraphs */
        a = para_start(p, a);
        while (b < p->len && p->text[b] != '\n')
            b++;
        if (b < p->len)
            b++;
    }
    for (int i = a; i < b; i++)
        p->attr[i] = (p->attr[i] & ~mask) | value;
    p->typing = (p->typing & ~mask) | value;
    if (a != b || mask == A_ALIGN)
        p->modified = p->dirty = true;
}

/* ---- lines ------------------------------------------------------------------------------ */

static void layout(wp_t *p, int width)
{
    p->nlines = 0;
    p->layout_w = width;
    int y = 0, pos = 0;
    for (;;) {
        if (p->nlines >= p->cap_lines) {
            int cap = MAX(p->cap_lines * 2, 64);
            line_t *l = krealloc(p->lines, cap * sizeof(line_t));
            if (!l)
                return;
            p->lines = l;
            p->cap_lines = cap;
        }
        /* fit as many words as the width allows */
        int x = 0, end = pos, last_space = -1, h = char_h(pos < p->len ? p->attr[pos] : p->typing);
        while (end < p->len && p->text[end] != '\n') {
            int cw = char_w(p->text[end], p->attr[end]);
            if (x + cw > width && end > pos)
                break;
            if (p->text[end] == ' ')
                last_space = end;
            x += cw;
            end++;
        }
        if (end < p->len && p->text[end] != '\n' && last_space >= pos)
            end = last_space + 1;
        int lw = 0;
        for (int i = pos; i < end; i++) {
            h = MAX(h, char_h(p->attr[i]));
            if (!(i == end - 1 && p->text[i] == ' '))
                lw += char_w(p->text[i], p->attr[i]);
        }
        int ps = para_start(p, pos);
        int align = ps < p->len ? ALIGN_OF(p->attr[ps]) : ALIGN_OF(p->typing);
        line_t *l = &p->lines[p->nlines++];
        l->start = pos;
        l->end = end;
        l->y = y;
        l->h = h + 2;
        l->x0 = align == 1 ? (width - lw) / 2 : align == 2 ? width - lw : 0;
        y += l->h;
        if (end >= p->len)
            break;
        pos = p->text[end] == '\n' ? end + 1 : end;
        if (p->text[end] == '\n' && pos == p->len) {        /* the empty line after a final newline */
            if (p->nlines < p->cap_lines) {
                line_t *e = &p->lines[p->nlines++];
                *e = (line_t){ pos, pos, y, FONT_H + 2, 0 };
                y += FONT_H + 2;
            }
            break;
        }
    }
    p->doc_h = y;
    p->dirty = false;
}

static int page_x(window_t *w) { return PAGE_M; }
static int page_w(window_t *w) { return MAX(w->cw - 2 * PAGE_M - SCROLLBAR_W, 120); }
static int text_w(window_t *w) { return page_w(w) - 2 * TEXT_M; }
static int view_h(window_t *w) { return w->ch - TOOL_H; }

static void relayout(window_t *w)
{
    wp_t *p = w->data;
    if (p->dirty || p->layout_w != text_w(w))
        layout(p, text_w(w));
}

static int line_of(wp_t *p, int pos)
{
    for (int i = 0; i < p->nlines; i++)
        if (pos >= p->lines[i].start && (pos < p->lines[i].end || i == p->nlines - 1 ||
                                         (pos == p->lines[i].end && p->lines[i + 1].start > pos)))
            return i;
    return MAX(p->nlines - 1, 0);
}

static int x_of(wp_t *p, int line, int pos)
{
    line_t *l = &p->lines[line];
    int x = l->x0;
    for (int i = l->start; i < pos && i < l->end; i++)
        x += char_w(p->text[i], p->attr[i]);
    return x;
}

static int pos_at(wp_t *p, int line, int x)
{
    line_t *l = &p->lines[CLAMP(line, 0, p->nlines - 1)];
    int cx = l->x0;
    for (int i = l->start; i < l->end; i++) {
        int cw = char_w(p->text[i], p->attr[i]);
        if (x < cx + cw / 2)
            return i;
        cx += cw;
    }
    int e = l->end;
    if (e > l->start && e <= p->len && e < p->len && p->text[e - 1] == ' ' && line + 1 < p->nlines &&
        p->lines[line + 1].start == e)
        e--;
    return e;
}

static void keep_caret_visible(window_t *w)
{
    wp_t *p = w->data;
    relayout(w);
    if (!p->nlines)
        return;
    line_t *l = &p->lines[line_of(p, p->caret)];
    int vh = view_h(w) - 2 * TEXT_M;
    if (l->y < p->scroll)
        p->scroll = l->y;
    if (l->y + l->h > p->scroll + vh)
        p->scroll = l->y + l->h - vh;
    p->scroll = MAX(p->scroll, 0);
}

/* ---- drawing ------------------------------------------------------------------------------ */

static void tool(int x, const char *label, bool on, bool bold, bool underline)
{
    int w = MAX(gfx_text_width(label) + 14, 24);
    if (on) {
        gfx_fill(x, 5, w, 24, 0xFCE4B0);
        gfx_rect(x, 5, w, 24, 0xE3A33B);
    }
    if (bold)
        gfx_text_bold(x + 7, 9, label, COL_BLACK);
    else
        gfx_text(x + 7, 9, label, COL_BLACK, COL_NONE);
    if (underline)
        gfx_hline(x + 6, 24, w - 12, COL_BLACK);
}

static uint16_t style_here(wp_t *p)
{
    int a, b;
    sel(p, &a, &b);
    if (a != b)
        return p->attr[a];
    return p->typing;
}

static const char *const tools_labels[] = { "Open", "Save", "|", "B", "U", "|", "Normal", "Large", "Heading", "|",
                                            "Colour", "|", "Left", "Centre", "Right" };

static int tool_x(int i)
{
    int x = 6;
    for (int k = 0; k < i; k++)
        x += !strcmp(tools_labels[k], "|") ? 8 : MAX(gfx_text_width(tools_labels[k]) + 14, 24) + 2;
    return x;
}

static void paint(window_t *w)
{
    wp_t *p = w->data;
    relayout(w);
    uint16_t st = style_here(p);
    /* the toolbar */
    gfx_gradient(0, 0, w->cw, TOOL_H, 0xF7FAFE, 0xDCE7F4);
    gfx_hline(0, TOOL_H - 1, w->cw, 0xA9B8CC);
    for (int i = 0; i < (int)ARRAY_SIZE(tools_labels); i++) {
        int x = tool_x(i);
        const char *l = tools_labels[i];
        if (!strcmp(l, "|")) {
            gfx_vline(x + 3, 7, 20, 0xA9B8CC);
            continue;
        }
        bool on = (i == 3 && (st & A_BOLD)) || (i == 4 && (st & A_UNDER)) || (i >= 6 && i <= 8 && SIZE_OF(st) == i - 6) ||
                  (i >= 12 && ALIGN_OF(st) == i - 12);
        if (i == 10) {
            tool(x, l, false, false, false);
            gfx_fill(x + 6, 24, gfx_text_width(l) + 2, 3, palette[COLOR_OF(st)]);
            continue;
        }
        tool(x, l, on, i == 3, i == 4);
    }
    /* the page */
    int vh = view_h(w), px = page_x(w), pw = page_w(w);
    gfx_fill(0, TOOL_H, w->cw - SCROLLBAR_W, vh, 0xC6D1DF);
    gfx_set_view(w->cx, w->cy + TOOL_H, w->cw - SCROLLBAR_W, vh);
    gfx_fill(px, 8 - MIN(p->scroll, 8), pw, MAX(p->doc_h + 2 * TEXT_M, vh), COL_WHITE);
    gfx_rect(px - 1, 7 - MIN(p->scroll, 8), pw + 2, MAX(p->doc_h + 2 * TEXT_M, vh) + 2, 0x9AA8BA);
    int a, b;
    sel(p, &a, &b);
    bool focused = wm_focused() == w;
    for (int li = 0; li < p->nlines; li++) {
        line_t *l = &p->lines[li];
        int y = TEXT_M + l->y - p->scroll;
        if (y + l->h < 0 || y > vh)
            continue;
        int x = px + TEXT_M + l->x0;
        for (int i = l->start; i < l->end; i++) {
            char c = p->text[i];
            uint16_t at = p->attr[i];
            int cw = char_w(c, at), chh = char_h(at);
            int cy = y + l->h - 2 - chh;
            if (i >= a && i < b)
                gfx_fill(x, y, cw, l->h, focused ? 0x3399FF : 0xD0D8E4);
            uint32_t col = (i >= a && i < b && focused) ? COL_WHITE : palette[COLOR_OF(at)];
            draw_char(x, cy, c, at, col);
            if ((at & A_UNDER) && c != '\n')
                gfx_hline(x, cy + chh - 2, cw, col);
            x += cw;
        }
    }
    if (focused && a == b && p->nlines) {
        int li = line_of(p, p->caret);
        line_t *l = &p->lines[li];
        int cx = px + TEXT_M + x_of(p, li, p->caret), cy = TEXT_M + l->y - p->scroll;
        gfx_vline(cx, cy + 1, l->h - 2, COL_BLACK);
    }
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    ui_scrollbar(w->cw - SCROLLBAR_W, TOOL_H, vh, MAX(p->doc_h + 2 * TEXT_M + 16, 1), vh, p->scroll);
}

/* ---- files: Rich Text ----------------------------------------------------------------------- */

static int rtf_size(int s) { return s == 2 ? 48 : s == 1 ? 32 : 22; }     /* half-points */

static char *to_rtf(wp_t *p, int *out_len)
{
    int cap = p->len * 4 + 1024, n = 0;
    char *o = kmalloc(cap);
    if (!o)
        return NULL;
    n += ksnprintf(o + n, cap - n, "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fswiss DejaVu Sans;}}\n{\\colortbl ;");
    for (int i = 0; i < 8; i++)
        n += ksnprintf(o + n, cap - n, "\\red%u\\green%u\\blue%u;", (unsigned)(palette[i] >> 16),
                       (unsigned)((palette[i] >> 8) & 255), (unsigned)(palette[i] & 255));
    n += ksnprintf(o + n, cap - n, "}\n\\viewkind4\\uc1\\pard\\f0\\fs22 ");
    uint16_t cur = 0;
    bool para_begin = true;
    for (int i = 0; i < p->len && n < cap - 64; i++) {
        uint16_t a = p->attr[i];
        if (para_begin) {
            int al = ALIGN_OF(a);
            n += ksnprintf(o + n, cap - n, "\\pard%s ", al == 1 ? "\\qc" : al == 2 ? "\\qr" : "");
            para_begin = false;
        }
        if ((a ^ cur) & A_BOLD) n += ksnprintf(o + n, cap - n, (a & A_BOLD) ? "\\b " : "\\b0 ");
        if ((a ^ cur) & A_UNDER) n += ksnprintf(o + n, cap - n, (a & A_UNDER) ? "\\ul " : "\\ulnone ");
        if ((a ^ cur) & A_SIZE) n += ksnprintf(o + n, cap - n, "\\fs%d ", rtf_size(SIZE_OF(a)));
        if ((a ^ cur) & A_COLOR) n += ksnprintf(o + n, cap - n, "\\cf%d ", COLOR_OF(a) + 1);
        cur = a;
        char c = p->text[i];
        if (c == '\n') {
            n += ksnprintf(o + n, cap - n, "\\par\n");
            para_begin = true;
        } else if (c == '\\' || c == '{' || c == '}') {
            o[n++] = '\\';
            o[n++] = c;
        } else if (c == '\t') {
            n += ksnprintf(o + n, cap - n, "\\tab ");
        } else {
            o[n++] = c;
        }
    }
    n += ksnprintf(o + n, cap - n, "\\par\n}\n");
    *out_len = n;
    return o;
}

/* Rich Text, as much of it as WordPad has: bold, underline, sizes, colours, alignment */
static void from_rtf(wp_t *p, const char *s, int n)
{
    p->len = p->caret = p->anchor = 0;
    uint16_t a = 0, saved[32];
    int depth = 0, skip_depth = -1;
    uint32_t table[16] = { 0 };
    int ncolours = 0;
    bool in_colours = false;
    for (int i = 0; i < n;) {
        char c = s[i];
        if (c == '{') {
            if (depth < 32)
                saved[depth] = a;
            depth++;
            i++;
            /* groups RibOS does not show: fonts, styles, document information, "\*" ones */
            if (skip_depth < 0 && i < n && s[i] == '\\') {
                const char *w = s + i + 1;
                if (!strncmp(w, "fonttbl", 7) || !strncmp(w, "stylesheet", 10) || !strncmp(w, "info", 4) ||
                    *w == '*' || !strncmp(w, "pict", 4) || !strncmp(w, "header", 6) || !strncmp(w, "footer", 6))
                    skip_depth = depth;
                if (!strncmp(w, "colortbl", 8)) {
                    in_colours = true;
                    skip_depth = depth;
                }
            }
            continue;
        }
        if (c == '}') {
            if (depth == skip_depth) {
                skip_depth = -1;
                in_colours = false;
            }
            depth--;
            if (depth >= 0 && depth < 32)
                a = saved[depth];
            i++;
            continue;
        }
        if (c == '\\' && i + 1 < n) {
            char d = s[i + 1];
            if (d == '\\' || d == '{' || d == '}') {
                if (skip_depth < 0) {
                    p->caret = p->len;
                    insert(p, &d, 1, a);
                }
                i += 2;
                continue;
            }
            if (d == '\'') {                    /* \'hh: a character by number */
                i += 4;
                if (skip_depth < 0) {
                    p->caret = p->len;
                    insert(p, "?", 1, a);
                }
                continue;
            }
            int j = i + 1;
            char word[24];
            int k = 0;
            while (j < n && isalpha((unsigned char)s[j]) && k < 23)
                word[k++] = s[j++];
            word[k] = 0;
            bool has_num = false;
            int num = 0, sign = 1;
            if (j < n && s[j] == '-')
                sign = -1, j++;
            while (j < n && isdigit((unsigned char)s[j]))
                num = num * 10 + (s[j++] - '0'), has_num = true;
            num *= sign;
            if (j < n && s[j] == ' ')
                j++;
            i = j;
            if (in_colours) {
                if (!strcmp(word, "red")) table[ncolours] = (table[ncolours] & 0x00FFFF) | (uint32_t)(num & 255) << 16;
                else if (!strcmp(word, "green")) table[ncolours] = (table[ncolours] & 0xFF00FF) | (uint32_t)(num & 255) << 8;
                else if (!strcmp(word, "blue")) table[ncolours] = (table[ncolours] & 0xFFFF00) | (uint32_t)(num & 255);
                continue;
            }
            if (skip_depth >= 0)
                continue;
            if (!strcmp(word, "b")) a = (has_num && !num) ? a & ~A_BOLD : a | A_BOLD;
            else if (!strcmp(word, "b0")) a &= ~A_BOLD;
            else if (!strcmp(word, "ul")) a = (has_num && !num) ? a & ~A_UNDER : a | A_UNDER;
            else if (!strcmp(word, "ulnone")) a &= ~A_UNDER;
            else if (!strcmp(word, "fs")) a = (a & ~A_SIZE) | ((num >= 40 ? 2 : num >= 28 ? 1 : 0) << 2);
            else if (!strcmp(word, "cf")) {
                uint32_t col = num > 0 && num <= ncolours ? table[num - 1 + 1 > 15 ? 15 : num] : 0;
                if (num > 0 && num < 16)
                    col = table[num];
                int best = 0, bd = 1 << 30;
                for (int q = 0; q < 8; q++) {
                    int dr = (int)((col >> 16) & 255) - (int)((palette[q] >> 16) & 255);
                    int dg = (int)((col >> 8) & 255) - (int)((palette[q] >> 8) & 255);
                    int db = (int)(col & 255) - (int)(palette[q] & 255);
                    int dd = dr * dr + dg * dg + db * db;
                    if (dd < bd)
                        bd = dd, best = q;
                }
                a = (a & ~A_COLOR) | (best << 4);
            }
            else if (!strcmp(word, "pard")) a &= ~A_ALIGN;
            else if (!strcmp(word, "qc")) a = (a & ~A_ALIGN) | (1 << 8);
            else if (!strcmp(word, "qr")) a = (a & ~A_ALIGN) | (2 << 8);
            else if (!strcmp(word, "ql")) a &= ~A_ALIGN;
            else if (!strcmp(word, "par") || !strcmp(word, "line")) {
                p->caret = p->len;
                insert(p, "\n", 1, a);
            } else if (!strcmp(word, "tab")) {
                p->caret = p->len;
                insert(p, "\t", 1, a);
            } else if (!strcmp(word, "plain")) {
                a &= A_ALIGN;
            }
            continue;
        }
        if (in_colours && c == ';') {
            if (ncolours < 15)
                ncolours++;
            i++;
            continue;
        }
        i++;
        if (skip_depth >= 0 || c == '\r' || c == '\n')
            continue;
        p->caret = p->len;
        /* a paragraph's alignment goes on its first character */
        insert(p, &c, 1, a);
        int ps = para_start(p, p->len - 1);
        p->attr[p->len - 1] = (p->attr[p->len - 1] & ~A_ALIGN) | (a & A_ALIGN);
        if (ps == p->len - 1)
            p->attr[ps] = (p->attr[ps] & ~A_ALIGN) | (a & A_ALIGN);
    }
    while (p->len && p->text[p->len - 1] == '\n')     /* the closing \par */
        p->len--;
    p->caret = p->anchor = 0;
    p->modified = false;
    p->dirty = true;
}

static void update_title(window_t *w)
{
    wp_t *p = w->data;
    char t[96];
    ksnprintf(t, sizeof t, "%s%s - WordPad", p->filename[0] ? fs_basename(p->filename) : "Document",
              p->modified ? " *" : "");
    wm_set_title(w, t);
}

static void open_file(window_t *w, const char *path)
{
    wp_t *p = w->data;
    file_t *f = fs_find(path);
    if (!f || f->dir)
        return;
    const char *s = (const char *)f->data;
    if (f->size > 5 && !strncmp(s, "{\\rtf", 5)) {
        from_rtf(p, s, f->size);
    } else {
        p->len = p->caret = p->anchor = 0;
        for (uint32_t i = 0; i < f->size; i++)
            if (s[i] != '\r') {
                p->caret = p->len;
                insert(p, s + i, 1, 0);
            }
        p->caret = p->anchor = 0;
        p->modified = false;
    }
    strlcpy(p->filename, f->name, sizeof p->filename);
    p->scroll = 0;
    p->dirty = true;
    shell_note_document(path);
    update_title(w);
}

static void save_to(window_t *w, const char *path)
{
    wp_t *p = w->data;
    const char *dot = strrchr(fs_basename(path), '.');
    bool text = dot && !strcasecmp(dot, ".txt");
    char full[FS_PATH_MAX];
    strlcpy(full, path, sizeof full);
    if (!dot)
        strlcat(full, ".rtf", sizeof full);
    bool ok;
    if (text) {
        ok = fs_write(full, p->text, p->len) != NULL;
    } else {
        int n;
        char *r = to_rtf(p, &n);
        ok = r && fs_write(full, r, n);
        kfree(r);
    }
    if (!ok) {
        wm_message_icon("WordPad", "The document could not be saved.", ICON_ERROR);
        return;
    }
    strlcpy(p->filename, full, sizeof p->filename);
    p->modified = false;
    files_changed();
    update_title(w);
}

static void save_as_done(void *ctx, bool ok, const char *path)
{
    if (ok && path && path[0])
        save_to(ctx, path);
}

static void open_done(void *ctx, bool ok, const char *path)
{
    if (ok && path && path[0])
        open_file(ctx, path);
    wm_invalidate();
}

/* ---- commands and keys ------------------------------------------------------------------------ */

static void command(window_t *w, int cmd)
{
    wp_t *p = w->data;
    if (cmd >= CMD_COLOR && cmd < CMD_COLOR + 8) {
        apply(p, A_COLOR, (uint16_t)((cmd - CMD_COLOR) << 4), false);
    } else switch (cmd) {
    case CMD_NEW:
        p->len = p->caret = p->anchor = p->scroll = 0;
        p->filename[0] = 0;
        p->modified = false;
        p->dirty = true;
        p->typing = 0;
        break;
    case CMD_OPEN: wm_file_dialog(false, "Open", "Documents", "", open_done, w); break;
    case CMD_SAVE:
        if (p->filename[0])
            save_to(w, p->filename);
        else
            wm_file_dialog(true, "Save As", "Documents", "Document.rtf", save_as_done, w);
        break;
    case CMD_SAVEAS: wm_file_dialog(true, "Save As", "Documents", p->filename[0] ? fs_basename(p->filename) : "Document.rtf", save_as_done, w); break;
    case CMD_EXIT: wm_close(w); break;
    case CMD_BOLD: apply(p, A_BOLD, 0, true); break;
    case CMD_UNDER: apply(p, A_UNDER, 0, true); break;
    case CMD_SIZE0: case CMD_SIZE1: case CMD_SIZE2: apply(p, A_SIZE, (uint16_t)((cmd - CMD_SIZE0) << 2), false); break;
    case CMD_LEFT: case CMD_CENTER: case CMD_RIGHT: apply(p, A_ALIGN, (uint16_t)((cmd - CMD_LEFT) << 8), false); break;
    case CMD_SELALL: p->anchor = 0; p->caret = p->len; break;
    case CMD_DATE: {
        rtc_time_t t;
        local_time(&t);
        char buf[48];
        int n = ksnprintf(buf, sizeof buf, "%s %d %s %d", rtc_day_names[t.weekday % 7], t.day, rtc_month_names[(t.month + 11) % 12], t.year);
        int a, b;
        sel(p, &a, &b);
        delete_range(p, a, b);
        insert(p, buf, n, p->typing);
        break;
    }
    case CMD_ABOUT:
        wm_message_icon("About WordPad", "WordPad for RibOS 10\n\nBold, underlined, large and coloured text, aligned "
                                         "paragraphs, and Rich Text (.rtf) files.", ICON_WORDPAD);
        break;
    }
    p->dirty = true;
    update_title(w);
    keep_caret_visible(w);
    wm_invalidate();
}

static int menu_flags(window_t *w, int cmd)
{
    wp_t *p = w->data;
    uint16_t st = style_here(p);
    if (cmd == CMD_BOLD) return (st & A_BOLD) ? MI_CHECKED : 0;
    if (cmd == CMD_UNDER) return (st & A_UNDER) ? MI_CHECKED : 0;
    if (cmd >= CMD_SIZE0 && cmd <= CMD_SIZE2) return SIZE_OF(st) == cmd - CMD_SIZE0 ? MI_CHECKED : 0;
    if (cmd >= CMD_LEFT && cmd <= CMD_RIGHT) return ALIGN_OF(st) == cmd - CMD_LEFT ? MI_CHECKED : 0;
    return 0;
}

static void key(window_t *w, int k, int mods)
{
    wp_t *p = w->data;
    relayout(w);
    bool shift = mods & MOD_SHIFT;
    if (mods & MOD_CTRL) {
        switch (k) {
        case 'b': case 'B': command(w, CMD_BOLD); return;
        case 'u': case 'U': command(w, CMD_UNDER); return;
        case 's': case 'S': command(w, CMD_SAVE); return;
        case 'o': case 'O': command(w, CMD_OPEN); return;
        case 'n': case 'N': command(w, CMD_NEW); return;
        case 'a': case 'A': command(w, CMD_SELALL); return;
        case 'e': case 'E': command(w, CMD_CENTER); return;
        case 'l': case 'L': command(w, CMD_LEFT); return;
        case 'r': case 'R': command(w, CMD_RIGHT); return;
        }
        return;
    }
    int a, b;
    sel(p, &a, &b);
    int li = line_of(p, p->caret);
    switch (k) {
    case KEY_LEFT: p->caret = a != b && !shift ? a : MAX(p->caret - 1, 0); break;
    case KEY_RIGHT: p->caret = a != b && !shift ? b : MIN(p->caret + 1, p->len); break;
    case KEY_UP: case KEY_DOWN: {
        int nl = k == KEY_UP ? li - 1 : li + 1;
        if (nl >= 0 && nl < p->nlines)
            p->caret = pos_at(p, nl, x_of(p, li, p->caret));
        else
            p->caret = k == KEY_UP ? 0 : p->len;
        break;
    }
    case KEY_HOME: p->caret = p->lines[li].start; break;
    case KEY_END: p->caret = pos_at(p, li, 1 << 20); break;
    case KEY_PGUP: case KEY_PGDN: {
        int target = p->lines[li].y + (k == KEY_PGUP ? -1 : 1) * (view_h(w) - 40), nl = li;
        while (nl > 0 && p->lines[nl].y > target) nl--;
        while (nl < p->nlines - 1 && p->lines[nl].y < target) nl++;
        p->caret = pos_at(p, nl, x_of(p, li, p->caret));
        break;
    }
    case KEY_BACKSPACE:
        if (a != b)
            delete_range(p, a, b);
        else if (p->caret > 0)
            delete_range(p, p->caret - 1, p->caret);
        break;
    case KEY_DELETE:
        if (a != b)
            delete_range(p, a, b);
        else if (p->caret < p->len)
            delete_range(p, p->caret, p->caret + 1);
        break;
    default:
        if (k == KEY_ENTER || k == KEY_TAB || (k >= 32 && k < 127)) {
            char c = k == KEY_ENTER ? '\n' : k == KEY_TAB ? '\t' : (char)k;
            delete_range(p, a, b);
            insert(p, &c, 1, p->typing);
            if (c == '\n')                  /* a new paragraph keeps the alignment */
                p->attr[p->caret - 1] = (p->attr[p->caret - 1] & ~A_ALIGN) | (p->typing & A_ALIGN);
            break;
        }
        return;
    }
    if (k != KEY_BACKSPACE && k != KEY_DELETE && k != KEY_ENTER && k != KEY_TAB && !(k >= 32 && k < 127)) {
        if (!shift)
            p->anchor = p->caret;
        /* moving into text picks up its style */
        if (p->caret > 0 && p->caret <= p->len)
            p->typing = (p->attr[p->caret - 1] & ~A_ALIGN) | (p->typing & A_ALIGN);
    }
    update_title(w);
    keep_caret_visible(w);
    wm_invalidate();
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    wp_t *p = w->data;
    relayout(w);
    if (y < TOOL_H) {
        if (ev != EV_DOWN)
            return;
        static const int cmds[] = { CMD_OPEN, CMD_SAVE, 0, CMD_BOLD, CMD_UNDER, 0, CMD_SIZE0, CMD_SIZE1, CMD_SIZE2, 0,
                                    -1, 0, CMD_LEFT, CMD_CENTER, CMD_RIGHT };
        for (int i = 0; i < (int)ARRAY_SIZE(tools_labels); i++) {
            int tx = tool_x(i), tw = MAX(gfx_text_width(tools_labels[i]) + 14, 24);
            if (cmds[i] && x >= tx && x < tx + tw) {
                if (cmds[i] == -1)
                    wm_popup_menu(w, &colour_menu, w->cx + tx, w->cy + TOOL_H);
                else
                    command(w, cmds[i]);
                return;
            }
        }
        return;
    }
    if (x >= w->cw - SCROLLBAR_W) {
        if (ev == EV_DOWN) {
            int pos = ui_scrollbar_click(x, y, w->cw - SCROLLBAR_W, TOOL_H, view_h(w), MAX(p->doc_h + 2 * TEXT_M + 16, 1),
                                         view_h(w), p->scroll);
            if (pos >= 0)
                p->scroll = pos;
            wm_invalidate();
        }
        return;
    }
    if (!p->nlines)
        return;
    int dy = y - TOOL_H - TEXT_M + p->scroll, li = 0;
    while (li < p->nlines - 1 && dy >= p->lines[li].y + p->lines[li].h)
        li++;
    int pos = pos_at(p, li, x - page_x(w) - TEXT_M);
    if (ev == EV_DOWN) {
        p->caret = p->anchor = pos;
        if (pos > 0)
            p->typing = (p->attr[pos - 1] & ~A_ALIGN) | (p->typing & A_ALIGN);
    } else if (ev == EV_DBLCLICK) {         /* a word */
        int s = pos, e = pos;
        while (s > 0 && isalnum((unsigned char)p->text[s - 1])) s--;
        while (e < p->len && isalnum((unsigned char)p->text[e])) e++;
        p->anchor = s;
        p->caret = e;
    } else if (ev == EV_MOVE && (buttons & MOUSE_LEFT)) {
        p->caret = pos;
    } else {
        return;
    }
    wm_invalidate();
}

static void destroy(window_t *w)
{
    wp_t *p = w->data;
    kfree(p->text);
    kfree(p->attr);
    kfree(p->lines);
    kfree(p);
}

window_t *wordpad_launch(const char *arg)
{
    window_t *w = wm_create("Document - WordPad", ICON_WORDPAD);
    if (!w)
        return NULL;
    wp_t *p = kzalloc(sizeof *p);
    if (!p || !grow(p, 1024)) {
        wm_destroy(w);
        return NULL;
    }
    w->data = p;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->on_paint = paint;
    w->on_key = key;
    w->on_mouse = mouse;
    w->on_command = command;
    w->on_menu_flags = menu_flags;
    w->on_destroy = destroy;
    w->min_w = 320;
    w->min_h = 200;
    p->dirty = true;
    int wx, wy, ww, wh;
    wm_work_area(&wx, &wy, &ww, &wh);
    wm_set_client_size(w, MIN(690, ww - 30), MIN(420, wh - 80));
    if (arg && arg[0] && fs_find(arg))
        open_file(w, arg);
    update_title(w);
    return w;
}
