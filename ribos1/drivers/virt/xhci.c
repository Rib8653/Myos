/* RibOS - USB: an xHCI (USB 3) host controller driver with support for
 * USB keyboards, mice and tablets (HID class). This is how UTM and many other
 * virtual machines attach their keyboard and pointer.
 *
 * Everything is polled from the event loop. For each device on a root port we
 * enable a slot, address it, read its descriptors, pick the first HID
 * interface, configure its interrupt IN endpoint and keep one transfer queued
 * on it. Keyboards use the simple "boot protocol"; for pointers we read the
 * HID report descriptor to find the buttons and X/Y fields (absolute for
 * tablets, relative for mice). USB storage (CD drives and disks that speak
 * SCSI over the bulk-only transport) becomes a block device. Hubs and other
 * classes are left alone. */
#include "virt.h"

/* ---- registers ------------------------------------------------------------ */
#define CAP_LENGTH   0x00
#define CAP_HCS1     0x04
#define CAP_HCS2     0x08
#define CAP_HCC1     0x10
#define CAP_DBOFF    0x14
#define CAP_RTSOFF   0x18
#define OP_USBCMD    0x00
#define OP_USBSTS    0x04
#define OP_PAGESIZE  0x08
#define OP_CRCR      0x18
#define OP_DCBAAP    0x30
#define OP_CONFIG    0x38
#define OP_PORTSC(n) (0x400 + 0x10 * ((n) - 1))
#define IR0_IMAN     0x20
#define IR0_ERSTSZ   0x28
#define IR0_ERSTBA   0x30
#define IR0_ERDP     0x38

#define PORT_CCS     (1u << 0)
#define PORT_PED     (1u << 1)
#define PORT_PR      (1u << 4)
#define PORT_PP      (1u << 9)
#define PORT_PRC     (1u << 21)
#define PORT_CHANGES (0x7Fu << 17)

/* ---- TRBs ------------------------------------------------------------------ */
#define TRB_NORMAL         1
#define TRB_SETUP          2
#define TRB_DATA           3
#define TRB_STATUS         4
#define TRB_LINK           6
#define TRB_ENABLE_SLOT    9
#define TRB_ADDRESS_DEV    11
#define TRB_CONFIGURE_EP   12
#define TRB_EVALUATE_CTX   13
#define TRB_TRANSFER_EVENT 32
#define TRB_CMD_COMPLETION 33

#define CC_SUCCESS 1
#define CC_SHORT   13

typedef struct { uint64_t param; uint32_t status, control; } __attribute__((packed)) trb_t;

typedef struct {
    trb_t *trbs;
    int size, idx, cycle;
} ring_t;

/* ---- devices ---------------------------------------------------------------- */
enum { KIND_NONE, KIND_KEYBOARD, KIND_POINTER, KIND_STORAGE };

typedef struct {
    int offset, size;               /* in bits, after the report ID byte */
    int32_t min, max;
    bool relative, present;
} field_t;

typedef struct {
    int slot, port, speed, kind;
    uint8_t *in_ctx, *out_ctx;
    ring_t ep0, intr;
    int dci, mps, iface;
    uint8_t *buf;                   /* interrupt transfer buffer */
    trb_t *pending;                 /* the queued interrupt TRB */
    char name[40];
    /* keyboard */
    uint8_t last[8];
    int repeat_usage;
    uint32_t repeat_at;
    /* pointer */
    int report_id;                  /* 0: reports have no ID byte */
    field_t buttons[3], x, y;
    /* storage */
    ring_t bin, bout;
    int dci_in, dci_out;
    uint8_t *bounce, *cbw, *csw;
    uint32_t tag, blocks, block_size;
    blockdev_t blk;
} usb_dev_t;

#define MAX_USB 8
static struct {
    pci_dev_t *pci;
    uintptr_t base, op, rt, db;
    int max_slots, max_ports, ctx_size;
    uint64_t *dcbaa;
    ring_t cmd;
    trb_t *evt;
    int evt_idx, evt_cycle;
    uint8_t *dma;                   /* bounce buffer for control transfers */
    usb_dev_t devs[MAX_USB];
    int ndevs, nhid;
    char desc[96];
} hc;

#define EVT_SIZE 128

static uint32_t rd32(uintptr_t a) { return mmio_read32(a); }
static void wr32(uintptr_t a, uint32_t v) { mmio_write32(a, v); }
static void wr64(uintptr_t a, uint64_t v) { wr32(a, (uint32_t)v); wr32(a + 4, (uint32_t)(v >> 32)); }

static bool wait_for(uintptr_t reg, uint32_t mask, uint32_t want, uint32_t ms)
{
    uint32_t start = timer_ms();
    while ((rd32(reg) & mask) != want)
        if (timer_ms() - start > ms)
            return false;
    return true;
}

/* ---- rings ---------------------------------------------------------------------- */

static void ring_init(ring_t *r, int size)
{
    r->trbs = kmalloc_aligned(size * sizeof(trb_t), 64);
    memset(r->trbs, 0, size * sizeof(trb_t));
    r->size = size;
    r->idx = 0;
    r->cycle = 1;
    trb_t *link = &r->trbs[size - 1];
    link->param = (uintptr_t)r->trbs;
    link->control = (TRB_LINK << 10) | (1 << 1);        /* toggle cycle */
}

static trb_t *ring_push(ring_t *r, uint64_t param, uint32_t status, uint32_t control)
{
    trb_t *t = &r->trbs[r->idx];
    t->param = param;
    t->status = status;
    dmb();
    t->control = (control & ~1u) | r->cycle;            /* cycle bit last: hands it over */
    if (++r->idx == r->size - 1) {
        trb_t *link = &r->trbs[r->idx];
        dmb();
        link->control = (link->control & ~1u) | r->cycle;
        r->cycle ^= 1;
        r->idx = 0;
    }
    return t;
}

static void doorbell(int slot, int target)
{
    dsb();
    wr32(hc.db + 4 * slot, target);
}

/* ---- events --------------------------------------------------------------------- */

static void handle_transfer(const trb_t *e);

static bool next_event(trb_t *out)
{
    volatile trb_t *e = &hc.evt[hc.evt_idx];
    if ((e->control & 1) != (uint32_t)hc.evt_cycle)
        return false;
    dmb();
    out->param = e->param;
    out->status = e->status;
    out->control = e->control;
    if (++hc.evt_idx == EVT_SIZE) {
        hc.evt_idx = 0;
        hc.evt_cycle ^= 1;
    }
    wr64(hc.rt + IR0_ERDP, (uintptr_t)&hc.evt[hc.evt_idx] | (1 << 3));   /* EHB */
    return true;
}

/* Wait for the event caused by a particular TRB, handling anything else. */
static bool wait_event(trb_t *cause, trb_t *ev, uint32_t ms)
{
    uint32_t start = timer_ms();
    while (timer_ms() - start < ms) {
        if (!next_event(ev))
            continue;
        int type = (ev->control >> 10) & 0x3F;
        if (ev->param == (uintptr_t)cause && (type == TRB_CMD_COMPLETION || type == TRB_TRANSFER_EVENT))
            return true;
        if (type == TRB_TRANSFER_EVENT)
            handle_transfer(ev);
    }
    return false;
}

static int completion(const trb_t *ev) { return (ev->status >> 24) & 0xFF; }

static bool command(uint64_t param, uint32_t control, trb_t *ev)
{
    trb_t *t = ring_push(&hc.cmd, param, 0, control);
    doorbell(0, 0);
    return wait_event(t, ev, 1000) && completion(ev) == CC_SUCCESS;
}

/* ---- contexts ----------------------------------------------------------------------- */

static uint32_t *in_ctx(usb_dev_t *d, int index) { return (uint32_t *)(d->in_ctx + index * hc.ctx_size); }

static bool control(usb_dev_t *d, uint8_t type, uint8_t req, uint16_t value, uint16_t index, void *data, uint16_t len)
{
    bool in = type & 0x80;
    uint64_t setup = type | ((uint64_t)req << 8) | ((uint64_t)value << 16) | ((uint64_t)index << 32) |
                     ((uint64_t)len << 48);
    int trt = len ? (in ? 3 : 2) : 0;
    if (len && !in)
        memcpy(hc.dma, data, len);
    ring_push(&d->ep0, setup, 8, (TRB_SETUP << 10) | (1 << 6) | (trt << 16));         /* immediate data */
    if (len)
        ring_push(&d->ep0, (uintptr_t)hc.dma, len, (TRB_DATA << 10) | (in ? 1 << 16 : 0));
    trb_t *st = ring_push(&d->ep0, 0, 0, (TRB_STATUS << 10) | (1 << 5) | ((len && in) ? 0 : 1 << 16));
    doorbell(d->slot, 1);
    trb_t ev;
    if (!wait_event(st, &ev, 1000) || (completion(&ev) != CC_SUCCESS && completion(&ev) != CC_SHORT))
        return false;
    if (len && in)
        memcpy(data, hc.dma, len);
    return true;
}

/* ---- HID: report descriptors ---------------------------------------------------------- */

static int32_t sign_extend(uint32_t v, int bytes)
{
    if (bytes == 1) return (int8_t)v;
    if (bytes == 2) return (int16_t)v;
    return (int32_t)v;
}

/* Find the buttons and X/Y fields of the first report that has X and Y. */
static bool parse_report(usb_dev_t *d, const uint8_t *p, int len)
{
    uint32_t page = 0, rsize = 0, rcount = 0, usages[16], nusages = 0, umin = 0, umax = 0;
    int32_t lmin = 0, lmax = 0;
    int rid = 0, bitpos[256] = { 0 };
    bool found = false;
    for (int i = 0; i < len;) {
        uint8_t b = p[i++];
        if (b == 0xFE) {                        /* long item */
            if (i + 1 < len)
                i += 2 + p[i];
            continue;
        }
        int size = (b & 3) == 3 ? 4 : (b & 3);
        uint32_t v = 0;
        for (int k = 0; k < size && i + k < len; k++)
            v |= (uint32_t)p[i + k] << (8 * k);
        i += size;
        int type = (b >> 2) & 3, tag = b >> 4;
        if (type == 1) {                        /* global */
            switch (tag) {
            case 0: page = v; break;
            case 1: lmin = sign_extend(v, size); break;
            case 2: lmax = size < 4 && lmin >= 0 ? (int32_t)v : sign_extend(v, size); break;
            case 7: rsize = v; break;
            case 8: rid = v & 0xFF; break;
            case 9: rcount = v; break;
            }
        } else if (type == 2) {                 /* local */
            if (tag == 0 && nusages < 16) usages[nusages++] = size == 4 ? v : (page << 16) | v;
            if (tag == 1) umin = size == 4 ? v : (page << 16) | v;
            if (tag == 2) umax = size == 4 ? v : (page << 16) | v;
        } else if (type == 0) {                 /* main */
            if (tag == 8) {                     /* Input */
                for (uint32_t k = 0; k < rcount; k++) {
                    uint32_t usage = k < nusages ? usages[k] : nusages ? usages[nusages - 1]
                                   : (umin && umin + k <= umax) ? umin + k : 0;
                    if (!(v & 1) && (!found || rid == d->report_id)) {     /* data, not constant */
                        field_t f = { bitpos[rid], rsize, lmin, lmax, (v & 4) != 0, true };
                        uint32_t up = usage >> 16, u = usage & 0xFFFF;
                        if (up == 9 && u >= 1 && u <= 3) d->buttons[u - 1] = f;
                        else if (up == 1 && u == 0x30) { d->x = f; d->report_id = rid; found = true; }
                        else if (up == 1 && u == 0x31) d->y = f;
                    }
                    bitpos[rid] += rsize;
                }
            }
            if (tag == 8 || tag == 9 || tag == 11 || tag == 10) {
                nusages = 0;
                umin = umax = 0;
            }
        }
    }
    return d->x.present && d->y.present;
}

static int32_t get_field(const uint8_t *r, int len, const field_t *f)
{
    if (!f->present || f->size == 0 || f->size > 32 || (f->offset + f->size + 7) / 8 > len)
        return 0;
    uint64_t v = 0;
    for (int i = 0; i < f->size; i++)
        if (r[(f->offset + i) / 8] & (1 << ((f->offset + i) % 8)))
            v |= 1ULL << i;
    if (f->min < 0 && f->size < 32 && (v & (1ULL << (f->size - 1))))
        v |= ~0ULL << f->size;                      /* sign extend */
    return (int32_t)v;
}

/* ---- HID: keyboards ----------------------------------------------------------------- */

/* USB HID usage -> PC scan code set 1; values with 0x80 set are E0-prefixed */
static const uint8_t usage_to_scancode[0x68] = {
    [0x04] = 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,   /* a-m */
    [0x11] = 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C,   /* n-z */
    [0x1E] = 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B,                     /* 1-0 */
    [0x28] = 0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29,
    [0x36] = 0x33, 0x34, 0x35, 0x3A,
    [0x3A] = 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58,         /* F1-F12 */
    [0x49] = 0xD2, 0xC7, 0xC9, 0xD3, 0xCF, 0xD1, 0xCD, 0xCB, 0xD0, 0xC8,                     /* ins..up */
    [0x53] = 0x45, 0xB5, 0x37, 0x4A, 0x4E, 0x9C, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47,
    [0x60] = 0x48, 0x49, 0x52, 0x53,
    [0x65] = 0xDD,                                                                           /* menu key */
};
/* modifier bits: left ctrl, shift, alt, gui, right ctrl, shift, alt, gui */
static const uint8_t modifier_scancode[8] = { 0x1D, 0x2A, 0x38, 0xDB, 0x9D, 0x36, 0xB8, 0xDC };

static void send_scancode(uint8_t sc, bool release)
{
    if (sc)
        input_scancode(sc & 0x7F, release, sc & 0x80);
}

static void keyboard_report(usb_dev_t *d, const uint8_t *r)
{
    uint8_t changed = r[0] ^ d->last[0];
    for (int b = 0; b < 8; b++)
        if (changed & (1 << b))
            send_scancode(modifier_scancode[b], !(r[0] & (1 << b)));
    if (r[2] == 1)
        return;                                     /* rollover error: ignore */
    for (int i = 2; i < 8; i++) {                   /* released keys */
        uint8_t u = d->last[i];
        if (u > 3 && u < sizeof usage_to_scancode && !memchr(r + 2, u, 6))
            send_scancode(usage_to_scancode[u], true);
    }
    for (int i = 2; i < 8; i++) {                   /* pressed keys */
        uint8_t u = r[i];
        if (u > 3 && u < sizeof usage_to_scancode && !memchr(d->last + 2, u, 6)) {
            send_scancode(usage_to_scancode[u], false);
            d->repeat_usage = u;
            d->repeat_at = timer_ms() + 500;
        }
    }
    if (d->repeat_usage && !memchr(r + 2, d->repeat_usage, 6))
        d->repeat_usage = 0;
    memcpy(d->last, r, 8);
}

static void pointer_report(usb_dev_t *d, const uint8_t *r, int len)
{
    if (d->report_id) {
        if (len < 1 || r[0] != d->report_id)
            return;
        r++;
        len--;
    }
    mouse_packet_t p = { 0 };
    for (int b = 0; b < 3; b++)
        if (get_field(r, len, &d->buttons[b]))
            p.buttons |= b == 0 ? MOUSE_LEFT : b == 1 ? MOUSE_RIGHT : MOUSE_MIDDLE;
    int32_t x = get_field(r, len, &d->x), y = get_field(r, len, &d->y);
    if (d->x.relative) {
        p.dx = x;
        p.dy = y;
    } else {
        int32_t rx = d->x.max - d->x.min, ry = d->y.max - d->y.min;
        p.absolute = true;
        p.x = rx > 0 ? CLAMP((int)(((int64_t)(x - d->x.min) * 65535 + rx / 2) / rx), 0, 65535) : 0;
        p.y = ry > 0 ? CLAMP((int)(((int64_t)(y - d->y.min) * 65535 + ry / 2) / ry), 0, 65535) : 0;
    }
    mouse_push(&p);
}

static void queue_interrupt(usb_dev_t *d)
{
    d->pending = ring_push(&d->intr, (uintptr_t)d->buf, d->mps, (TRB_NORMAL << 10) | (1 << 5) | (1 << 2));
    doorbell(d->slot, d->dci);
}

static void handle_transfer(const trb_t *e)
{
    int slot = e->control >> 24, ep = (e->control >> 16) & 0x1F;
    for (int i = 0; i < hc.ndevs; i++) {
        usb_dev_t *d = &hc.devs[i];
        if (d->slot != slot || d->dci != ep || d->kind == KIND_NONE)
            continue;
        int cc = completion(e);
        if (cc == CC_SUCCESS || cc == CC_SHORT) {
            int len = d->mps - (e->status & 0xFFFFFF);
            dmb();
            if (d->kind == KIND_KEYBOARD && len >= 8)
                keyboard_report(d, d->buf);
            else if (d->kind == KIND_POINTER)
                pointer_report(d, d->buf, len);
        }
        queue_interrupt(d);
        return;
    }
}

/* ---- storage: SCSI commands over the bulk-only transport --------------------------------- */

#define BOUNCE 65536

static bool bulk(usb_dev_t *d, bool in, void *buf, uint32_t len)
{
    ring_t *r = in ? &d->bin : &d->bout;
    trb_t *t = ring_push(r, (uintptr_t)buf, len, (TRB_NORMAL << 10) | (1 << 5) | (in ? 1 << 2 : 0));
    doorbell(d->slot, in ? d->dci_in : d->dci_out);
    trb_t ev;
    if (!wait_event(t, &ev, 5000))
        return false;
    int cc = completion(&ev);
    dmb();
    return cc == CC_SUCCESS || cc == CC_SHORT;
}

/* one SCSI command; data goes through the bounce buffer */
static bool scsi(usb_dev_t *d, const uint8_t *cb, int cblen, bool in, uint32_t len)
{
    uint8_t *w = d->cbw;
    memset(w, 0, 31);
    uint32_t sig = 0x43425355, tag = ++d->tag;
    memcpy(w, &sig, 4);
    memcpy(w + 4, &tag, 4);
    memcpy(w + 8, &len, 4);
    w[12] = in ? 0x80 : 0;
    w[14] = cblen;
    memcpy(w + 15, cb, cblen);
    if (!bulk(d, false, w, 31))
        return false;
    if (len && !bulk(d, in, d->bounce, len))
        return false;
    if (!bulk(d, true, d->csw, 13))
        return false;
    uint32_t csig;
    memcpy(&csig, d->csw, 4);
    return csig == 0x53425355 && d->csw[12] == 0;
}

static bool storage_read(blockdev_t *b, uint32_t lba, uint32_t count, void *buf)
{
    usb_dev_t *d = b->priv;
    uint32_t per = d->block_size / 512;         /* 512-byte sectors per block */
    uint8_t *out = buf;
    while (count) {
        uint32_t block = lba / per, skip = lba % per;
        uint32_t want = MIN(count, BOUNCE / 512 - skip);
        uint32_t nblocks = (skip + want + per - 1) / per;
        nblocks = MIN(nblocks, BOUNCE / d->block_size);
        want = MIN(want, nblocks * per - skip);
        uint8_t cb[10] = { 0x28, 0, block >> 24, block >> 16, block >> 8, block, 0, nblocks >> 8, nblocks, 0 };
        if (!scsi(d, cb, 10, true, nblocks * d->block_size))
            return false;
        memcpy(out, d->bounce + skip * 512, want * 512);
        out += want * 512;
        lba += want;
        count -= want;
    }
    return true;
}

static bool storage_write(blockdev_t *b, uint32_t lba, uint32_t count, const void *buf)
{
    usb_dev_t *d = b->priv;
    if (b->readonly || d->block_size != 512)
        return false;
    const uint8_t *in = buf;
    while (count) {
        uint32_t n = MIN(count, BOUNCE / 512);
        memcpy(d->bounce, in, n * 512);
        uint8_t cb[10] = { 0x2A, 0, lba >> 24, lba >> 16, lba >> 8, lba, 0, n >> 8, n, 0 };
        if (!scsi(d, cb, 10, false, n * 512))
            return false;
        in += n * 512;
        lba += n;
        count -= n;
    }
    return true;
}

static void ep_context(usb_dev_t *d, int dci, int type, int mps, ring_t *r)
{
    uint32_t *epc = in_ctx(d, dci + 1);
    epc[0] = 0;
    epc[1] = (3 << 1) | (type << 3) | ((uint32_t)mps << 16);
    epc[2] = (uint32_t)(uintptr_t)r->trbs | 1;
    epc[3] = (uint32_t)((uintptr_t)r->trbs >> 32);
    epc[4] = 1024;
}

static void setup_storage(usb_dev_t *d, int config, int ep_in, int ep_out, int mps)
{
    trb_t ev;
    if (!control(d, 0x00, 9, config, 0, NULL, 0))           /* SET_CONFIGURATION */
        return;
    d->dci_in = ep_in * 2 + 1;
    d->dci_out = ep_out * 2;
    ring_init(&d->bin, 32);
    ring_init(&d->bout, 32);
    memset(d->in_ctx, 0, hc.ctx_size * 33);
    int maxdci = MAX(d->dci_in, d->dci_out);
    in_ctx(d, 0)[1] = 1 | (1u << d->dci_in) | (1u << d->dci_out);
    in_ctx(d, 1)[0] = (d->speed << 20) | ((uint32_t)maxdci << 27);
    in_ctx(d, 1)[1] = d->port << 16;
    ep_context(d, d->dci_out, 2, mps, &d->bout);            /* bulk OUT */
    ep_context(d, d->dci_in, 6, mps, &d->bin);              /* bulk IN */
    if (!command((uintptr_t)d->in_ctx, (TRB_CONFIGURE_EP << 10) | (d->slot << 24), &ev))
        return;
    d->bounce = kmalloc_aligned(BOUNCE, BOUNCE);
    d->cbw = kmalloc_aligned(64, 64);
    d->csw = kmalloc_aligned(64, 64);
    d->kind = KIND_STORAGE;

    uint8_t inquiry[6] = { 0x12, 0, 0, 0, 36, 0 };
    if (!scsi(d, inquiry, 6, true, 36))
        return;
    int type = d->bounce[0] & 0x1F;
    char vendor[9], product[17];
    memcpy(vendor, d->bounce + 8, 8);
    vendor[8] = 0;
    memcpy(product, d->bounce + 16, 16);
    product[16] = 0;
    for (int i = 15; i >= 0 && product[i] == ' '; i--)
        product[i] = 0;
    uint8_t ready[6] = { 0 };
    for (int i = 0; i < 20 && !scsi(d, ready, 6, false, 0); i++) {     /* TEST UNIT READY */
        uint8_t sense[6] = { 0x03, 0, 0, 0, 18, 0 };
        scsi(d, sense, 6, true, 18);
        timer_sleep(50);
    }
    uint8_t cap[10] = { 0x25 };
    if (!scsi(d, cap, 10, true, 8))
        return;
    uint8_t *c = d->bounce;
    d->blocks = ((uint32_t)c[0] << 24 | c[1] << 16 | c[2] << 8 | c[3]) + 1;
    d->block_size = (uint32_t)c[4] << 24 | c[5] << 16 | c[6] << 8 | c[7];
    if (d->block_size != 512 && d->block_size != 2048)
        return;
    ksnprintf(d->blk.name, sizeof d->blk.name, "USB %s (%s)", type == 5 ? "CD-ROM" : "disk", product);
    strlcpy(d->name, type == 5 ? "USB CD-ROM" : "USB disk", sizeof d->name);
    d->blk.sectors = d->blocks * (d->block_size / 512);
    d->blk.readonly = type == 5;
    d->blk.read = storage_read;
    d->blk.write = storage_write;
    d->blk.priv = d;
    block_register(&d->blk);
    kprintf("usb: %s on port %d, %u blocks of %u bytes\n", d->blk.name, d->port, (unsigned)d->blocks,
            (unsigned)d->block_size);
}

/* ---- enumeration ---------------------------------------------------------------------- */

static int interval_for(usb_dev_t *d, int binterval)
{
    if (d->speed >= 3)                              /* high/super speed: 2^(b-1) microframes */
        return CLAMP(binterval - 1, 0, 15);
    int frames = MAX(binterval, 1) * 8, n = 0;      /* full/low speed: milliseconds */
    while ((2 << n) <= frames)
        n++;
    return CLAMP(n, 3, 10);
}

static void setup_device(int port, int speed)
{
    if (hc.ndevs >= MAX_USB)
        return;
    usb_dev_t *d = &hc.devs[hc.ndevs];
    memset(d, 0, sizeof *d);
    d->port = port;
    d->speed = speed;
    trb_t ev;
    if (!command(0, TRB_ENABLE_SLOT << 10, &ev))
        return;
    d->slot = ev.control >> 24;
    if (d->slot < 1 || d->slot > hc.max_slots)
        return;
    d->out_ctx = kmalloc_aligned(hc.ctx_size * 32, 4096);
    d->in_ctx = kmalloc_aligned(hc.ctx_size * 33, 4096);
    memset(d->out_ctx, 0, hc.ctx_size * 32);
    memset(d->in_ctx, 0, hc.ctx_size * 33);
    hc.dcbaa[d->slot] = (uintptr_t)d->out_ctx;
    ring_init(&d->ep0, 32);

    int mps0 = speed == 4 ? 512 : speed == 3 ? 64 : 8;
    in_ctx(d, 0)[1] = 3;                                    /* add slot + EP0 */
    in_ctx(d, 1)[0] = (speed << 20) | (1u << 27);           /* speed, one context entry */
    in_ctx(d, 1)[1] = port << 16;                           /* root hub port */
    uint32_t *ep0 = in_ctx(d, 2);
    ep0[1] = (3 << 1) | (4 << 3) | (mps0 << 16);            /* CErr 3, control, max packet */
    ep0[2] = (uint32_t)(uintptr_t)d->ep0.trbs | 1;
    ep0[3] = (uint32_t)((uintptr_t)d->ep0.trbs >> 32);
    ep0[4] = 8;
    if (!command((uintptr_t)d->in_ctx, (TRB_ADDRESS_DEV << 10) | (d->slot << 24), &ev))
        return;
    hc.ndevs++;

    uint8_t desc[512];
    if (!control(d, 0x80, 6, 0x0100, 0, desc, 8))           /* device descriptor, first 8 bytes */
        return;
    if (desc[7] && desc[7] != mps0 && speed < 4) {         /* real EP0 packet size differs */
        in_ctx(d, 0)[0] = 0;
        in_ctx(d, 0)[1] = 2;
        ep0[1] = (ep0[1] & 0xFFFF) | ((uint32_t)desc[7] << 16);
        command((uintptr_t)d->in_ctx, (TRB_EVALUATE_CTX << 10) | (d->slot << 24), &ev);
    }
    if (!control(d, 0x80, 6, 0x0200, 0, desc, 9))           /* configuration descriptor */
        return;
    int total = MIN(desc[2] | desc[3] << 8, (int)sizeof desc);
    if (!control(d, 0x80, 6, 0x0200, 0, desc, total))
        return;

    /* the first HID interface and its interrupt IN endpoint */
    int iface = -1, sub = 0, proto = 0, ep = 0, mps = 0, binterval = 10, report_len = 0;
    for (int i = 0; i + 2 <= total && desc[i] >= 2; i += desc[i]) {
        uint8_t *x = desc + i;
        if (x[1] == 4 && iface < 0 && x[5] == 3) {          /* interface, class HID */
            iface = x[2];
            sub = x[6];
            proto = x[7];
        } else if (x[1] == 4 && iface >= 0 && ep) {
            break;
        } else if (x[1] == 0x21 && iface >= 0 && x[0] >= 9) {   /* HID descriptor */
            report_len = x[7] | x[8] << 8;
        } else if (x[1] == 5 && iface >= 0 && !ep && (x[2] & 0x80) && (x[3] & 3) == 3) {
            ep = x[2] & 0x0F;
            mps = (x[4] | x[5] << 8) & 0x7FF;
            binterval = x[6];
        }
    }
    if (iface < 0 || !ep) {
        /* not a keyboard or pointer: USB storage? */
        int ms = -1, ep_in = 0, ep_out = 0, bmps = 0;
        for (int i = 0; i + 2 <= total && desc[i] >= 2; i += desc[i]) {
            uint8_t *x = desc + i;
            if (x[1] == 4) {
                if (ms >= 0 && ep_in && ep_out)
                    break;
                ms = (x[5] == 8 && x[6] == 6 && x[7] == 0x50) ? x[2] : -1;
            } else if (x[1] == 5 && ms >= 0 && (x[3] & 3) == 2) {
                if (x[2] & 0x80)
                    ep_in = x[2] & 0x0F;
                else
                    ep_out = x[2] & 0x0F;
                bmps = (x[4] | x[5] << 8) & 0x7FF;
            }
        }
        if (ms >= 0 && ep_in && ep_out)
            setup_storage(d, desc[5], ep_in, ep_out, bmps);
        return;
    }
    if (!control(d, 0x00, 9, desc[5], 0, NULL, 0))          /* SET_CONFIGURATION */
        return;

    d->iface = iface;
    if (sub == 1 && proto == 1) {
        control(d, 0x21, 0x0B, 0, iface, NULL, 0);          /* SET_PROTOCOL: boot */
        control(d, 0x21, 0x0A, 0, iface, NULL, 0);          /* SET_IDLE */
        d->kind = KIND_KEYBOARD;
        strlcpy(d->name, "USB keyboard", sizeof d->name);
    } else {
        uint8_t report[512];
        int rlen = MIN(report_len ? report_len : 256, (int)sizeof report);
        if (control(d, 0x81, 6, 0x2200, iface, report, rlen) && parse_report(d, report, rlen)) {
            d->kind = KIND_POINTER;
            strlcpy(d->name, d->x.relative ? "USB mouse" : "USB tablet", sizeof d->name);
        } else if (sub == 1 && proto == 2) {                /* boot mouse: buttons, dx, dy */
            control(d, 0x21, 0x0B, 0, iface, NULL, 0);
            d->kind = KIND_POINTER;
            d->buttons[0] = (field_t){ 0, 1, 0, 1, false, true };
            d->buttons[1] = (field_t){ 1, 1, 0, 1, false, true };
            d->buttons[2] = (field_t){ 2, 1, 0, 1, false, true };
            d->x = (field_t){ 8, 8, -127, 127, true, true };
            d->y = (field_t){ 16, 8, -127, 127, true, true };
            strlcpy(d->name, "USB mouse", sizeof d->name);
        } else {
            return;
        }
    }

    /* configure the interrupt IN endpoint */
    d->dci = ep * 2 + 1;
    d->mps = MAX(mps, 8);
    d->buf = kmalloc_aligned(MAX(d->mps, 64), 64);
    ring_init(&d->intr, 16);
    memset(d->in_ctx, 0, hc.ctx_size * 33);
    in_ctx(d, 0)[1] = 1 | (1u << d->dci);
    in_ctx(d, 1)[0] = (speed << 20) | ((uint32_t)d->dci << 27);
    in_ctx(d, 1)[1] = port << 16;
    uint32_t *epc = in_ctx(d, d->dci + 1);
    epc[0] = interval_for(d, binterval) << 16;
    epc[1] = (3 << 1) | (7 << 3) | ((uint32_t)d->mps << 16);   /* CErr 3, interrupt IN */
    epc[2] = (uint32_t)(uintptr_t)d->intr.trbs | 1;
    epc[3] = (uint32_t)((uintptr_t)d->intr.trbs >> 32);
    epc[4] = d->mps | ((uint32_t)d->mps << 16);
    if (!command((uintptr_t)d->in_ctx, (TRB_CONFIGURE_EP << 10) | (d->slot << 24), &ev)) {
        d->kind = KIND_NONE;
        return;
    }
    queue_interrupt(d);
    hc.nhid++;
    kprintf("usb: %s on port %d (slot %d)\n", d->name, port, d->slot);
}

static void take_ownership(void)
{
    uint32_t off = (rd32(hc.base + CAP_HCC1) >> 16) << 2;
    for (int n = 0; off && n < 32; n++) {
        uintptr_t cap = hc.base + off;
        uint32_t v = rd32(cap);
        if ((v & 0xFF) == 1) {                      /* USB legacy support */
            wr32(cap, v | (1 << 24));               /* OS owned */
            wait_for(cap, 1 << 16, 0, 200);         /* until the BIOS lets go */
            return;
        }
        uint32_t next = (v >> 8) & 0xFF;
        if (!next)
            return;
        off += next << 2;
    }
}

int xhci_init(void)
{
    for (int i = 0; i < pci_count() && !hc.pci; i++) {
        pci_dev_t *p = pci_get(i);
        if (p->class_code == 0x0C && p->subclass == 0x03 && p->prog_if == 0x30 && p->bar[0])
            hc.pci = p;
    }
    if (!hc.pci)
        return 0;
    hc.base = hc.pci->bar[0];
    hc.op = hc.base + mmio_read8(hc.base + CAP_LENGTH);
    hc.rt = hc.base + (rd32(hc.base + CAP_RTSOFF) & ~0x1Fu);
    hc.db = hc.base + (rd32(hc.base + CAP_DBOFF) & ~0x3u);
    uint32_t hcs1 = rd32(hc.base + CAP_HCS1), hcs2 = rd32(hc.base + CAP_HCS2);
    hc.max_slots = MIN(hcs1 & 0xFF, 16);
    hc.max_ports = (hcs1 >> 24) & 0xFF;
    hc.ctx_size = (rd32(hc.base + CAP_HCC1) & 4) ? 64 : 32;

    take_ownership();
    wr32(hc.op + OP_USBCMD, rd32(hc.op + OP_USBCMD) & ~1u);      /* stop */
    wait_for(hc.op + OP_USBSTS, 1, 1, 100);
    wr32(hc.op + OP_USBCMD, 2);                                  /* reset */
    if (!wait_for(hc.op + OP_USBCMD, 2, 0, 1000) || !wait_for(hc.op + OP_USBSTS, 1 << 11, 0, 1000)) {
        kprintf("xhci: reset failed\n");
        return 0;
    }
    wr32(hc.op + OP_CONFIG, hc.max_slots);

    hc.dcbaa = kmalloc_aligned(256 * 8, 64);
    memset(hc.dcbaa, 0, 256 * 8);
    int scratch = ((hcs2 >> 27) & 0x1F) | (((hcs2 >> 21) & 0x1F) << 5);
    if (scratch) {
        uint32_t page = (rd32(hc.op + OP_PAGESIZE) & 0xFFFF) << 12;
        uint64_t *arr = kmalloc_aligned(scratch * 8, 64);
        for (int i = 0; i < scratch; i++) {
            void *pg = kmalloc_aligned(page, page);
            memset(pg, 0, page);
            arr[i] = (uintptr_t)pg;
        }
        hc.dcbaa[0] = (uintptr_t)arr;
    }
    wr64(hc.op + OP_DCBAAP, (uintptr_t)hc.dcbaa);

    ring_init(&hc.cmd, 32);
    wr64(hc.op + OP_CRCR, (uintptr_t)hc.cmd.trbs | 1);

    hc.evt = kmalloc_aligned(EVT_SIZE * sizeof(trb_t), 64);
    memset(hc.evt, 0, EVT_SIZE * sizeof(trb_t));
    uint64_t *erst = kmalloc_aligned(16, 64);
    erst[0] = (uintptr_t)hc.evt;
    erst[1] = EVT_SIZE;
    hc.evt_idx = 0;
    hc.evt_cycle = 1;
    wr32(hc.rt + IR0_ERSTSZ, 1);
    wr64(hc.rt + IR0_ERDP, (uintptr_t)hc.evt);
    wr64(hc.rt + IR0_ERSTBA, (uintptr_t)erst);
    wr32(hc.rt + IR0_IMAN, 0);                                   /* polled */
    hc.dma = kmalloc_aligned(512, 64);

    wr32(hc.op + OP_USBCMD, 1);                                  /* run */
    wait_for(hc.op + OP_USBSTS, 1, 0, 100);
    timer_sleep(20);

    for (int port = 1; port <= hc.max_ports; port++) {
        uintptr_t reg = hc.op + OP_PORTSC(port);
        uint32_t sc = rd32(reg);
        if (!(sc & PORT_CCS))
            continue;
        if (!(sc & PORT_PED)) {                                  /* USB 2 port: reset it */
            wr32(reg, PORT_PP | PORT_PR);
            wait_for(reg, PORT_PRC, PORT_PRC, 500);
            timer_sleep(10);
        }
        sc = rd32(reg);
        wr32(reg, PORT_PP | (sc & PORT_CHANGES));                /* acknowledge changes */
        if (sc & PORT_PED)
            setup_device(port, (sc >> 10) & 0xF);
    }

    hc.desc[0] = 0;
    for (int i = 0; i < hc.ndevs; i++) {
        if (hc.devs[i].kind == KIND_NONE || hc.devs[i].kind == KIND_STORAGE)
            continue;
        if (hc.desc[0])
            strlcpy(hc.desc + strlen(hc.desc), ", ", sizeof hc.desc - strlen(hc.desc));
        strlcpy(hc.desc + strlen(hc.desc), hc.devs[i].name, sizeof hc.desc - strlen(hc.desc));
    }
    return hc.nhid;
}

const char *xhci_describe(void) { return hc.desc; }

void xhci_poll(void)
{
    if (!hc.pci)
        return;
    trb_t ev;
    while (next_event(&ev))
        if (((ev.control >> 10) & 0x3F) == TRB_TRANSFER_EVENT)
            handle_transfer(&ev);
    /* USB keyboards don't repeat keys by themselves */
    uint32_t now = timer_ms();
    for (int i = 0; i < hc.ndevs; i++) {
        usb_dev_t *d = &hc.devs[i];
        if (d->kind == KIND_KEYBOARD && d->repeat_usage && (int32_t)(now - d->repeat_at) >= 0) {
            send_scancode(usage_to_scancode[d->repeat_usage], false);
            d->repeat_at = now + 40;
        }
    }
}
