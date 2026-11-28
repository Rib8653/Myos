/* RibOS - gdi32.dll: drawing for Windows programs. A device context (HDC)
 * draws into a 32-bit picture: a window's (user32.dll makes those with
 * RibCreateDC) or a bitmap selected into a memory DC. Text uses RibOS's own
 * fonts (DejaVu Sans at a few sizes), so any font a program asks for comes
 * out in the nearest of those. */
#include "w32.h"
#include "shim/gui.h"

#define MAGIC 0x47444930u
enum { O_DC = 1, O_BITMAP, O_BRUSH, O_PEN, O_FONT, O_REGION };

typedef struct { uint32_t magic; int type; BOOL stock; } obj_t;
typedef struct { obj_t o; int w, h; uint32_t *bits; BOOL own, bottom_up; } bmp_t;
typedef struct { obj_t o; uint32_t color; BOOL null; } brush_t;
typedef struct { obj_t o; uint32_t color; int width; BOOL null; } pen_t;
typedef struct { obj_t o; LOGFONTA lf; } font_t;
typedef struct { obj_t o; RECT r; } rgn_t;

typedef struct {
    bmp_t *bmp;
    int ox, oy;                     /* drawing origin, in the bitmap */
    int cx0, cy0, cx1, cy1;         /* clip, in the bitmap */
    pen_t *pen;
    brush_t *brush;
    font_t *font;
    uint32_t text, bk, dc_brush, dc_pen;
    int bkmode;
    UINT align;
    int curx, cury;
} dcstate_t;

typedef struct {
    obj_t o;
    dcstate_t s;
    bmp_t own;                      /* a window DC's picture */
    bmp_t *mem_default;             /* a memory DC's 1x1 bitmap */
    int base_cx0, base_cy0, base_cx1, base_cy1, base_ox, base_oy;
    dcstate_t saved[8];
    int nsaved;
} dc_t;

static inline uint32_t rgb(COLORREF c) { return ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF); }
static inline COLORREF cref(uint32_t c) { return ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF); }

static void *alloc(size_t n) { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n); }
static void release(void *p) { HeapFree(GetProcessHeap(), 0, p); }

/* ---- stock objects -------------------------------------------------------------- */

static brush_t stock_brushes[] = {
    { { MAGIC, O_BRUSH, 1 }, 0xFFFFFF, 0 }, { { MAGIC, O_BRUSH, 1 }, 0xC0C0C0, 0 }, { { MAGIC, O_BRUSH, 1 }, 0x808080, 0 },
    { { MAGIC, O_BRUSH, 1 }, 0x404040, 0 }, { { MAGIC, O_BRUSH, 1 }, 0x000000, 0 }, { { MAGIC, O_BRUSH, 1 }, 0, 1 },
};
static pen_t stock_pens[] = {
    { { MAGIC, O_PEN, 1 }, 0xFFFFFF, 1, 0 }, { { MAGIC, O_PEN, 1 }, 0x000000, 1, 0 }, { { MAGIC, O_PEN, 1 }, 0, 1, 1 },
};
static font_t stock_font = { { MAGIC, O_FONT, 1 }, { -12, 0, 0, 0, 400 } };
static font_t system_font = { { MAGIC, O_FONT, 1 }, { 16, 0, 0, 0, 700 } };
static brush_t dc_brush_obj = { { MAGIC, O_BRUSH, 1 }, 0xFFFFFF, 0 };
static pen_t dc_pen_obj = { { MAGIC, O_PEN, 1 }, 0, 1, 0 };

EXPORT HGDIOBJ WINAPI GetStockObject(int i)
{
    if (i >= 0 && i <= 5) return &stock_brushes[i];
    if (i >= 6 && i <= 8) return &stock_pens[i - 6];
    if (i == SYSTEM_FONT || i == 12 || i == 16) return &system_font;
    if (i >= 10 && i <= 17) return &stock_font;
    if (i == DC_BRUSH) return &dc_brush_obj;
    if (i == DC_PEN) return &dc_pen_obj;
    return NULL;
}

static obj_t *obj(HGDIOBJ h, int type)
{
    obj_t *o = h;
    if ((uintptr_t)o < 0x10000 || ((uintptr_t)o & 3))
        return NULL;                        /* (HBRUSH)(COLOR_x + 1), stock numbers ... */
    return o->magic == MAGIC && (o->type == type || !type) ? o : NULL;
}

static dc_t *DC(HDC h) { return (dc_t *)obj(h, O_DC); }

/* ---- making DCs ----------------------------------------------------------------- */

static void defaults(dcstate_t *s)
{
    s->pen = &stock_pens[1];
    s->brush = &stock_brushes[0];
    s->font = &stock_font;
    s->text = 0;
    s->bk = 0xFFFFFF;
    s->bkmode = OPAQUE;
    s->dc_brush = 0xFFFFFF;
    s->dc_pen = 0;
}

static void clip_to_bitmap(dc_t *d)
{
    bmp_t *b = d->s.bmp;
    d->s.cx0 = d->base_cx0 > 0 ? d->base_cx0 : 0;
    d->s.cy0 = d->base_cy0 > 0 ? d->base_cy0 : 0;
    d->s.cx1 = d->base_cx1 < b->w ? d->base_cx1 : b->w;
    d->s.cy1 = d->base_cy1 < b->h ? d->base_cy1 : b->h;
}

/* user32.dll: a DC that draws into a window's picture, at (ox, oy), clipped */
EXPORT HDC WINAPI RibCreateDC(uint32_t *bits, int w, int h, int ox, int oy, const RECT *clip)
{
    dc_t *d = alloc(sizeof *d);
    if (!d)
        return NULL;
    d->o = (obj_t){ MAGIC, O_DC, 0 };
    d->own = (bmp_t){ { MAGIC, O_BITMAP, 1 }, w, h, bits, FALSE, FALSE };
    d->s.bmp = &d->own;
    d->s.ox = d->base_ox = ox;
    d->s.oy = d->base_oy = oy;
    d->base_cx0 = clip->left;
    d->base_cy0 = clip->top;
    d->base_cx1 = clip->right;
    d->base_cy1 = clip->bottom;
    defaults(&d->s);
    clip_to_bitmap(d);
    return (HDC)d;
}

/* user32.dll: the window's picture moved (a new size) */
EXPORT void WINAPI RibRetargetDC(HDC h, uint32_t *bits, int w, int hgt, int ox, int oy, const RECT *clip)
{
    dc_t *d = DC(h);
    if (!d)
        return;
    d->own.bits = bits;
    d->own.w = w;
    d->own.h = hgt;
    d->s.ox = d->base_ox = ox;
    d->s.oy = d->base_oy = oy;
    d->base_cx0 = clip->left;
    d->base_cy0 = clip->top;
    d->base_cx1 = clip->right;
    d->base_cy1 = clip->bottom;
    clip_to_bitmap(d);
}

EXPORT HDC WINAPI CreateCompatibleDC(HDC h)
{
    dc_t *d = alloc(sizeof *d);
    bmp_t *b = alloc(sizeof *b + 4);
    if (!d || !b) {
        release(d);
        release(b);
        return NULL;
    }
    *b = (bmp_t){ { MAGIC, O_BITMAP, 1 }, 1, 1, (uint32_t *)(b + 1), FALSE, FALSE };
    d->o = (obj_t){ MAGIC, O_DC, 0 };
    d->mem_default = b;
    d->s.bmp = b;
    d->base_cx1 = d->base_cy1 = 1 << 30;
    defaults(&d->s);
    clip_to_bitmap(d);
    return (HDC)d;
}

EXPORT HDC WINAPI CreateDCA(LPCSTR drv, LPCSTR dev, LPCSTR port, const void *mode) { return CreateCompatibleDC(NULL); }
EXPORT HDC WINAPI CreateDCW(LPCWSTR drv, LPCWSTR dev, LPCWSTR port, const void *mode) { return CreateCompatibleDC(NULL); }

EXPORT BOOL WINAPI DeleteDC(HDC h)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    d->o.magic = 0;
    release(d->mem_default);
    release(d);
    return TRUE;
}

/* ---- objects -------------------------------------------------------------------- */

EXPORT HBRUSH WINAPI CreateSolidBrush(COLORREF c)
{
    brush_t *b = alloc(sizeof *b);
    if (b) {
        b->o = (obj_t){ MAGIC, O_BRUSH, 0 };
        b->color = rgb(c);
    }
    return (HBRUSH)b;
}

EXPORT HBRUSH WINAPI CreateBrushIndirect(const LOGBRUSH *lb)
{
    brush_t *b = (brush_t *)CreateSolidBrush(lb->lbColor);
    if (b && lb->lbStyle == 1)
        b->null = TRUE;
    return (HBRUSH)b;
}
EXPORT HBRUSH WINAPI CreateHatchBrush(int style, COLORREF c) { return CreateSolidBrush(c); }
EXPORT HBRUSH WINAPI CreatePatternBrush(HBITMAP b) { return CreateSolidBrush(0x808080); }

EXPORT HPEN WINAPI CreatePen(int style, int width, COLORREF c)
{
    pen_t *p = alloc(sizeof *p);
    if (p) {
        p->o = (obj_t){ MAGIC, O_PEN, 0 };
        p->color = rgb(c);
        p->width = width < 1 ? 1 : width;
        p->null = style == PS_NULL;
    }
    return (HPEN)p;
}
EXPORT HPEN WINAPI CreatePenIndirect(const LOGPEN *lp) { return CreatePen(lp->lopnStyle, lp->lopnWidth.x, lp->lopnColor); }
EXPORT HPEN WINAPI ExtCreatePen(DWORD style, DWORD width, const LOGBRUSH *lb, DWORD n, const DWORD *s)
{
    return CreatePen(style & 0xF, width, lb ? lb->lbColor : 0);
}

EXPORT HFONT WINAPI CreateFontIndirectA(const LOGFONTA *lf)
{
    font_t *f = alloc(sizeof *f);
    if (f) {
        f->o = (obj_t){ MAGIC, O_FONT, 0 };
        f->lf = *lf;
    }
    return (HFONT)f;
}

EXPORT HFONT WINAPI CreateFontIndirectW(const LOGFONTW *lf)
{
    LOGFONTA a;
    w_memcpy(&a, lf, offsetof(LOGFONTA, lfFaceName));
    w_to_utf8(lf->lfFaceName, -1, a.lfFaceName, 32);
    return CreateFontIndirectA(&a);
}

EXPORT HFONT WINAPI CreateFontA(int h, int w, int esc, int orient, int weight, DWORD italic, DWORD underline,
                                DWORD strike, DWORD charset, DWORD outp, DWORD clip, DWORD quality, DWORD pitch,
                                LPCSTR face)
{
    LOGFONTA lf;
    w_memset(&lf, 0, sizeof lf);
    lf.lfHeight = h;
    lf.lfWidth = w;
    lf.lfWeight = weight;
    lf.lfItalic = (BYTE)italic;
    lf.lfUnderline = (BYTE)underline;
    lf.lfStrikeOut = (BYTE)strike;
    if (face)
        w_strncpy0(lf.lfFaceName, face, 32);
    return CreateFontIndirectA(&lf);
}

EXPORT HFONT WINAPI CreateFontW(int h, int w, int esc, int orient, int weight, DWORD italic, DWORD underline,
                                DWORD strike, DWORD charset, DWORD outp, DWORD clip, DWORD quality, DWORD pitch,
                                LPCWSTR face)
{
    char f[32] = "";
    if (face)
        w_to_utf8(face, -1, f, sizeof f);
    return CreateFontA(h, w, esc, orient, weight, italic, underline, strike, charset, outp, clip, quality, pitch, f);
}

static bmp_t *new_bitmap(int w, int h, BOOL zero)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if ((int64_t)w * h > (64 << 20) / 4)
        return NULL;
    bmp_t *b = alloc(sizeof *b);
    if (!b)
        return NULL;
    b->bits = HeapAlloc(GetProcessHeap(), zero ? HEAP_ZERO_MEMORY : 0, (size_t)w * h * 4);
    if (!b->bits) {
        release(b);
        return NULL;
    }
    b->o = (obj_t){ MAGIC, O_BITMAP, 0 };
    b->w = w;
    b->h = h;
    b->own = TRUE;
    return b;
}

EXPORT HBITMAP WINAPI CreateCompatibleBitmap(HDC dc, int w, int h) { return (HBITMAP)new_bitmap(w, h, TRUE); }

static void dib_to_rgb(const BITMAPINFO *bi, const void *bits, int w, int h, uint32_t *out, int stride, int y_from, int y_to);

EXPORT HBITMAP WINAPI CreateBitmap(int w, int h, UINT planes, UINT bpp, const void *bits)
{
    bmp_t *b = new_bitmap(w, h, TRUE);
    if (b && bits) {
        if (bpp == 32) {
            w_memcpy(b->bits, bits, (size_t)w * h * 4);
        } else if (bpp == 1) {                  /* monochrome, rows padded to 16 bits */
            const BYTE *p = bits;
            int row = ((w + 15) / 16) * 2;
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    b->bits[y * w + x] = (p[y * row + x / 8] & (0x80 >> (x & 7))) ? 0xFFFFFF : 0;
        }
    }
    return (HBITMAP)b;
}

EXPORT HBITMAP WINAPI CreateDIBSection(HDC dc, const BITMAPINFO *bi, UINT usage, void **bits, HANDLE sec, DWORD off)
{
    int w = bi->bmiHeader.biWidth, h = bi->bmiHeader.biHeight;
    BOOL up = h > 0;
    if (h < 0)
        h = -h;
    if (bi->bmiHeader.biBitCount != 32) {
        /* only 32-bit pictures can be drawn into directly */
        if (bits)
            *bits = NULL;
        return NULL;
    }
    bmp_t *b = new_bitmap(w, h, TRUE);
    if (!b)
        return NULL;
    b->bottom_up = up;
    if (bits)
        *bits = b->bits;
    return (HBITMAP)b;
}

EXPORT HBITMAP WINAPI CreateDIBitmap(HDC dc, const BITMAPINFOHEADER *bh, DWORD init, const void *bits,
                                     const BITMAPINFO *bi, UINT usage)
{
    int w = bh->biWidth, h = bh->biHeight < 0 ? -bh->biHeight : bh->biHeight;
    bmp_t *b = new_bitmap(w, h, TRUE);
    if (b && bits && bi && (init & 4))
        dib_to_rgb(bi, bits, w, h, b->bits, w, 0, h);
    return (HBITMAP)b;
}

EXPORT HGDIOBJ WINAPI SelectObject(HDC h, HGDIOBJ o)
{
    dc_t *d = DC(h);
    obj_t *ob = obj(o, 0);
    if (!d || !ob)
        return NULL;
    HGDIOBJ old = NULL;
    switch (ob->type) {
    case O_PEN: old = d->s.pen; d->s.pen = (pen_t *)ob; break;
    case O_BRUSH: old = d->s.brush; d->s.brush = (brush_t *)ob; break;
    case O_FONT: old = d->s.font; d->s.font = (font_t *)ob; break;
    case O_BITMAP:
        if (!d->mem_default)
            return NULL;
        old = d->s.bmp;
        d->s.bmp = (bmp_t *)ob;
        clip_to_bitmap(d);
        break;
    case O_REGION: {
        rgn_t *r = (rgn_t *)ob;
        clip_to_bitmap(d);
        int x0 = r->r.left + d->s.ox, y0 = r->r.top + d->s.oy, x1 = r->r.right + d->s.ox, y1 = r->r.bottom + d->s.oy;
        if (x0 > d->s.cx0) d->s.cx0 = x0;
        if (y0 > d->s.cy0) d->s.cy0 = y0;
        if (x1 < d->s.cx1) d->s.cx1 = x1;
        if (y1 < d->s.cy1) d->s.cy1 = y1;
        return (HGDIOBJ)(intptr_t)2;
    }
    }
    return old;
}

EXPORT HGDIOBJ WINAPI GetCurrentObject(HDC h, UINT type)
{
    dc_t *d = DC(h);
    if (!d)
        return NULL;
    switch (type) {
    case 1: return d->s.pen;
    case 2: return d->s.brush;
    case 6: return d->s.font;
    case 7: return d->s.bmp;
    }
    return NULL;
}

EXPORT BOOL WINAPI DeleteObject(HGDIOBJ h)
{
    obj_t *o = obj(h, 0);
    if (!o || o->stock || o->type == O_DC)
        return o != NULL;
    if (o->type == O_BITMAP && ((bmp_t *)o)->own)
        release(((bmp_t *)o)->bits);
    o->magic = 0;
    release(o);
    return TRUE;
}

EXPORT int WINAPI GetObjectA(HGDIOBJ h, int n, LPVOID out)
{
    obj_t *o = obj(h, 0);
    if (!o)
        return 0;
    switch (o->type) {
    case O_BITMAP: {
        bmp_t *b = (bmp_t *)o;
        BITMAP bm = { 0, b->w, b->h, b->w * 4, 1, 32, b->bits };
        if (out && n >= (int)sizeof bm)
            w_memcpy(out, &bm, sizeof bm);
        return sizeof bm;
    }
    case O_FONT:
        if (out && n >= (int)sizeof(LOGFONTA))
            w_memcpy(out, &((font_t *)o)->lf, sizeof(LOGFONTA));
        return sizeof(LOGFONTA);
    case O_BRUSH: {
        LOGBRUSH lb = { ((brush_t *)o)->null ? 1u : 0u, cref(((brush_t *)o)->color), 0 };
        if (out && n >= (int)sizeof lb)
            w_memcpy(out, &lb, sizeof lb);
        return sizeof lb;
    }
    case O_PEN: {
        LOGPEN lp = { ((pen_t *)o)->null ? 5u : 0u, { ((pen_t *)o)->width, 0 }, cref(((pen_t *)o)->color) };
        if (out && n >= (int)sizeof lp)
            w_memcpy(out, &lp, sizeof lp);
        return sizeof lp;
    }
    }
    return 0;
}
EXPORT int WINAPI GetObjectW(HGDIOBJ h, int n, LPVOID out)
{
    obj_t *o = obj(h, 0);
    if (o && o->type == O_FONT) {
        LOGFONTW lw;
        const LOGFONTA *la = &((font_t *)o)->lf;
        w_memcpy(&lw, la, offsetof(LOGFONTA, lfFaceName));
        w_from_utf8(la->lfFaceName, -1, lw.lfFaceName, 32);
        if (out && n >= (int)sizeof lw)
            w_memcpy(out, &lw, sizeof lw);
        return sizeof lw;
    }
    return GetObjectA(h, n, out);
}
EXPORT DWORD WINAPI GetObjectType(HGDIOBJ h)
{
    obj_t *o = obj(h, 0);
    static const DWORD types[] = { 0, 3, 7, 2, 1, 6, 8 };
    return o ? types[o->type] : 0;
}

EXPORT HRGN WINAPI CreateRectRgn(int l, int t, int r, int b)
{
    rgn_t *g = alloc(sizeof *g);
    if (g) {
        g->o = (obj_t){ MAGIC, O_REGION, 0 };
        g->r = (RECT){ l, t, r, b };
    }
    return (HRGN)g;
}
EXPORT HRGN WINAPI CreateRectRgnIndirect(const RECT *r) { return CreateRectRgn(r->left, r->top, r->right, r->bottom); }
EXPORT int WINAPI SelectClipRgn(HDC h, HRGN r)
{
    dc_t *d = DC(h);
    if (!d)
        return 0;
    if (!r) {
        clip_to_bitmap(d);
        return 2;
    }
    SelectObject(h, r);
    return 2;
}
EXPORT int WINAPI IntersectClipRect(HDC h, int l, int t, int r, int b)
{
    dc_t *d = DC(h);
    if (!d)
        return 0;
    l += d->s.ox, r += d->s.ox, t += d->s.oy, b += d->s.oy;
    if (l > d->s.cx0) d->s.cx0 = l;
    if (t > d->s.cy0) d->s.cy0 = t;
    if (r < d->s.cx1) d->s.cx1 = r;
    if (b < d->s.cy1) d->s.cy1 = b;
    return 2;
}
EXPORT int WINAPI GetClipBox(HDC h, LPRECT r)
{
    dc_t *d = DC(h);
    if (!d)
        return 0;
    *r = (RECT){ d->s.cx0 - d->s.ox, d->s.cy0 - d->s.oy, d->s.cx1 - d->s.ox, d->s.cy1 - d->s.oy };
    return 2;
}

/* ---- the DC's state ----------------------------------------------------------------- */

EXPORT COLORREF WINAPI SetTextColor(HDC h, COLORREF c)
{
    dc_t *d = DC(h);
    if (!d)
        return CLR_INVALID;
    COLORREF old = cref(d->s.text);
    d->s.text = rgb(c);
    return old;
}
EXPORT COLORREF WINAPI GetTextColor(HDC h) { dc_t *d = DC(h); return d ? cref(d->s.text) : CLR_INVALID; }
EXPORT COLORREF WINAPI SetBkColor(HDC h, COLORREF c)
{
    dc_t *d = DC(h);
    if (!d)
        return CLR_INVALID;
    COLORREF old = cref(d->s.bk);
    d->s.bk = rgb(c);
    return old;
}
EXPORT COLORREF WINAPI GetBkColor(HDC h) { dc_t *d = DC(h); return d ? cref(d->s.bk) : CLR_INVALID; }
EXPORT int WINAPI SetBkMode(HDC h, int m)
{
    dc_t *d = DC(h);
    if (!d)
        return 0;
    int old = d->s.bkmode;
    d->s.bkmode = m;
    return old;
}
EXPORT int WINAPI GetBkMode(HDC h) { dc_t *d = DC(h); return d ? d->s.bkmode : 0; }
EXPORT UINT WINAPI SetTextAlign(HDC h, UINT a)
{
    dc_t *d = DC(h);
    if (!d)
        return 0;
    UINT old = d->s.align;
    d->s.align = a;
    return old;
}
EXPORT COLORREF WINAPI SetDCBrushColor(HDC h, COLORREF c)
{
    dc_t *d = DC(h);
    if (!d)
        return CLR_INVALID;
    COLORREF old = cref(d->s.dc_brush);
    d->s.dc_brush = rgb(c);
    return old;
}
EXPORT COLORREF WINAPI SetDCPenColor(HDC h, COLORREF c)
{
    dc_t *d = DC(h);
    if (!d)
        return CLR_INVALID;
    COLORREF old = cref(d->s.dc_pen);
    d->s.dc_pen = rgb(c);
    return old;
}
EXPORT int WINAPI SetROP2(HDC h, int r) { return 13; }
EXPORT int WINAPI SetMapMode(HDC h, int m) { return 1; }
EXPORT int WINAPI SetStretchBltMode(HDC h, int m) { return 1; }
EXPORT int WINAPI SetPolyFillMode(HDC h, int m) { return 1; }
EXPORT int WINAPI SetGraphicsMode(HDC h, int m) { return 1; }

EXPORT BOOL WINAPI SetViewportOrgEx(HDC h, int x, int y, LPPOINT old)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    if (old)
        *old = (POINT){ d->s.ox - d->base_ox, d->s.oy - d->base_oy };
    d->s.ox = d->base_ox + x;
    d->s.oy = d->base_oy + y;
    return TRUE;
}
EXPORT BOOL WINAPI SetWindowOrgEx(HDC h, int x, int y, LPPOINT old) { return SetViewportOrgEx(h, -x, -y, old); }
EXPORT BOOL WINAPI OffsetViewportOrgEx(HDC h, int x, int y, LPPOINT old)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    return SetViewportOrgEx(h, d->s.ox - d->base_ox + x, d->s.oy - d->base_oy + y, old);
}
EXPORT BOOL WINAPI GetCurrentPositionEx(HDC h, LPPOINT p)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    *p = (POINT){ d->s.curx, d->s.cury };
    return TRUE;
}

EXPORT int WINAPI SaveDC(HDC h)
{
    dc_t *d = DC(h);
    if (!d || d->nsaved >= 8)
        return 0;
    d->saved[d->nsaved++] = d->s;
    return d->nsaved;
}
EXPORT BOOL WINAPI RestoreDC(HDC h, int which)
{
    dc_t *d = DC(h);
    if (!d || !d->nsaved)
        return FALSE;
    int i = which < 0 ? d->nsaved + which : which - 1;
    if (i < 0 || i >= d->nsaved)
        return FALSE;
    d->s = d->saved[i];
    d->nsaved = i;
    return TRUE;
}

EXPORT int WINAPI GetDeviceCaps(HDC h, int which)
{
    int32_t info[8];
    switch (which) {
    case HORZRES: SYS2(SYS_WIN_INFO, 0, info); return info[0];
    case VERTRES: SYS2(SYS_WIN_INFO, 0, info); return info[1];
    case BITSPIXEL: return 32;
    case 14: return 1;                      /* PLANES */
    case 24: return -1;                     /* NUMCOLORS */
    case LOGPIXELSX: case LOGPIXELSY: return 96;
    case 4: return 300;                     /* HORZSIZE, mm */
    case 6: return 225;
    case 38: return 0x7E99;                 /* RASTERCAPS */
    case 116: return 60;                    /* VREFRESH */
    }
    return 0;
}

/* ---- pixels ------------------------------------------------------------------------- */

static inline uint32_t *row(bmp_t *b, int y) { return b->bits + (size_t)(b->bottom_up ? b->h - 1 - y : y) * b->w; }

static void fill(dcstate_t *s, int x0, int y0, int x1, int y1, uint32_t c)      /* bitmap coordinates */
{
    if (x0 < s->cx0) x0 = s->cx0;
    if (y0 < s->cy0) y0 = s->cy0;
    if (x1 > s->cx1) x1 = s->cx1;
    if (y1 > s->cy1) y1 = s->cy1;
    for (int y = y0; y < y1; y++) {
        uint32_t *r = row(s->bmp, y);
        for (int x = x0; x < x1; x++)
            r[x] = c;
    }
}

static inline void plot(dcstate_t *s, int x, int y, uint32_t c)
{
    if (x >= s->cx0 && x < s->cx1 && y >= s->cy0 && y < s->cy1)
        row(s->bmp, y)[x] = c;
}

static uint32_t brush_color(dcstate_t *s, BOOL *none)
{
    *none = s->brush->null;
    return s->brush == &dc_brush_obj ? s->dc_brush : s->brush->color;
}
static uint32_t pen_color(dcstate_t *s, BOOL *none, int *width)
{
    *none = s->pen->null;
    *width = s->pen->width;
    return s->pen == &dc_pen_obj ? s->dc_pen : s->pen->color;
}

EXPORT COLORREF WINAPI SetPixel(HDC h, int x, int y, COLORREF c)
{
    dc_t *d = DC(h);
    if (!d)
        return CLR_INVALID;
    plot(&d->s, x + d->s.ox, y + d->s.oy, rgb(c));
    return c;
}
EXPORT BOOL WINAPI SetPixelV(HDC h, int x, int y, COLORREF c) { return SetPixel(h, x, y, c) != CLR_INVALID; }

EXPORT COLORREF WINAPI GetPixel(HDC h, int x, int y)
{
    dc_t *d = DC(h);
    if (!d)
        return CLR_INVALID;
    x += d->s.ox;
    y += d->s.oy;
    if (x < 0 || y < 0 || x >= d->s.bmp->w || y >= d->s.bmp->h)
        return CLR_INVALID;
    return cref(row(d->s.bmp, y)[x]);
}

/* a "brush" of the pen's width at a point */
static void dot(dcstate_t *s, int x, int y, int w, uint32_t c)
{
    if (w <= 1) {
        plot(s, x, y, c);
        return;
    }
    fill(s, x - w / 2, y - w / 2, x - w / 2 + w, y - w / 2 + w, c);
}

static void line(dcstate_t *s, int x0, int y0, int x1, int y1, int w, uint32_t c, BOOL last)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        if (x0 == x1 && y0 == y1) {
            if (last)
                dot(s, x0, y0, w, c);
            break;
        }
        dot(s, x0, y0, w, c);
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

EXPORT BOOL WINAPI MoveToEx(HDC h, int x, int y, LPPOINT old)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    if (old)
        *old = (POINT){ d->s.curx, d->s.cury };
    d->s.curx = x;
    d->s.cury = y;
    return TRUE;
}

EXPORT BOOL WINAPI LineTo(HDC h, int x, int y)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    BOOL none;
    int w;
    uint32_t c = pen_color(&d->s, &none, &w);
    if (!none)
        line(&d->s, d->s.curx + d->s.ox, d->s.cury + d->s.oy, x + d->s.ox, y + d->s.oy, w, c, FALSE);
    d->s.curx = x;
    d->s.cury = y;
    return TRUE;
}

EXPORT BOOL WINAPI Polyline(HDC h, const POINT *p, int n)
{
    dc_t *d = DC(h);
    if (!d || n < 2)
        return FALSE;
    BOOL none;
    int w;
    uint32_t c = pen_color(&d->s, &none, &w);
    for (int i = 0; i + 1 < n && !none; i++)
        line(&d->s, p[i].x + d->s.ox, p[i].y + d->s.oy, p[i + 1].x + d->s.ox, p[i + 1].y + d->s.oy, w, c, FALSE);
    return TRUE;
}

EXPORT BOOL WINAPI PolylineTo(HDC h, const POINT *p, DWORD n)
{
    for (DWORD i = 0; i < n; i++)
        LineTo(h, p[i].x, p[i].y);
    return TRUE;
}

EXPORT BOOL WINAPI Polygon(HDC h, const POINT *p, int n)
{
    dc_t *d = DC(h);
    if (!d || n < 2)
        return FALSE;
    dcstate_t *s = &d->s;
    BOOL none;
    uint32_t bc = brush_color(s, &none);
    if (!none && n >= 3) {                  /* scan lines, even-odd */
        int ymin = p[0].y, ymax = p[0].y;
        for (int i = 1; i < n; i++) {
            if (p[i].y < ymin) ymin = p[i].y;
            if (p[i].y > ymax) ymax = p[i].y;
        }
        int xs[64];
        for (int y = ymin; y < ymax; y++) {
            int k = 0;
            double fy = y + 0.5;
            for (int i = 0; i < n && k < 64; i++) {
                POINT a = p[i], b = p[(i + 1) % n];
                if ((a.y <= fy && b.y > fy) || (b.y <= fy && a.y > fy))
                    xs[k++] = (int)(a.x + (fy - a.y) * (b.x - a.x) / (double)(b.y - a.y) + 0.5);
            }
            for (int i = 1; i < k; i++)
                for (int j = i; j > 0 && xs[j - 1] > xs[j]; j--) {
                    int t = xs[j];
                    xs[j] = xs[j - 1];
                    xs[j - 1] = t;
                }
            for (int i = 0; i + 1 < k; i += 2)
                fill(s, xs[i] + s->ox, y + s->oy, xs[i + 1] + s->ox, y + s->oy + 1, bc);
        }
    }
    int w;
    uint32_t pc = pen_color(s, &none, &w);
    for (int i = 0; i < n && !none; i++)
        line(s, p[i].x + s->ox, p[i].y + s->oy, p[(i + 1) % n].x + s->ox, p[(i + 1) % n].y + s->oy, w, pc, FALSE);
    return TRUE;
}

/* a rectangle with corners rounded by an ellipse of rw x rh: rows, from outside in */
static void shape(dcstate_t *s, int l, int t, int r, int b, int rw, int rh)
{
    if (r < l) { int x = l; l = r; r = x; }
    if (b < t) { int x = t; t = b; b = x; }
    BOOL nobrush, nopen;
    int pw;
    uint32_t bc = brush_color(s, &nobrush), pc = pen_color(s, &nopen, &pw);
    if (nopen)
        pw = 0;
    int w = r - l, h = b - t;
    if (w <= 0 || h <= 0)
        return;
    if (rw > w) rw = w;
    if (rh > h) rh = h;
    double ax = rw / 2.0, ay = rh / 2.0;
    for (int y = 0; y < h; y++) {
        /* how far in the outer and inner edges are on this row */
        double fy = y + 0.5;
        int outer = 0, inner_l = pw, inner_r = pw;
        double dy = fy < ay ? ay - fy : fy > h - ay ? fy - (h - ay) : 0;
        if (ay > 0 && dy > 0) {
            double k = 1 - (dy * dy) / (ay * ay);
            outer = (int)(ax - ax * (k > 0 ? __builtin_sqrt(k) : 0) + 0.5);
        }
        BOOL edge_row = y < pw || y >= h - pw;
        double iay = ay - pw, iax = ax - pw;
        int inner = outer + pw;
        if (pw && iay > 0 && iax > 0) {
            double idy = fy < ay ? ay - fy : fy > h - ay ? fy - (h - ay) : 0;
            if (idy > 0) {
                double k = 1 - (idy * idy) / (iay * iay);
                inner = k > 0 ? (int)(ax - iax * __builtin_sqrt(k) + 0.5) : w / 2;
            }
            if (inner < outer + pw)
                inner = outer + pw;
        }
        (void)inner_l, (void)inner_r;
        int yy = t + y + s->oy, x0 = l + outer + s->ox, x1 = r - outer + s->ox;
        if (x1 <= x0)
            continue;
        if (pw && (edge_row || inner >= w / 2)) {
            fill(s, x0, yy, x1, yy + 1, pc);
            continue;
        }
        if (pw) {
            fill(s, x0, yy, l + inner + s->ox, yy + 1, pc);
            fill(s, r - inner + s->ox, yy, x1, yy + 1, pc);
        }
        if (!nobrush)
            fill(s, l + (pw ? inner : outer) + s->ox, yy, r - (pw ? inner : outer) + s->ox, yy + 1, bc);
    }
}

EXPORT BOOL WINAPI Rectangle(HDC h, int l, int t, int r, int b)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    shape(&d->s, l, t, r, b, 0, 0);
    return TRUE;
}
EXPORT BOOL WINAPI RoundRect(HDC h, int l, int t, int r, int b, int w, int hh)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    shape(&d->s, l, t, r, b, w, hh);
    return TRUE;
}
EXPORT BOOL WINAPI Ellipse(HDC h, int l, int t, int r, int b)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    shape(&d->s, l, t, r, b, r > l ? r - l : l - r, b > t ? b - t : t - b);
    return TRUE;
}

/* the brush only: user32's FillRect */
EXPORT void WINAPI RibFillRect(HDC h, const RECT *r, HBRUSH br, BOOL frame)
{
    dc_t *d = DC(h);
    brush_t *b = (brush_t *)obj(br, O_BRUSH);
    if (!d)
        return;
    uint32_t c;
    if (!b && (uintptr_t)br <= 31) {        /* (HBRUSH)(COLOR_x + 1) */
        static const uint32_t sys[] = { 0xC8C8C8, 0x3A6EA5, 0x99B4D1, 0xBFCDDB, 0xF0F0F0, 0xFFFFFF, 0x646464, 0x000000,
                                        0x000000, 0x000000, 0xB4B4B4, 0xF4F7FC, 0xABABAB, 0x3399FF, 0xFFFFFF, 0xF0F0F0,
                                        0xA0A0A0, 0x6D6D6D, 0x000000, 0x000000, 0xFFFFFF, 0x696969, 0xE3E3E3, 0x000000,
                                        0xFFFFE1, 0x000000, 0x0066CC, 0xB9D1EA, 0xD7E4F2, 0xF0F0F0, 0xF0F0F0, 0x000000 };
        c = sys[((uintptr_t)br - 1) & 31];
    } else if (b) {
        if (b->null)
            return;
        c = b == &dc_brush_obj ? d->s.dc_brush : b->color;
    } else {
        return;
    }
    dcstate_t *s = &d->s;
    int l = r->left + s->ox, t = r->top + s->oy, rr = r->right + s->ox, bb = r->bottom + s->oy;
    if (!frame) {
        fill(s, l, t, rr, bb, c);
    } else {
        fill(s, l, t, rr, t + 1, c);
        fill(s, l, bb - 1, rr, bb, c);
        fill(s, l, t, l + 1, bb, c);
        fill(s, rr - 1, t, rr, bb, c);
    }
}

EXPORT BOOL WINAPI PatBlt(HDC h, int x, int y, int w, int hh, DWORD rop)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    dcstate_t *s = &d->s;
    if (w < 0) { x += w; w = -w; }
    if (hh < 0) { y += hh; hh = -hh; }
    int x0 = x + s->ox, y0 = y + s->oy;
    if (rop == BLACKNESS || rop == WHITENESS || rop == PATCOPY) {
        BOOL none;
        uint32_t c = rop == BLACKNESS ? 0 : rop == WHITENESS ? 0xFFFFFF : brush_color(s, &none);
        fill(s, x0, y0, x0 + w, y0 + hh, c);
    } else if (rop == DSTINVERT || rop == 0x005A0049) {
        for (int j = y0; j < y0 + hh; j++)
            for (int i = x0; i < x0 + w; i++)
                if (i >= s->cx0 && i < s->cx1 && j >= s->cy0 && j < s->cy1)
                    row(s->bmp, j)[i] ^= 0xFFFFFF;
    }
    return TRUE;
}

/* ---- copying pictures ------------------------------------------------------------- */

static inline uint32_t rop3(uint32_t src, uint32_t dst, DWORD rop)
{
    switch (rop) {
    case SRCPAINT: return src | dst;
    case SRCAND: return src & dst;
    case SRCINVERT: return src ^ dst;
    case 0x00440328: return src & ~dst & 0xFFFFFF;  /* SRCERASE */
    case 0x00330008: return ~src & 0xFFFFFF;        /* NOTSRCCOPY */
    case 0x001100A6: return ~(src | dst) & 0xFFFFFF;/* NOTSRCERASE */
    case 0x00BB0226: return (~src | dst) & 0xFFFFFF;/* MERGEPAINT */
    default: return src;
    }
}

EXPORT BOOL WINAPI StretchBlt(HDC hd, int x, int y, int w, int h, HDC hs, int sx, int sy, int sw, int sh, DWORD rop)
{
    dc_t *d = DC(hd), *s = DC(hs);
    if (!d)
        return FALSE;
    if (!s || rop == BLACKNESS || rop == WHITENESS || rop == PATCOPY || rop == DSTINVERT)
        return PatBlt(hd, x, y, w, h, rop);
    if (!w || !h || !sw || !sh)
        return TRUE;
    dcstate_t *ds = &d->s;
    bmp_t *sb = s->s.bmp;
    BOOL same = sb == ds->bmp;
    uint32_t *tmp = NULL;
    int aw = w < 0 ? -w : w, ah = h < 0 ? -h : h;
    if (same) {
        tmp = HeapAlloc(GetProcessHeap(), 0, (size_t)aw * ah * 4);
        if (!tmp)
            return FALSE;
    }
    for (int pass = same ? 0 : 1; pass < 2; pass++)
        for (int j = 0; j < ah; j++) {
            int dy = (h < 0 ? y + h + j : y + j) + ds->oy;
            int syy = sy + (int)((int64_t)(h < 0 ? ah - 1 - j : j) * sh / ah) + s->s.oy;
            if (pass == 1 && (dy < ds->cy0 || dy >= ds->cy1))
                continue;
            BOOL sok = syy >= 0 && syy < sb->h;
            uint32_t *srow = sok ? row(sb, syy) : NULL;
            uint32_t *drow = pass == 1 ? row(ds->bmp, dy) : NULL;
            for (int i = 0; i < aw; i++) {
                int dx = (w < 0 ? x + w + i : x + i) + ds->ox;
                int sxx = sx + (int)((int64_t)(w < 0 ? aw - 1 - i : i) * sw / aw) + s->s.ox;
                if (pass == 0) {
                    tmp[j * aw + i] = sok && sxx >= 0 && sxx < sb->w ? srow[sxx] : 0;
                    continue;
                }
                if (dx < ds->cx0 || dx >= ds->cx1)
                    continue;
                uint32_t c = same ? tmp[j * aw + i] : (sok && sxx >= 0 && sxx < sb->w ? srow[sxx] : 0);
                drow[dx] = rop == SRCCOPY ? c : rop3(c, drow[dx], rop);
            }
        }
    if (tmp)
        HeapFree(GetProcessHeap(), 0, tmp);
    return TRUE;
}

EXPORT BOOL WINAPI BitBlt(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, DWORD rop)
{
    return StretchBlt(d, x, y, w, h, s, sx, sy, w, h, rop);
}

EXPORT BOOL WINAPI TransparentBlt(HDC d, int x, int y, int w, int h, HDC hs, int sx, int sy, int sw, int sh, UINT key)
{
    dc_t *dd = DC(d), *s = DC(hs);
    if (!dd || !s || w <= 0 || h <= 0 || sw <= 0 || sh <= 0)
        return FALSE;
    uint32_t k = rgb(key);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int sxx = sx + i * sw / w + s->s.ox, syy = sy + j * sh / h + s->s.oy;
            if (sxx < 0 || syy < 0 || sxx >= s->s.bmp->w || syy >= s->s.bmp->h)
                continue;
            uint32_t c = row(s->s.bmp, syy)[sxx];
            if (c != k)
                plot(&dd->s, x + i + dd->s.ox, y + j + dd->s.oy, c);
        }
    return TRUE;
}

/* rows y_from..y_to of a device-independent bitmap, as 0xRRGGBB, top row first */
static void dib_to_rgb(const BITMAPINFO *bi, const void *bits, int w, int h, uint32_t *out, int stride, int y_from, int y_to)
{
    const BITMAPINFOHEADER *bh = &bi->bmiHeader;
    int bpp = bh->biBitCount;
    BOOL up = bh->biHeight > 0;
    int rowbytes = ((w * bpp + 31) / 32) * 4;
    const RGBQUAD *pal = bi->bmiColors;
    const BYTE *base = bits;
    BOOL bitfields = bh->biCompression == 3;
    for (int y = y_from; y < y_to; y++) {
        const BYTE *r = base + (size_t)(up ? h - 1 - y : y) * rowbytes;
        uint32_t *o = out + (size_t)(y - y_from) * stride;
        for (int x = 0; x < w; x++) {
            uint32_t c = 0;
            switch (bpp) {
            case 32: c = ((const uint32_t *)r)[x] & 0xFFFFFF; break;
            case 24: c = r[3 * x] | (r[3 * x + 1] << 8) | (r[3 * x + 2] << 16); break;
            case 16: {
                uint16_t v = ((const uint16_t *)r)[x];
                if (bitfields)              /* assume 5-6-5 */
                    c = (((v >> 11) & 31) * 255 / 31) << 16 | (((v >> 5) & 63) * 255 / 63) << 8 | ((v & 31) * 255 / 31);
                else
                    c = (((v >> 10) & 31) * 255 / 31) << 16 | (((v >> 5) & 31) * 255 / 31) << 8 | ((v & 31) * 255 / 31);
                break;
            }
            case 8: { RGBQUAD q = pal[r[x]]; c = (q.rgbRed << 16) | (q.rgbGreen << 8) | q.rgbBlue; break; }
            case 4: { RGBQUAD q = pal[(r[x / 2] >> (x & 1 ? 0 : 4)) & 15]; c = (q.rgbRed << 16) | (q.rgbGreen << 8) | q.rgbBlue; break; }
            case 1: { RGBQUAD q = pal[(r[x / 8] >> (7 - (x & 7))) & 1]; c = (q.rgbRed << 16) | (q.rgbGreen << 8) | q.rgbBlue; break; }
            }
            o[x] = c;
        }
    }
}

EXPORT int WINAPI StretchDIBits(HDC h, int x, int y, int w, int hh, int sx, int sy, int sw, int sh, const void *bits,
                                const BITMAPINFO *bi, UINT usage, DWORD rop)
{
    dc_t *d = DC(h);
    if (!d || !bits || !bi)
        return 0;
    int bw = bi->bmiHeader.biWidth, bhh = bi->bmiHeader.biHeight < 0 ? -bi->bmiHeader.biHeight : bi->bmiHeader.biHeight;
    if (bw <= 0 || bhh <= 0 || sw == 0 || sh == 0)
        return 0;
    /* fast path: 32 bits, the same size */
    dcstate_t *s = &d->s;
    BOOL up = bi->bmiHeader.biHeight > 0;
    uint32_t *line_buf = HeapAlloc(GetProcessHeap(), 0, (size_t)bw * 4);
    if (!line_buf)
        return 0;
    int aw = w < 0 ? -w : w, ah = hh < 0 ? -hh : hh;
    int last = -1;
    for (int j = 0; j < ah; j++) {
        int dy = (hh < 0 ? y + hh + j : y + j) + s->oy;
        if (dy < s->cy0 || dy >= s->cy1)
            continue;
        /* source rows count from the bottom for bottom-up pictures */
        int srow = sy + (int)((int64_t)(hh < 0 ? ah - 1 - j : j) * sh / ah);
        int top_row = up ? bhh - 1 - srow : srow;
        top_row = up ? (bhh - 1 - (bhh - 1 - srow)) : srow;
        if (top_row < 0 || top_row >= bhh)
            continue;
        if (top_row != last) {
            dib_to_rgb(bi, bits, bw, bhh, line_buf, bw, top_row, top_row + 1);
            last = top_row;
        }
        uint32_t *drow = row(s->bmp, dy);
        for (int i = 0; i < aw; i++) {
            int dx = (w < 0 ? x + w + i : x + i) + s->ox;
            if (dx < s->cx0 || dx >= s->cx1)
                continue;
            int sxx = sx + (int)((int64_t)(w < 0 ? aw - 1 - i : i) * sw / aw);
            if (sxx < 0 || sxx >= bw)
                continue;
            drow[dx] = rop == SRCCOPY ? line_buf[sxx] : rop3(line_buf[sxx], drow[dx], rop);
        }
    }
    HeapFree(GetProcessHeap(), 0, line_buf);
    return ah;
}

EXPORT int WINAPI SetDIBitsToDevice(HDC h, int x, int y, DWORD w, DWORD hh, int sx, int sy, UINT start, UINT lines,
                                    const void *bits, const BITMAPINFO *bi, UINT usage)
{
    /* the source rectangle counts from the bottom-left corner for bottom-up DIBs */
    int bhh = bi->bmiHeader.biHeight < 0 ? -bi->bmiHeader.biHeight : bi->bmiHeader.biHeight;
    int top = bi->bmiHeader.biHeight > 0 ? bhh - sy - (int)hh : sy;
    return StretchDIBits(h, x, y, (int)w, (int)hh, sx, top, (int)w, (int)hh, bits, bi, usage, SRCCOPY) ? (int)lines : 0;
}

EXPORT int WINAPI SetDIBits(HDC h, HBITMAP hb, UINT start, UINT lines, const void *bits, const BITMAPINFO *bi, UINT use)
{
    bmp_t *b = (bmp_t *)obj(hb, O_BITMAP);
    if (!b)
        return 0;
    int bw = bi->bmiHeader.biWidth, bhh = bi->bmiHeader.biHeight < 0 ? -bi->bmiHeader.biHeight : bi->bmiHeader.biHeight;
    uint32_t *tmp = HeapAlloc(GetProcessHeap(), 0, (size_t)bw * 4);
    if (!tmp)
        return 0;
    for (int y = 0; y < bhh && y < b->h; y++) {
        dib_to_rgb(bi, bits, bw, bhh, tmp, bw, y, y + 1);
        w_memcpy(row(b, y), tmp, (size_t)(bw < b->w ? bw : b->w) * 4);
    }
    HeapFree(GetProcessHeap(), 0, tmp);
    return bhh;
}

EXPORT int WINAPI GetDIBits(HDC h, HBITMAP hb, UINT start, UINT lines, void *bits, BITMAPINFO *bi, UINT use)
{
    bmp_t *b = (bmp_t *)obj(hb, O_BITMAP);
    if (!b)
        return 0;
    if (!bits) {
        bi->bmiHeader.biWidth = b->w;
        bi->bmiHeader.biHeight = b->h;
        bi->bmiHeader.biPlanes = 1;
        bi->bmiHeader.biBitCount = 32;
        bi->bmiHeader.biSizeImage = b->w * b->h * 4;
        return b->h;
    }
    BOOL up = bi->bmiHeader.biHeight > 0;
    if (bi->bmiHeader.biBitCount != 32)
        return 0;
    int n = 0;
    for (UINT i = 0; i < lines && start + i < (UINT)b->h; i++, n++) {
        int y = up ? b->h - 1 - (int)(start + i) : (int)(start + i);
        w_memcpy((uint32_t *)bits + (size_t)i * b->w, row(b, y), b->w * 4);
    }
    return n;
}

/* ---- text --------------------------------------------------------------------------- */

typedef struct { const big_font_t *big; int bold, scale, height, ascent; } fontsel_t;

static fontsel_t pick(const font_t *f)
{
    fontsel_t s = { NULL, f->lf.lfWeight >= 600, 1, 16, 12 };
    int h = f->lf.lfHeight < 0 ? -f->lf.lfHeight : f->lf.lfHeight * 3 / 4;    /* character height */
    if (h == 0 || h <= 13)
        return s;
    if (h <= 17) s.big = &font_title;
    else if (h <= 24) s.big = s.bold ? &font_large_bold : &font_large;
    else if (h <= 40) s.big = &font_huge;
    else {
        s.big = &font_huge;
        s.scale = (h + 15) / 30;
    }
    s.height = s.big->height * s.scale;
    s.ascent = s.height * 4 / 5;
    return s;
}

static int glyph_w(const fontsel_t *f, unsigned char c)
{
    if (c < 32 || c > 126)
        c = '?';
    return f->big ? f->big->glyphs[c - 32].adv * f->scale : font_ui[f->bold][c - 32].adv;
}

static int text_w(const fontsel_t *f, const char *s, int n)
{
    int w = 0;
    for (int i = 0; i < n; i++)
        w += glyph_w(f, (unsigned char)s[i]);
    return w;
}

static void draw_glyph(dcstate_t *s, const fontsel_t *f, int x, int y, unsigned char c, uint32_t col)
{
    if (c < 32 || c > 126)
        c = '?';
    if (!f->big) {
        const ui_glyph_t *g = &font_ui[f->bold][c - 32];
        for (int r = 0; r < 16; r++) {
            uint16_t bits = g->rows[r];
            for (int k = 0; bits; k++, bits <<= 1)
                if (bits & 0x8000)
                    plot(s, x + g->xoff + k, y + r, col);
        }
        return;
    }
    const big_glyph_t *g = &f->big->glyphs[c - 32];
    int sc = f->scale;
    for (int r = 0; r < 32; r++) {
        uint32_t bits = g->rows[r];
        for (int k = 0; bits; k++, bits <<= 1)
            if (bits & 0x80000000u) {
                if (sc == 1)
                    plot(s, x + g->xoff + k, y + r, col);
                else
                    fill(s, x + (g->xoff + k) * sc, y + r * sc, x + (g->xoff + k + 1) * sc, y + (r + 1) * sc, col);
            }
    }
}

/* UTF-8 to the font's characters (anything past '~' becomes '?') */
static int narrow(const char *s, int n, char *out, int max)
{
    int o = 0;
    for (int i = 0; i < n && o < max - 1; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 0x80) {
            while (i + 1 < n && ((unsigned char)s[i + 1] & 0xC0) == 0x80)
                i++;
            c = '?';
        }
        out[o++] = (char)c;
    }
    out[o] = 0;
    return o;
}

static void text_out(dc_t *d, int x, int y, const char *s, int n, const RECT *rect, BOOL fill_rect, BOOL clip_to_rect)
{
    dcstate_t *st = &d->s;
    fontsel_t f = pick(st->font);
    char buf[1024];
    n = narrow(s, n, buf, sizeof buf);
    int w = text_w(&f, buf, n);
    UINT a = st->align;
    if ((a & 6) == TA_CENTER) x -= w / 2;
    else if ((a & 6) == TA_RIGHT) x -= w;
    if ((a & 24) == TA_BOTTOM) y -= f.height;
    else if ((a & 24) == TA_BASELINE) y -= f.ascent;
    int sx0 = st->cx0, sy0 = st->cy0, sx1 = st->cx1, sy1 = st->cy1;
    const RECT *opaque = rect && fill_rect ? rect : NULL;
    if (opaque)
        fill(st, opaque->left + st->ox, opaque->top + st->oy, opaque->right + st->ox, opaque->bottom + st->oy, st->bk);
    if (rect && clip_to_rect) {
        if (rect->left + st->ox > st->cx0) st->cx0 = rect->left + st->ox;
        if (rect->top + st->oy > st->cy0) st->cy0 = rect->top + st->oy;
        if (rect->right + st->ox < st->cx1) st->cx1 = rect->right + st->ox;
        if (rect->bottom + st->oy < st->cy1) st->cy1 = rect->bottom + st->oy;
    }
    int bx = x + st->ox, by = y + st->oy;
    if (st->bkmode == OPAQUE && !opaque)
        fill(st, bx, by, bx + w, by + f.height, st->bk);
    int ty = f.big ? by : by + (f.height - 16) / 2;
    for (int i = 0; i < n; i++) {
        draw_glyph(st, &f, bx, ty, (unsigned char)buf[i], st->text);
        bx += glyph_w(&f, (unsigned char)buf[i]);
    }
    if (st->font->lf.lfUnderline)
        fill(st, x + st->ox, by + f.ascent + 1, x + st->ox + w, by + f.ascent + 2, st->text);
    if (st->font->lf.lfStrikeOut)
        fill(st, x + st->ox, by + f.height / 2, x + st->ox + w, by + f.height / 2 + 1, st->text);
    if ((a & 1) && !rect)                   /* TA_UPDATECP */
        st->curx = x + w;
    st->cx0 = sx0, st->cy0 = sy0, st->cx1 = sx1, st->cy1 = sy1;
}

EXPORT BOOL WINAPI TextOutA(HDC h, int x, int y, LPCSTR s, int n)
{
    dc_t *d = DC(h);
    if (!d || !s)
        return FALSE;
    text_out(d, x, y, s, n < 0 ? w_strlen(s) : n, NULL, FALSE, FALSE);
    return TRUE;
}

EXPORT BOOL WINAPI TextOutW(HDC h, int x, int y, LPCWSTR s, int n)
{
    char buf[1024];
    int k = w_to_utf8(s, n, buf, sizeof buf);
    return TextOutA(h, x, y, buf, k);
}

EXPORT BOOL WINAPI ExtTextOutA(HDC h, int x, int y, UINT opt, const RECT *r, LPCSTR s, UINT n, const INT *dx)
{
    dc_t *d = DC(h);
    if (!d)
        return FALSE;
    text_out(d, x, y, s ? s : "", s ? (int)n : 0, r, (opt & 2) != 0, (opt & 4) != 0);
    return TRUE;
}

EXPORT BOOL WINAPI ExtTextOutW(HDC h, int x, int y, UINT opt, const RECT *r, LPCWSTR s, UINT n, const INT *dx)
{
    char buf[1024];
    int k = s ? w_to_utf8(s, (int)n, buf, sizeof buf) : 0;
    return ExtTextOutA(h, x, y, opt, r, buf, k, NULL);
}

EXPORT BOOL WINAPI GetTextExtentPoint32A(HDC h, LPCSTR s, int n, LPSIZE sz)
{
    dc_t *d = DC(h);
    fontsel_t f = pick(d ? d->s.font : &stock_font);
    char buf[1024];
    n = narrow(s, n, buf, sizeof buf);
    sz->cx = text_w(&f, buf, n);
    sz->cy = f.height;
    return TRUE;
}
EXPORT BOOL WINAPI GetTextExtentPointA(HDC h, LPCSTR s, int n, LPSIZE sz) { return GetTextExtentPoint32A(h, s, n, sz); }

EXPORT BOOL WINAPI GetTextExtentPoint32W(HDC h, LPCWSTR s, int n, LPSIZE sz)
{
    char buf[1024];
    int k = w_to_utf8(s, n, buf, sizeof buf);
    return GetTextExtentPoint32A(h, buf, k, sz);
}
EXPORT BOOL WINAPI GetTextExtentPointW(HDC h, LPCWSTR s, int n, LPSIZE sz) { return GetTextExtentPoint32W(h, s, n, sz); }

EXPORT BOOL WINAPI GetTextExtentExPointA(HDC h, LPCSTR s, int n, int max, LPINT fit, LPINT dx, LPSIZE sz)
{
    dc_t *d = DC(h);
    fontsel_t f = pick(d ? d->s.font : &stock_font);
    char buf[1024];
    n = narrow(s, n, buf, sizeof buf);
    int w = 0, k = 0;
    for (int i = 0; i < n; i++) {
        w += glyph_w(&f, (unsigned char)buf[i]);
        if (dx)
            dx[i] = w;
        if (w <= max)
            k = i + 1;
    }
    if (fit)
        *fit = k;
    sz->cx = w;
    sz->cy = f.height;
    return TRUE;
}
EXPORT BOOL WINAPI GetTextExtentExPointW(HDC h, LPCWSTR s, int n, int max, LPINT fit, LPINT dx, LPSIZE sz)
{
    char buf[1024];
    int k = w_to_utf8(s, n, buf, sizeof buf);
    return GetTextExtentExPointA(h, buf, k, max, fit, dx, sz);
}

static void metrics(HDC h, LPTEXTMETRICA tm)
{
    dc_t *d = DC(h);
    fontsel_t f = pick(d ? d->s.font : &stock_font);
    w_memset(tm, 0, sizeof *tm);
    tm->tmHeight = f.height;
    tm->tmAscent = f.ascent;
    tm->tmDescent = f.height - f.ascent;
    tm->tmAveCharWidth = glyph_w(&f, 'x');
    tm->tmMaxCharWidth = glyph_w(&f, 'W');
    tm->tmWeight = f.bold ? 700 : 400;
    tm->tmDigitizedAspectX = tm->tmDigitizedAspectY = 96;
    tm->tmFirstChar = ' ';
    tm->tmLastChar = '~';
    tm->tmDefaultChar = '?';
    tm->tmBreakChar = ' ';
    tm->tmPitchAndFamily = 0x26;
}
EXPORT BOOL WINAPI GetTextMetricsA(HDC h, LPTEXTMETRICA tm) { metrics(h, tm); return TRUE; }
EXPORT BOOL WINAPI GetTextMetricsW(HDC h, LPTEXTMETRICW tm)
{
    TEXTMETRICA a;
    metrics(h, &a);
    w_memcpy(tm, &a, offsetof(TEXTMETRICA, tmFirstChar));
    tm->tmFirstChar = ' ';
    tm->tmLastChar = '~';
    tm->tmDefaultChar = '?';
    tm->tmBreakChar = ' ';
    tm->tmItalic = a.tmItalic;
    tm->tmPitchAndFamily = a.tmPitchAndFamily;
    return TRUE;
}
EXPORT BOOL WINAPI GetCharWidth32A(HDC h, UINT first, UINT last, LPINT out)
{
    dc_t *d = DC(h);
    fontsel_t f = pick(d ? d->s.font : &stock_font);
    for (UINT c = first; c <= last; c++)
        out[c - first] = glyph_w(&f, (unsigned char)(c < 256 ? c : '?'));
    return TRUE;
}
EXPORT BOOL WINAPI GetCharWidth32W(HDC h, UINT first, UINT last, LPINT out) { return GetCharWidth32A(h, first, last, out); }
EXPORT int WINAPI GetTextFaceA(HDC h, int n, LPSTR out)
{
    if (out)
        w_strncpy0(out, "DejaVu Sans", n);
    return 12;
}
EXPORT int WINAPI AddFontResourceExA(LPCSTR n, DWORD f, PVOID r) { return 0; }
EXPORT BOOL WINAPI GdiFlush(void) { return TRUE; }
