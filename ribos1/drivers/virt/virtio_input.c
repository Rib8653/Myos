/* RibOS - virtio keyboards, mice and tablets. They report Linux input
 * events; key codes 1-88 match PC scan codes, so the PC keymap is reused. */
#include "virt.h"

#define NEVENTS 64
#define EV_SYN 0
#define EV_KEY 1
#define EV_REL 2
#define EV_ABS 3
#define CFG_SELECT 0
#define CFG_SUBSEL 1
#define CFG_SIZE   2
#define CFG_DATA   8
#define CFG_ID_NAME  0x01
#define CFG_ABS_INFO 0x12

typedef struct { uint16_t type, code; uint32_t value; } __attribute__((packed)) vin_event_t;

typedef struct {
    virtio_dev_t *dev;
    virtq_t q;
    vin_event_t *events;
    int buttons, dx, dy;
    int x, y;                      /* 0..65535 */
    int abs_min[2], abs_max[2];
    bool moved, has_abs;
} vinput_t;

#define MAX_INPUT 4
static vinput_t inputs[MAX_INPUT];
static int ninputs;

/* Linux key codes above 88 that correspond to E0-prefixed PC scan codes */
static const struct { uint16_t code; uint8_t sc; } extended_keys[] = {
    { 96, 0x1C }, { 97, 0x1D }, { 98, 0x35 }, { 100, 0x38 }, { 102, 0x47 }, { 103, 0x48 },
    { 104, 0x49 }, { 105, 0x4B }, { 106, 0x4D }, { 107, 0x4F }, { 108, 0x50 }, { 109, 0x51 },
    { 110, 0x52 }, { 111, 0x53 }, { 125, 0x5B }, { 126, 0x5C }, { 127, 0x5D },
};

static void config_select(virtio_dev_t *d, uint8_t sel, uint8_t sub)
{
    virtio_cfg_write8(d, CFG_SELECT, sel);
    virtio_cfg_write8(d, CFG_SUBSEL, sub);
}

static void key_event(vinput_t *in, uint16_t code, uint32_t value)
{
    bool release = value == 0;
    if (code >= 0x110 && code <= 0x112) {          /* BTN_LEFT, BTN_RIGHT, BTN_MIDDLE */
        int bit = code == 0x110 ? MOUSE_LEFT : code == 0x111 ? MOUSE_RIGHT : MOUSE_MIDDLE;
        in->buttons = release ? in->buttons & ~bit : in->buttons | bit;
        in->moved = true;
        return;
    }
    if (code == 0x14A) {                            /* BTN_TOUCH */
        in->buttons = release ? in->buttons & ~MOUSE_LEFT : in->buttons | MOUSE_LEFT;
        in->moved = true;
        return;
    }
    if (code >= 1 && code <= 88) {
        input_scancode(code, release, false);
        return;
    }
    for (size_t i = 0; i < ARRAY_SIZE(extended_keys); i++)
        if (extended_keys[i].code == code)
            input_scancode(extended_keys[i].sc, release, true);
}

static void handle(vinput_t *in, vin_event_t *e)
{
    switch (e->type) {
    case EV_KEY:
        key_event(in, e->code, e->value);
        break;
    case EV_REL:
        if (e->code == 0) in->dx += (int32_t)e->value;
        if (e->code == 1) in->dy += (int32_t)e->value;
        in->moved = true;
        break;
    case EV_ABS:
        if (e->code <= 1) {
            int range = in->abs_max[e->code] - in->abs_min[e->code];
            int v = ((int32_t)e->value - in->abs_min[e->code]);
            v = range > 0 ? (int)(((int64_t)v * 65535 + range / 2) / range) : 0;
            if (e->code == 0) in->x = CLAMP(v, 0, 65535);
            else in->y = CLAMP(v, 0, 65535);
            in->has_abs = true;
            in->moved = true;
        }
        break;
    case EV_SYN:
        if (in->moved) {
            mouse_packet_t p = { .dx = in->dx, .dy = in->dy, .buttons = in->buttons,
                                 .absolute = in->has_abs, .x = in->x, .y = in->y };
            mouse_push(&p);
            in->dx = in->dy = 0;
            in->moved = false;
        }
        break;
    }
}

bool virtio_input_init(virtio_dev_t *d, char *name, size_t n)
{
    if (ninputs >= MAX_INPUT || !virtio_start(d, 0))
        return false;
    vinput_t *in = &inputs[ninputs];
    memset(in, 0, sizeof *in);
    in->dev = d;

    config_select(d, CFG_ID_NAME, 0);
    int len = MIN(virtio_cfg_read8(d, CFG_SIZE), (int)n - 1);
    for (int i = 0; i < len; i++)
        name[i] = virtio_cfg_read8(d, CFG_DATA + i);
    name[len] = 0;
    for (int axis = 0; axis < 2; axis++) {
        config_select(d, CFG_ABS_INFO, axis);
        if (virtio_cfg_read8(d, CFG_SIZE)) {
            in->abs_min[axis] = (int32_t)virtio_cfg_read32(d, CFG_DATA);
            in->abs_max[axis] = (int32_t)virtio_cfg_read32(d, CFG_DATA + 4);
        } else {
            in->abs_max[axis] = 32767;
        }
    }

    if (!virtq_init(d, &in->q, 0, NEVENTS))
        return false;
    in->events = kmalloc_aligned(sizeof(vin_event_t) * in->q.num, 64);
    for (int i = 0; i < in->q.num; i++) {
        in->q.desc[i].addr = (uintptr_t)&in->events[i];
        in->q.desc[i].len = sizeof(vin_event_t);
        in->q.desc[i].flags = VQ_DESC_WRITE;
        virtq_push(&in->q, i);
    }
    virtio_ready(d);
    virtq_notify(d, &in->q);
    ninputs++;
    kprintf("input: %s\n", name);
    return true;
}

void virtio_input_poll(void)
{
    for (int i = 0; i < ninputs; i++) {
        vinput_t *in = &inputs[i];
        uint32_t id, len;
        bool any = false;
        while (virtq_pop(&in->q, &id, &len)) {
            if (id < in->q.num)
                handle(in, &in->events[id]);
            virtq_push(&in->q, id);
            any = true;
        }
        if (any)
            virtq_notify(in->dev, &in->q);
    }
}
