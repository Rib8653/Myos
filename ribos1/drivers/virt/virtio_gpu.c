/* RibOS - virtio GPU (2D): the display UTM gives virtual machines.
 * We draw into a framebuffer in RAM and, after each change, ask the device
 * to copy the changed rectangle to its resource and show it. */
#include "virt.h"

#define CMD_RESOURCE_CREATE_2D      0x0101
#define CMD_SET_SCANOUT             0x0103
#define CMD_RESOURCE_FLUSH          0x0104
#define CMD_TRANSFER_TO_HOST_2D     0x0105
#define CMD_RESOURCE_ATTACH_BACKING 0x0106
#define RESP_OK_NODATA              0x1100
#define FORMAT_B8G8R8X8             2       /* memory bytes B, G, R, X: our 0x00RRGGBB */
static uint32_t resource_id = 1;            /* a new one for each screen size */
#define RESOURCE_ID resource_id

typedef struct { uint32_t type, flags; uint64_t fence; uint32_t ctx, ring; } __attribute__((packed)) hdr_t;
typedef struct { uint32_t x, y, w, h; } __attribute__((packed)) rect_t;

typedef struct { hdr_t hdr; uint32_t id, format, width, height; } __attribute__((packed)) create_2d_t;
typedef struct { hdr_t hdr; uint32_t id, count; uint64_t addr; uint32_t length, pad; } __attribute__((packed)) attach_t;
typedef struct { hdr_t hdr; rect_t r; uint32_t scanout, id; } __attribute__((packed)) scanout_t;
typedef struct { hdr_t hdr; rect_t r; uint64_t offset; uint32_t id, pad; } __attribute__((packed)) transfer_t;
typedef struct { hdr_t hdr; rect_t r; uint32_t id, pad; } __attribute__((packed)) flush_t;

static struct {
    virtio_dev_t *dev;
    virtq_t q;
    uint8_t *req;               /* 2 request slots of 256 bytes */
    hdr_t *resp;                /* 2 responses */
    uint32_t width, height;
    bool ready;
} gpu;

/* Submit up to two commands at once and wait for both. */
static bool submit(const void *a, size_t alen, const void *b, size_t blen)
{
    const void *cmds[2] = { a, b };
    size_t lens[2] = { alen, blen };
    int n = b ? 2 : 1;
    for (int i = 0; i < n; i++) {
        memcpy(gpu.req + i * 256, cmds[i], lens[i]);
        gpu.resp[i].type = 0;
        vq_desc_t *d = &gpu.q.desc[i * 2];
        d[0].addr = (uintptr_t)(gpu.req + i * 256);
        d[0].len = lens[i];
        d[0].flags = VQ_DESC_NEXT;
        d[0].next = i * 2 + 1;
        d[1].addr = (uintptr_t)&gpu.resp[i];
        d[1].len = sizeof(hdr_t);
        d[1].flags = VQ_DESC_WRITE;
        virtq_push(&gpu.q, i * 2);
    }
    virtq_notify(gpu.dev, &gpu.q);
    uint32_t start = timer_ms(), id, len;
    for (int done = 0; done < n;) {
        if (virtq_pop(&gpu.q, &id, &len))
            done++;
        else if (timer_ms() - start > 2000)
            return false;
    }
    dmb();
    for (int i = 0; i < n; i++)
        if (gpu.resp[i].type != RESP_OK_NODATA)
            return false;
    return true;
}

bool virtio_gpu_mode(fb_info_t *fb, int width, int height)
{
    if (!gpu.dev)
        return false;
    if (gpu.ready)
        resource_id++;
    gpu.width = width;
    gpu.height = height;

    size_t size = (size_t)width * height * 4;
    uint8_t *mem = kmalloc_aligned(size, 4096);
    if (!mem)
        return false;
    memset(mem, 0, size);

    create_2d_t c = { { .type = CMD_RESOURCE_CREATE_2D }, RESOURCE_ID, FORMAT_B8G8R8X8, width, height };
    attach_t a = { { .type = CMD_RESOURCE_ATTACH_BACKING }, RESOURCE_ID, 1, (uintptr_t)mem, size, 0 };
    scanout_t s = { { .type = CMD_SET_SCANOUT }, { 0, 0, width, height }, 0, RESOURCE_ID };
    if (!submit(&c, sizeof c, &a, sizeof a) || !submit(&s, sizeof s, NULL, 0)) {
        kprintf("virtio-gpu: set-up failed\n");
        return false;
    }
    gpu.ready = true;
    fb->addr = (uintptr_t)mem;
    fb->width = width;
    fb->height = height;
    fb->pitch = width * 4;
    fb->bpp = 32;
    fb->driver = "virtio GPU";
    return true;
}

bool virtio_gpu_init(virtio_dev_t *d, fb_info_t *fb, int width, int height)
{
    if (!virtio_start(d, 0) || !virtq_init(d, &gpu.q, 0, 8))
        return false;
    gpu.dev = d;
    gpu.req = kmalloc_aligned(512, 64);
    gpu.resp = kmalloc_aligned(2 * sizeof(hdr_t), 64);
    virtio_ready(d);
    return virtio_gpu_mode(fb, width, height);
}

void virtio_gpu_flush(int x, int y, int w, int h)
{
    if (!gpu.ready)
        return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)gpu.width) w = gpu.width - x;
    if (y + h > (int)gpu.height) h = gpu.height - y;
    if (w <= 0 || h <= 0)
        return;
    rect_t r = { x, y, w, h };
    transfer_t t = { { .type = CMD_TRANSFER_TO_HOST_2D }, r, (uint64_t)y * gpu.width * 4 + x * 4, RESOURCE_ID, 0 };
    flush_t f = { { .type = CMD_RESOURCE_FLUSH }, r, RESOURCE_ID, 0 };
    submit(&t, sizeof t, &f, sizeof f);
}
