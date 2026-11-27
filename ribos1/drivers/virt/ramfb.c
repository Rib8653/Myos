/* RibOS 1.0 - QEMU "ramfb" display.
 * The framebuffer is ordinary RAM: we tell QEMU where it is by writing a
 * small configuration record to the "etc/ramfb" item of the fw_cfg device,
 * using fw_cfg's DMA interface. All fw_cfg fields are big-endian. */
#include "virt.h"

#define FW_CFG_SIGNATURE 0x0000
#define FW_CFG_ID        0x0001
#define FW_CFG_FILE_DIR  0x0019
#define DMA_CTL_ERROR    0x01
#define DMA_CTL_SELECT   0x08
#define DMA_CTL_WRITE    0x10

typedef struct {
    uint32_t control, length;
    uint64_t address;
} __attribute__((packed)) fw_cfg_dma_t;

typedef struct {
    uint64_t addr;
    uint32_t fourcc, flags, width, height, stride;
} __attribute__((packed)) ramfb_cfg_t;

static void select_item(uint16_t key) { mmio_write16(plat.fwcfg + 8, __builtin_bswap16(key)); }

static void read_bytes(void *buf, size_t n)
{
    uint8_t *p = buf;
    for (size_t i = 0; i < n; i++)
        p[i] = mmio_read8(plat.fwcfg);
}

static bool find_file(const char *name, uint16_t *key)
{
    select_item(FW_CFG_FILE_DIR);
    uint32_t count;
    read_bytes(&count, 4);
    count = __builtin_bswap32(count);
    for (uint32_t i = 0; i < count && i < 1024; i++) {
        struct { uint32_t size; uint16_t select, reserved; char name[56]; } __attribute__((packed)) f;
        read_bytes(&f, sizeof f);
        f.name[55] = 0;
        if (!strcmp(f.name, name)) {
            *key = __builtin_bswap16(f.select);
            return true;
        }
    }
    return false;
}

static bool dma_write(uint16_t key, void *data, uint32_t len)
{
    static fw_cfg_dma_t dma __attribute__((aligned(16)));
    dma.control = __builtin_bswap32(((uint32_t)key << 16) | DMA_CTL_SELECT | DMA_CTL_WRITE);
    dma.length = __builtin_bswap32(len);
    dma.address = __builtin_bswap64((uintptr_t)data);
    dsb();
    uint64_t a = (uintptr_t)&dma;
    mmio_write32(plat.fwcfg + 16, __builtin_bswap32((uint32_t)(a >> 32)));
    mmio_write32(plat.fwcfg + 20, __builtin_bswap32((uint32_t)a));     /* starts the transfer */
    for (int i = 0; i < 1000000; i++) {
        dmb();
        uint32_t ctl = __builtin_bswap32(*(volatile uint32_t *)&dma.control);
        if (!(ctl & ~DMA_CTL_ERROR))
            return !(ctl & DMA_CTL_ERROR);
    }
    return false;
}

bool ramfb_init(fb_info_t *fb, int width, int height)
{
    if (!plat.fwcfg)
        return false;
    char sig[4];
    select_item(FW_CFG_SIGNATURE);
    read_bytes(sig, 4);
    if (memcmp(sig, "QEMU", 4))
        return false;
    uint32_t features;
    select_item(FW_CFG_ID);
    read_bytes(&features, 4);
    if (!(features & 2))
        return false;               /* no DMA interface */
    uint16_t key;
    if (!find_file("etc/ramfb", &key))
        return false;               /* QEMU was started without -device ramfb */

    size_t size = (size_t)width * height * 4;
    uint8_t *mem = kmalloc_aligned(size, 4096);
    if (!mem)
        return false;
    memset(mem, 0, size);
    static ramfb_cfg_t cfg __attribute__((aligned(16)));
    cfg.addr = __builtin_bswap64((uintptr_t)mem);
    cfg.fourcc = __builtin_bswap32(0x34325258);   /* DRM_FORMAT_XRGB8888 "XR24" */
    cfg.flags = 0;
    cfg.width = __builtin_bswap32(width);
    cfg.height = __builtin_bswap32(height);
    cfg.stride = __builtin_bswap32(width * 4);
    if (!dma_write(key, &cfg, sizeof cfg))
        return false;

    fb->addr = (uintptr_t)mem;
    fb->width = width;
    fb->height = height;
    fb->pitch = width * 4;
    fb->bpp = 32;
    fb->driver = "QEMU ramfb (framebuffer in RAM)";
    return true;
}
