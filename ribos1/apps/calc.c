/* RibOS - Calculator. */
#include "apps.h"

typedef struct {
    char entry[24];
    double acc;
    char op;            /* pending operator or 0 */
    bool fresh;         /* next digit starts a new number */
    bool error;
    int pressed;        /* button index shown pressed, -1 none */
} calc_t;

static const char *const labels[20] = {
    "C", "CE", "<-", "/",
    "7", "8", "9", "*",
    "4", "5", "6", "-",
    "1", "2", "3", "+",
    "+/-", "0", ".", "=",
};

static void format_number(double v, char *buf, int size)
{
    if (v != v || v > 1e15 || v < -1e15) {
        strlcpy(buf, "Error", size);
        return;
    }
    bool neg = v < 0;
    if (neg)
        v = -v;
    long long ip = (long long)v;
    int digits = 1;
    for (long long t = ip; t >= 10; t /= 10)
        digits++;
    int dec = MAX(12 - digits, 0);
    long long scale = 1;
    for (int i = 0; i < dec; i++)
        scale *= 10;
    long long frac = (long long)((v - (double)ip) * (double)scale + 0.5);
    if (frac >= scale) {
        ip++;
        frac -= scale;
    }
    char fbuf[24];
    int n = 0;
    if (frac) {
        ksnprintf(fbuf, sizeof fbuf, "%0*lld", dec, frac);
        n = strlen(fbuf);
        while (n && fbuf[n - 1] == '0')
            fbuf[--n] = 0;
    }
    if (n)
        ksnprintf(buf, size, "%s%lld.%s", neg ? "-" : "", ip, fbuf);
    else
        ksnprintf(buf, size, "%s%lld", (neg && ip) ? "-" : "", ip);
}

static double parse(const char *s)
{
    double v = 0, scale = 1;
    bool neg = false, frac = false;
    if (*s == '-')
        neg = true, s++;
    for (; *s; s++) {
        if (*s == '.') {
            frac = true;
            continue;
        }
        if (!isdigit(*s))
            break;
        if (frac) {
            scale /= 10;
            v += (*s - '0') * scale;
        } else {
            v = v * 10 + (*s - '0');
        }
    }
    return neg ? -v : v;
}

static void apply(calc_t *c)
{
    double cur = parse(c->entry);
    switch (c->op) {
    case '+': c->acc += cur; break;
    case '-': c->acc -= cur; break;
    case '*': c->acc *= cur; break;
    case '/':
        if (cur == 0) {
            c->error = true;
            strlcpy(c->entry, "Cannot divide by zero", sizeof c->entry);
            return;
        }
        c->acc /= cur;
        break;
    default: c->acc = cur;
    }
    format_number(c->acc, c->entry, sizeof c->entry);
    if (!strcmp(c->entry, "Error"))
        c->error = true;
}

static void press(calc_t *c, const char *b)
{
    if (c->error && strcmp(b, "C") && strcmp(b, "CE"))
        return;
    if (isdigit(b[0])) {
        if (c->fresh || !strcmp(c->entry, "0")) {
            c->entry[0] = 0;
            c->fresh = false;
        }
        if (strlen(c->entry) < 15)
            strcat(c->entry, b);
    } else if (!strcmp(b, ".")) {
        if (c->fresh) {
            strlcpy(c->entry, "0", sizeof c->entry);
            c->fresh = false;
        }
        if (!strchr(c->entry, '.'))
            strcat(c->entry, ".");
    } else if (!strcmp(b, "C")) {
        strlcpy(c->entry, "0", sizeof c->entry);
        c->acc = 0;
        c->op = 0;
        c->fresh = true;
        c->error = false;
    } else if (!strcmp(b, "CE")) {
        strlcpy(c->entry, "0", sizeof c->entry);
        c->error = false;
        c->fresh = true;
    } else if (!strcmp(b, "<-")) {
        if (!c->fresh) {
            int n = strlen(c->entry);
            if (n > 1 && !(n == 2 && c->entry[0] == '-'))
                c->entry[n - 1] = 0;
            else
                strlcpy(c->entry, "0", sizeof c->entry);
        }
    } else if (!strcmp(b, "+/-")) {
        if (c->entry[0] == '-')
            memmove(c->entry, c->entry + 1, strlen(c->entry));
        else if (strcmp(c->entry, "0") && strlen(c->entry) < sizeof c->entry - 2) {
            memmove(c->entry + 1, c->entry, strlen(c->entry) + 1);
            c->entry[0] = '-';
        }
    } else if (!strcmp(b, "=")) {
        apply(c);
        c->op = 0;
        c->fresh = true;
    } else {                     /* operator */
        if (!c->fresh || !c->op)
            apply(c);
        c->op = b[0];
        c->fresh = true;
    }
}

static void layout(window_t *w, int *gx, int *gy, int *bw, int *bh)
{
    int area_w = MIN(w->cw - 16, 360), area_h = MIN(w->ch - 64, 300);
    *bw = (area_w - 3 * 6) / 4;
    *bh = MAX((area_h - 4 * 6) / 5, 18);
    *gx = (w->cw - (*bw * 4 + 18)) / 2;
    *gy = 56;
}

static void paint(window_t *w)
{
    calc_t *c = w->data;
    gfx_fill(0, 0, w->cw, w->ch, theme.face);
    int gx, gy, bw, bh;
    layout(w, &gx, &gy, &bw, &bh);
    int dw = bw * 4 + 18;
    gfx_fill(gx, 10, dw, 34, COL_WHITE);
    gfx_rect(gx, 10, dw, 34, COL_BLACK);
    gfx_rect(gx + 2, 12, dw - 4, 30, COL_BLACK);
    int tw = gfx_text_width(c->entry);
    gfx_text(gx + dw - 10 - tw, 19, c->entry, COL_BLACK, COL_NONE);
    if (c->op) {
        char op[2] = { c->op, 0 };
        gfx_text(gx + 8, 19, op, COL_DARKGRAY, COL_NONE);
    }
    for (int i = 0; i < 20; i++) {
        int x = gx + (i % 4) * (bw + 6), y = gy + (i / 4) * (bh + 6);
        ui_button(x, y, bw, bh, labels[i], c->pressed == i, !strcmp(labels[i], "="));
    }
}

static int button_at(window_t *w, int x, int y)
{
    int gx, gy, bw, bh;
    layout(w, &gx, &gy, &bw, &bh);
    for (int i = 0; i < 20; i++)
        if (ui_hit(x, y, gx + (i % 4) * (bw + 6), gy + (i / 4) * (bh + 6), bw, bh))
            return i;
    return -1;
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    calc_t *c = w->data;
    if (ev == EV_DOWN || ev == EV_DBLCLICK) {
        c->pressed = button_at(w, x, y);
    } else if (ev == EV_UP) {
        if (c->pressed >= 0 && button_at(w, x, y) == c->pressed)
            press(c, labels[c->pressed]);
        c->pressed = -1;
    }
}

static void key(window_t *w, int k, int mods)
{
    calc_t *c = w->data;
    char s[2] = { (char)k, 0 };
    if (isdigit(k) || k == '.' || k == '+' || k == '-' || k == '*' || k == '/')
        press(c, s);
    else if (k == KEY_ENTER || k == '=')
        press(c, "=");
    else if (k == KEY_BACKSPACE)
        press(c, "<-");
    else if (k == KEY_ESC)
        press(c, "C");
    else if (k == KEY_DELETE)
        press(c, "CE");
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *calc_launch(const char *arg)
{
    window_t *w = wm_create("Calculator", ICON_CALC);
    if (!w)
        return NULL;
    calc_t *c = kzalloc(sizeof *c);
    strlcpy(c->entry, "0", sizeof c->entry);
    c->fresh = true;
    c->pressed = -1;
    w->data = c;
    w->bg = theme.face;
    w->resizable = false;
    w->no_maximize = true;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_destroy = destroy;
    wm_set_client_size(w, 280, 330);
    wm_move(w, scr_w - 330, 60);
    return w;
}
