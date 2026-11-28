/* RibOS - starting from UEFI firmware.
 *
 * efi_entry (boot.S) relocates the kernel and calls efi_main(). We collect
 * what we need while the firmware's services still work: a linear
 * framebuffer (GOP), the memory map, and the device tree / ACPI tables. Then
 * we call ExitBootServices and enter RibOS like any other boot. */
#include "arm64.h"

typedef uint16_t char16;
typedef uint64_t efi_status_t;
typedef void *efi_handle_t;
typedef struct { uint32_t a; uint16_t b, c; uint8_t d[8]; } efi_guid_t;
typedef struct { uint64_t signature; uint32_t revision, header_size, crc32, reserved; } efi_table_header_t;

typedef struct efi_text_out {
    void *reset;
    efi_status_t (*output_string)(struct efi_text_out *self, const char16 *s);
} efi_text_out_t;

typedef struct {
    uint32_t version, width, height, pixel_format;
    uint32_t mask[4];
    uint32_t pixels_per_line;
} efi_gop_info_t;

typedef struct {
    uint32_t max_mode, mode;
    efi_gop_info_t *info;
    uint64_t size_of_info;
    uint64_t fb_base, fb_size;
} efi_gop_mode_t;

typedef struct efi_gop {
    efi_status_t (*query_mode)(struct efi_gop *self, uint32_t mode, uint64_t *size, efi_gop_info_t **info);
    efi_status_t (*set_mode)(struct efi_gop *self, uint32_t mode);
    void *blt;
    efi_gop_mode_t *mode;
} efi_gop_t;

typedef struct { uint32_t type, pad; uint64_t phys, virt, pages, attr; } efi_memdesc_t;

typedef struct {
    efi_table_header_t hdr;
    void *raise_tpl, *restore_tpl;
    efi_status_t (*allocate_pages)(int type, int memtype, uint64_t pages, uint64_t *addr);
    void *free_pages;
    efi_status_t (*get_memory_map)(uint64_t *size, void *map, uint64_t *key, uint64_t *desc_size, uint32_t *version);
    efi_status_t (*allocate_pool)(int type, uint64_t size, void **buf);
    efi_status_t (*free_pool)(void *buf);
    void *create_event, *set_timer, *wait_for_event, *signal_event, *close_event, *check_event;
    void *install_protocol, *reinstall_protocol, *uninstall_protocol;
    efi_status_t (*handle_protocol)(efi_handle_t h, const efi_guid_t *guid, void **iface);
    void *reserved, *register_protocol_notify, *locate_handle, *locate_device_path, *install_config_table;
    void *load_image, *start_image, *exit, *unload_image;
    efi_status_t (*exit_boot_services)(efi_handle_t image, uint64_t key);
    void *get_next_monotonic_count, *stall;
    efi_status_t (*set_watchdog_timer)(uint64_t timeout, uint64_t code, uint64_t size, char16 *data);
    void *connect_controller, *disconnect_controller, *open_protocol, *close_protocol;
    void *open_protocol_information, *protocols_per_handle;
    efi_status_t (*locate_handle_buffer)(int search, const efi_guid_t *guid, void *key, uint64_t *count,
                                         efi_handle_t **handles);
} efi_boot_services_t;

typedef struct { efi_guid_t guid; void *table; } efi_config_table_t;

typedef struct {
    efi_table_header_t hdr;
    char16 *vendor;
    uint32_t revision;
    efi_handle_t con_in_handle;
    void *con_in;
    efi_handle_t con_out_handle;
    efi_text_out_t *con_out;
    efi_handle_t stderr_handle;
    void *std_err;
    void *runtime;
    efi_boot_services_t *boot;
    uint64_t n_tables;
    efi_config_table_t *tables;
} efi_system_table_t;

static const efi_guid_t gop_guid  = { 0x9042a9de, 0x23dc, 0x4a38, { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a } };
static const efi_guid_t dtb_guid  = { 0xb1b621d5, 0xf19c, 0x41a5, { 0x83, 0x0b, 0xd9, 0x15, 0x2c, 0x69, 0xaa, 0xe0 } };
static const efi_guid_t image_guid = { 0x5b1b31a1, 0x9562, 0x11d2, { 0x8e, 0x3f, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static const efi_guid_t path_guid  = { 0x09576e91, 0x6d3f, 0x11d2, { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static const efi_guid_t acpi_guid = { 0x8868e871, 0xe4f1, 0x11d3, { 0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81 } };

#define EFI_LOADER_DATA         2
#define EFI_CONVENTIONAL_MEMORY 7
#define BY_PROTOCOL             2
#define PIXEL_RGBX              0
#define PIXEL_BGRX              1

efi_boot_t efi_boot __attribute__((section(".data")));
extern char kernel_start[], kernel_end[];
void efi_enter_kernel(uintptr_t dtb, uintptr_t start, uintptr_t end) __attribute__((noreturn));

static void say(efi_system_table_t *st, const char16 *s)
{
    if (st->con_out)
        st->con_out->output_string(st->con_out, s);
}

static bool same_guid(const efi_guid_t *a, const efi_guid_t *b) { return !memcmp(a, b, sizeof *a); }

/* Pick a GOP with a real linear framebuffer, preferring 800x600. */
static void find_framebuffer(efi_boot_services_t *bs)
{
    efi_handle_t *handles;
    uint64_t count;
    if (bs->locate_handle_buffer(BY_PROTOCOL, &gop_guid, NULL, &count, &handles))
        return;
    for (uint64_t i = 0; i < count && !efi_boot.gop; i++) {
        efi_gop_t *gop;
        if (bs->handle_protocol(handles[i], &gop_guid, (void **)&gop) || !gop || !gop->mode)
            continue;
        uint32_t best = gop->mode->mode;
        for (uint32_t m = 0; m < gop->mode->max_mode; m++) {
            efi_gop_info_t *info;
            uint64_t size;
            if (gop->query_mode(gop, m, &size, &info))
                continue;
            if (info->width == 800 && info->height == 600 && info->pixel_format <= PIXEL_BGRX) {
                best = m;
                break;
            }
        }
        if (best != gop->mode->mode)
            gop->set_mode(gop, best);
        efi_gop_info_t *info = gop->mode->info;
        if (info->pixel_format > PIXEL_BGRX || info->width < 640 || info->height < 480 || !gop->mode->fb_base)
            continue;       /* "Blt only" (e.g. virtio-gpu) or an odd format: not usable after boot */
        efi_boot.gop = true;
        efi_boot.fb = gop->mode->fb_base;
        efi_boot.fb_width = info->width;
        efi_boot.fb_height = info->height;
        efi_boot.fb_pitch = info->pixels_per_line * 4;
        efi_boot.fb_rgb = info->pixel_format == PIXEL_RGBX;
    }
}

static void read_memory_map(uint8_t *map, uint64_t size, uint64_t desc_size)
{
    efi_boot.mem_bytes = 0;
    efi_boot.heap_start = efi_boot.heap_end = 0;
    for (uint64_t off = 0; off + sizeof(efi_memdesc_t) <= size; off += desc_size) {
        efi_memdesc_t *d = (efi_memdesc_t *)(map + off);
        uint64_t bytes = d->pages * 4096;
        if (d->type >= 1 && d->type <= 7)       /* loader, boot services, conventional */
            efi_boot.mem_bytes += bytes;
        if (d->type == EFI_CONVENTIONAL_MEMORY && bytes > efi_boot.heap_end - efi_boot.heap_start) {
            efi_boot.heap_start = d->phys;
            efi_boot.heap_end = d->phys + bytes;
        }
    }
}

/* Was RibOS started from a CD (the installation disc) or a hard disk? The
 * device path of the device the image came from says so. */
static void find_boot_media(efi_boot_services_t *bs, efi_handle_t image)
{
    struct { uint32_t revision; efi_handle_t parent; void *st; efi_handle_t device; } *li = NULL;
    const uint8_t *node = NULL;
    if (bs->handle_protocol(image, &image_guid, (void **)&li) || !li ||
        bs->handle_protocol(li->device, &path_guid, (void **)&node) || !node)
        return;
    for (int i = 0; i < 32 && node[0] != 0x7F; i++) {
        uint16_t len = node[2] | node[3] << 8;
        if (node[0] == 4 && node[1] == 2)
            efi_boot.boot_media = 1;            /* media: CD-ROM */
        else if (node[0] == 4 && node[1] == 1 && !efi_boot.boot_media)
            efi_boot.boot_media = 2;            /* media: hard drive partition */
        if (len < 4)
            break;
        node += len;
    }
}

efi_status_t efi_main(efi_handle_t image, efi_system_table_t *st)
{
    efi_boot_services_t *bs = st->boot;
    say(st, u"Starting RibOS...\r\n");
    bs->set_watchdog_timer(0, 0, 0, NULL);

    for (int i = 0; st->vendor && st->vendor[i] && i < (int)sizeof efi_boot.vendor - 1; i++)
        efi_boot.vendor[i] = (char)st->vendor[i];
    for (uint64_t i = 0; i < st->n_tables; i++) {
        if (same_guid(&st->tables[i].guid, &dtb_guid))
            efi_boot.dtb = (uintptr_t)st->tables[i].table;
        else if (same_guid(&st->tables[i].guid, &acpi_guid))
            efi_boot.rsdp = (uintptr_t)st->tables[i].table;
    }
    find_framebuffer(bs);
    find_boot_media(bs, image);

    uint64_t buf_size = 64 * 1024;
    void *map;
    if (bs->allocate_pool(EFI_LOADER_DATA, buf_size, &map)) {
        say(st, u"RibOS: out of memory\r\n");
        return 1;
    }
    efi_status_t status = 1;
    for (int attempt = 0; attempt < 8 && status; attempt++) {
        uint64_t size = buf_size, key, desc_size;
        uint32_t version;
        if (bs->get_memory_map(&size, map, &key, &desc_size, &version))
            break;
        read_memory_map(map, size, desc_size);
        status = bs->exit_boot_services(image, key);   /* fails if the map changed: try again */
    }
    if (status) {
        say(st, u"RibOS: could not take over from the firmware\r\n");
        return status;
    }
    efi_boot.valid = true;
    efi_enter_kernel(efi_boot.dtb, (uintptr_t)kernel_start, (uintptr_t)kernel_end);
}
