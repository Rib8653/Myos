/* RibOS - Intel High Definition Audio: the sound card QEMU and UTM offer
 * (QEMU: -device intel-hda -device hda-output).
 *
 * The controller talks to its codec through two rings in memory: commands
 * go out on the CORB, answers come back on the RIRB. At start-up RibOS finds
 * the codec's audio function, a DAC (digital-to-analogue converter) and an
 * output pin that can reach it, turns them on and unmutes them. Sound then
 * plays from one output stream: a ring buffer in memory, described by a
 * buffer descriptor list, that the controller reads round and round.
 * sound_write puts samples ahead of where it is playing; sound_poll keeps
 * silence behind them so an empty ring plays nothing rather than the past.
 * Everything plays as 48 kHz, 16-bit stereo. */
#include "virt.h"

#define RING_FRAMES  (48000 / 2 * 3)          /* 1.5 seconds */
#define RING_BYTES   (RING_FRAMES * 4)
#define NBDL         8
#define CORB_N       256
#define RIRB_N       256

/* controller registers */
#define GCAP     0x00
#define GCTL     0x08
#define STATESTS 0x0E
#define INTCTL   0x20
#define CORBLBASE 0x40
#define CORBUBASE 0x44
#define CORBWP   0x48
#define CORBRP   0x4A
#define CORBCTL  0x4C
#define CORBSIZE 0x4E
#define RIRBLBASE 0x50
#define RIRBUBASE 0x54
#define RIRBWP   0x58
#define RINTCNT  0x5A
#define RIRBCTL  0x5C
#define RIRBSTS  0x5D
#define RIRBSIZE 0x5E
/* stream descriptor registers, from the stream's base */
#define SD_CTL   0x00
#define SD_STS   0x03
#define SD_LPIB  0x04
#define SD_CBL   0x08
#define SD_LVI   0x0C
#define SD_FMT   0x12
#define SD_BDPL  0x18
#define SD_BDPU  0x1C

static struct {
    bool ok;
    uintptr_t base, sd;                     /* registers; the output stream's */
    uint32_t *corb;
    uint64_t *rirb;
    uint16_t rirb_rp;
    int codec;
    uint8_t *ring;
    struct { uint64_t addr; uint32_t len, ioc; } *bdl;
    uint32_t last_lpib;
    uint64_t played, written;               /* frames, since the start */
    int volume;                             /* 0..100 */
    char name[64];
} hda;

static inline uint8_t r8(int o) { return *(volatile uint8_t *)(hda.base + o); }
static inline uint16_t r16(int o) { return *(volatile uint16_t *)(hda.base + o); }
static inline uint32_t r32(int o) { return *(volatile uint32_t *)(hda.base + o); }
static inline void w8(int o, uint8_t v) { *(volatile uint8_t *)(hda.base + o) = v; }
static inline void w16(int o, uint16_t v) { *(volatile uint16_t *)(hda.base + o) = v; }
static inline void w32(int o, uint32_t v) { *(volatile uint32_t *)(hda.base + o) = v; }

static bool wait_for(int reg, uint32_t mask, uint32_t want, int bytes)
{
    for (uint32_t start = timer_ms(); timer_ms() - start < 200;) {
        uint32_t v = bytes == 1 ? r8(reg) : bytes == 2 ? r16(reg) : r32(reg);
        if ((v & mask) == want)
            return true;
    }
    return false;
}

/* one verb to the codec, and its answer */
static bool verb(int nid, uint32_t cmd, uint32_t *answer)
{
    uint32_t v = (uint32_t)hda.codec << 28 | (uint32_t)nid << 20 | cmd;
    uint16_t wp = (r16(CORBWP) + 1) % CORB_N;
    hda.corb[wp] = v;
    dmb();
    w16(CORBWP, wp);
    for (uint32_t start = timer_ms(); timer_ms() - start < 100;) {
        uint16_t rp = r16(RIRBWP) & 0xFF;
        if (rp != hda.rirb_rp) {
            hda.rirb_rp = (hda.rirb_rp + 1) % RIRB_N;
            dmb();
            if (answer)
                *answer = (uint32_t)hda.rirb[hda.rirb_rp];
            w8(RIRBSTS, 0x05);              /* acknowledge, or the controller waits */
            return true;
        }
    }
    return false;
}

static uint32_t param(int nid, int p)
{
    uint32_t v = 0;
    verb(nid, 0xF0000 | p, &v);              /* GET_PARAMETER */
    return v;
}

/* the first entry of a widget's connection list */
static int first_connection(int nid)
{
    uint32_t len = param(nid, 0x0E) & 0x7F, v = 0;
    if (!len)
        return -1;
    verb(nid, 0xF0200, &v);                 /* GET_CONNECTION_LIST, entries 0-3 */
    return v & 0xFF;
}

static void unmute_out(int nid)
{
    uint32_t caps = param(nid, 0x12);       /* output amplifier capabilities */
    int gain = (caps >> 8) & 0x7F;          /* "offset": 0 dB */
    if (!gain)
        gain = caps & 0x7F;
    verb(nid, 0x3B000 | gain, NULL);        /* SET_AMP: output, left and right, unmuted */
}

static bool setup_codec(void)
{
    int nodes = param(0, 0x04), start = (nodes >> 16) & 0xFF, n = nodes & 0xFF;
    int afg = -1;
    for (int i = 0; i < n && afg < 0; i++)
        if ((param(start + i, 0x05) & 0xFF) == 1)       /* an audio function group */
            afg = start + i;
    if (afg < 0)
        return false;
    verb(afg, 0x70500, NULL);                           /* power: D0 */
    int wn = param(afg, 0x04), wstart = (wn >> 16) & 0xFF, wcount = wn & 0xFF;
    int dac = -1, pin = -1;
    for (int i = 0; i < wcount; i++) {
        int nid = wstart + i;
        uint32_t caps = param(nid, 0x09), type = (caps >> 20) & 0xF;
        if (type == 0 && dac < 0)
            dac = nid;                                  /* an audio output */
        if (type == 4 && (param(nid, 0x0C) & 0x10) && pin < 0)
            pin = nid;                                  /* a pin that can output */
    }
    if (dac < 0 || pin < 0)
        return false;
    /* the pin: on, output enabled, headphone amp, EAPD, first connection, unmuted */
    verb(pin, 0x70500, NULL);
    verb(pin, 0x707C0, NULL);
    verb(pin, 0x70C02, NULL);
    verb(pin, 0x70100, NULL);
    unmute_out(pin);
    int via = first_connection(pin);
    if (via >= 0 && via != dac) {                       /* a mixer or selector in between */
        verb(via, 0x70500, NULL);
        unmute_out(via);
        verb(via, 0x37000 | 0x7F, NULL);                /* its inputs too, at full */
    }
    /* the DAC: on, stream 1 channel 0, 48 kHz 16-bit stereo, unmuted */
    verb(dac, 0x70500, NULL);
    verb(dac, 0x70610, NULL);
    verb(dac, 0x20011, NULL);
    unmute_out(dac);
    ksnprintf(hda.name, sizeof hda.name, "HD Audio, codec %d (DAC %d, pin %d)", hda.codec, dac, pin);
    return true;
}

bool hda_init(void)
{
    pci_dev_t *d = NULL;
    for (int i = 0; i < pci_count() && !d; i++) {
        pci_dev_t *p = pci_get(i);
        if (p->class_code == 0x04 && p->subclass == 0x03)
            d = p;
    }
    if (!d || !d->bar[0])
        return false;
    pci_write16(d, 0x04, pci_read16(d, 0x04) | 0x06);   /* memory and bus master */
    hda.base = (uintptr_t)d->bar[0];
    /* reset the controller */
    w32(GCTL, r32(GCTL) & ~1u);
    if (!wait_for(GCTL, 1, 0, 4))
        return false;
    w32(GCTL, r32(GCTL) | 1);
    if (!wait_for(GCTL, 1, 1, 4))
        return false;
    uint32_t start = timer_ms();
    while (!r16(STATESTS) && timer_ms() - start < 100)
        ;
    uint16_t codecs = r16(STATESTS);
    if (!codecs)
        return false;
    while (!(codecs & (1 << hda.codec)))
        hda.codec++;
    /* the command rings */
    hda.corb = kmalloc_aligned(CORB_N * 4, 128);
    hda.rirb = kmalloc_aligned(RIRB_N * 8, 128);
    memset(hda.corb, 0, CORB_N * 4);
    memset(hda.rirb, 0, RIRB_N * 8);
    w8(CORBCTL, 0);
    w8(RIRBCTL, 0);
    wait_for(CORBCTL, 2, 0, 1);
    w32(CORBLBASE, (uint32_t)(uintptr_t)hda.corb);
    w32(CORBUBASE, (uint32_t)((uint64_t)(uintptr_t)hda.corb >> 32));
    w8(CORBSIZE, 2);                                     /* 256 entries */
    w16(CORBRP, 0x8000);                                 /* reset the read pointer */
    wait_for(CORBRP, 0x8000, 0x8000, 2);
    w16(CORBRP, 0);
    wait_for(CORBRP, 0x8000, 0, 2);
    w16(CORBWP, 0);
    w32(RIRBLBASE, (uint32_t)(uintptr_t)hda.rirb);
    w32(RIRBUBASE, (uint32_t)((uint64_t)(uintptr_t)hda.rirb >> 32));
    w8(RIRBSIZE, 2);
    w16(RIRBWP, 0x8000);
    w16(RINTCNT, 0xFF);
    hda.rirb_rp = 0;
    w8(CORBCTL, 2);
    w8(RIRBCTL, 2);
    if (!setup_codec()) {
        kprintf("hda: no usable output on codec %d\n", hda.codec);
        return false;
    }
    /* the first output stream */
    int iss = (r16(GCAP) >> 8) & 0xF;
    hda.sd = hda.base + 0x80 + 0x20 * iss;
    volatile uint8_t *sd = (volatile uint8_t *)hda.sd;
    sd[SD_CTL] = 1;                                      /* stream reset */
    for (start = timer_ms(); !(sd[SD_CTL] & 1) && timer_ms() - start < 50;)
        ;
    sd[SD_CTL] = 0;
    for (start = timer_ms(); (sd[SD_CTL] & 1) && timer_ms() - start < 50;)
        ;
    hda.ring = kmalloc_aligned(RING_BYTES, 128);
    hda.bdl = kmalloc_aligned(NBDL * 16, 128);
    memset(hda.ring, 0, RING_BYTES);
    for (int i = 0; i < NBDL; i++) {
        hda.bdl[i].addr = (uintptr_t)hda.ring + (uint64_t)i * (RING_BYTES / NBDL);
        hda.bdl[i].len = RING_BYTES / NBDL;
        hda.bdl[i].ioc = 0;
    }
    dmb();
    *(volatile uint32_t *)(hda.sd + SD_BDPL) = (uint32_t)(uintptr_t)hda.bdl;
    *(volatile uint32_t *)(hda.sd + SD_BDPU) = (uint32_t)((uint64_t)(uintptr_t)hda.bdl >> 32);
    *(volatile uint32_t *)(hda.sd + SD_CBL) = RING_BYTES;
    *(volatile uint16_t *)(hda.sd + SD_LVI) = NBDL - 1;
    *(volatile uint16_t *)(hda.sd + SD_FMT) = 0x0011;    /* 48 kHz, 16 bits, 2 channels */
    sd[SD_CTL + 2] = 1 << 4;                             /* stream number 1 */
    sd[SD_STS] = 0x1C;
    sd[SD_CTL] = 2;                                      /* run */
    hda.volume = 80;
    hda.ok = true;
    kprintf("hda: %s, %u Hz\n", hda.name, 48000);
    return true;
}

bool sound_present(void) { return hda.ok; }
const char *sound_name(void) { return hda.ok ? hda.name : "none"; }
int sound_volume(void) { return hda.volume; }
void sound_set_volume(int v) { hda.volume = CLAMP(v, 0, 100); }

/* how far the controller has played, and silence behind what was written */
void sound_poll(void)
{
    if (!hda.ok)
        return;
    uint32_t lpib = *(volatile uint32_t *)(hda.sd + SD_LPIB) % RING_BYTES;
    uint32_t moved = (lpib + RING_BYTES - hda.last_lpib) % RING_BYTES;
    hda.last_lpib = lpib;
    hda.played += moved / 4;
    if (hda.written < hda.played) {
        /* it played past the end of the sound: what lies ahead must be quiet */
        uint64_t from = hda.played;
        for (uint64_t f = from; f < from + RING_FRAMES / 2; f++)
            ((uint32_t *)hda.ring)[f % RING_FRAMES] = 0;
        hda.written = hda.played;
    }
}

/* frames that can be queued now */
int sound_space(void)
{
    if (!hda.ok)
        return 0;
    sound_poll();
    uint64_t ahead = hda.written - hda.played;
    return (int)(RING_FRAMES - 4800 - MIN(ahead, (uint64_t)RING_FRAMES - 4800));
}

/* frames queued but not yet played */
int sound_queued(void)
{
    if (!hda.ok)
        return 0;
    sound_poll();
    return (int)(hda.written - hda.played);
}

/* queue stereo 16-bit frames; returns how many were taken */
int sound_write(const int16_t *frames, int n)
{
    if (!hda.ok || n <= 0)
        return 0;
    int room = sound_space();
    n = MIN(n, room);
    if (hda.written < hda.played + 2400)
        hda.written = hda.played + 2400;             /* start a little ahead of the play position */
    int16_t *ring = (int16_t *)hda.ring;
    for (int i = 0; i < n; i++) {
        uint32_t at = (uint32_t)((hda.written + i) % RING_FRAMES);
        ring[at * 2] = (int16_t)(frames[i * 2] * hda.volume / 100);
        ring[at * 2 + 1] = (int16_t)(frames[i * 2 + 1] * hda.volume / 100);
    }
    dmb();
    hda.written += n;
    /* the next stretch quiet, in case nothing more comes */
    for (int i = 0; i < 2400; i++)
        ((uint32_t *)hda.ring)[(hda.written + i) % RING_FRAMES] = 0;
    return n;
}

/* stop: whatever was queued is dropped */
void sound_stop(void)
{
    if (!hda.ok)
        return;
    sound_poll();
    for (int i = 0; i < RING_FRAMES; i++)
        ((uint32_t *)hda.ring)[i] = 0;
    hda.written = hda.played;
}
