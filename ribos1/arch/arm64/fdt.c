/* RibOS - a small flattened device tree (DTB) reader.
 * It walks the tree once and records the few devices RibOS uses. */
#include "arm64.h"

#define FDT_MAGIC      0xD00DFEED
#define FDT_BEGIN_NODE 1
#define FDT_END_NODE   2
#define FDT_PROP       3
#define FDT_NOP        4
#define FDT_END        9

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static uint64_t cells(const uint8_t *p, int n)
{
    uint64_t v = 0;
    for (int i = 0; i < n; i++)
        v = (v << 32) | be32(p + 4 * i);
    return v;
}

typedef struct {
    const char *name;
    char compat[160];
    int compat_len;
    const uint8_t *reg;
    int reg_len;
    const uint8_t *ranges, *bus_range;
    int ranges_len;
    char method[8];
    char device_type[16];
    int addr_cells, size_cells;     /* for this node's children */
} node_t;

static bool compatible(node_t *n, const char *c)
{
    for (int i = 0; i < n->compat_len;) {
        if (!strcmp(n->compat + i, c))
            return true;
        i += strlen(n->compat + i) + 1;
    }
    return false;
}

static uint64_t reg_addr(node_t *n, node_t *parent, int index)
{
    int ac = parent->addr_cells, sc = parent->size_cells, stride = 4 * (ac + sc);
    if (!n->reg || n->reg_len < stride * (index + 1))
        return 0;
    return cells(n->reg + stride * index, ac);
}

static uint64_t reg_size(node_t *n, node_t *parent, int index)
{
    int ac = parent->addr_cells, sc = parent->size_cells, stride = 4 * (ac + sc);
    if (!n->reg || n->reg_len < stride * (index + 1))
        return 0;
    return cells(n->reg + stride * index + 4 * ac, sc);
}

static bool seen_memory, seen_uart, seen_rtc;

static void process(node_t *n, node_t *parent)
{
    if (!strcmp(n->device_type, "cpu")) {
        if (plat.ncpus < (int)ARRAY_SIZE(plat.cpu_mpidr))
            plat.cpu_mpidr[plat.ncpus++] = reg_addr(n, parent, 0) & MPIDR_AFF_MASK;
    } else if (!strcmp(n->device_type, "memory") && !seen_memory) {
        plat.mem_base = reg_addr(n, parent, 0);
        plat.mem_size = reg_size(n, parent, 0);
        seen_memory = true;
    } else if (compatible(n, "arm,pl011") && !seen_uart) {
        plat.uart = reg_addr(n, parent, 0);
        seen_uart = true;
    } else if (compatible(n, "arm,pl031") && !seen_rtc) {
        plat.rtc = reg_addr(n, parent, 0);
        seen_rtc = true;
    } else if (compatible(n, "virtio,mmio")) {
        if (plat.nvirtio < MAX_VIRTIO)
            plat.virtio[plat.nvirtio++] = reg_addr(n, parent, 0);
    } else if (compatible(n, "arm,gic-v3")) {
        plat.gic_version = 3;
        plat.gic_dist = reg_addr(n, parent, 0);
        plat.gic_redist = reg_addr(n, parent, 1);
    } else if (compatible(n, "arm,cortex-a15-gic") || compatible(n, "arm,gic-400") ||
               compatible(n, "arm,cortex-a9-gic")) {
        plat.gic_version = 2;
        plat.gic_dist = reg_addr(n, parent, 0);
        plat.gic_cpu = reg_addr(n, parent, 1);
    } else if (compatible(n, "pci-host-ecam-generic")) {
        plat.ecam = reg_addr(n, parent, 0);
        plat.ecam_size = reg_size(n, parent, 0);
        plat.pci_bus_start = n->bus_range ? (int)be32(n->bus_range) : 0;
        plat.pci_bus_end = n->bus_range ? (int)be32(n->bus_range + 4) : (int)(plat.ecam_size >> 20) - 1;
        /* ranges: <pci address (3 cells)> <cpu address> <size>; take the 32-bit memory window */
        int pac = parent->addr_cells, sc = n->size_cells, stride = 4 * (3 + pac + sc);
        for (int off = 0; n->ranges && off + stride <= n->ranges_len; off += stride) {
            uint32_t space = (be32(n->ranges + off) >> 24) & 3;
            if (space == 2 && !plat.pci_mmio) {
                plat.pci_mmio = cells(n->ranges + off + 12, pac);
                plat.pci_mmio_size = cells(n->ranges + off + 12 + 4 * pac, sc);
            }
        }
    } else if (compatible(n, "qemu,fw-cfg-mmio")) {
        plat.fwcfg = reg_addr(n, parent, 0);
    } else if (compatible(n, "arm,psci") || compatible(n, "arm,psci-0.2") || compatible(n, "arm,psci-1.0")) {
        plat.psci = !strcmp(n->method, "smc") ? 2 : !strcmp(n->method, "hvc") ? 1 : 0;
    }
}

bool fdt_parse(const void *dtb)
{
    const uint8_t *h = dtb;
    if (!h || be32(h) != FDT_MAGIC)
        return false;
    const uint8_t *p = h + be32(h + 8), *end = p + be32(h + 36);
    const char *strings = (const char *)h + be32(h + 12);

    static node_t stack[16];
    int depth = 0;
    memset(&stack[0], 0, sizeof stack[0]);
    stack[0].addr_cells = 2;
    stack[0].size_cells = 1;
    plat.nvirtio = 0;

    while (p < end) {
        uint32_t tok = be32(p);
        p += 4;
        if (tok == FDT_BEGIN_NODE) {
            const char *name = (const char *)p;
            p += ALIGN_UP(strlen(name) + 1, 4);
            if (++depth >= 16)
                return false;
            node_t *n = &stack[depth];
            memset(n, 0, sizeof *n);
            n->name = name;
            n->addr_cells = 2;
            n->size_cells = 1;
        } else if (tok == FDT_PROP) {
            uint32_t len = be32(p), nameoff = be32(p + 4);
            const uint8_t *val = p + 8;
            p += 8 + ALIGN_UP(len, 4);
            const char *prop = strings + nameoff;
            node_t *n = &stack[depth];
            if (!strcmp(prop, "compatible")) {
                n->compat_len = MIN(len, sizeof n->compat - 1);
                memcpy(n->compat, val, n->compat_len);
                n->compat[n->compat_len] = 0;
            } else if (!strcmp(prop, "reg")) {
                n->reg = val;
                n->reg_len = len;
            } else if (!strcmp(prop, "ranges")) {
                n->ranges = val;
                n->ranges_len = len;
            } else if (!strcmp(prop, "bus-range") && len >= 8) {
                n->bus_range = val;
            } else if (!strcmp(prop, "#address-cells")) {
                n->addr_cells = be32(val);
            } else if (!strcmp(prop, "#size-cells")) {
                n->size_cells = be32(val);
            } else if (!strcmp(prop, "method")) {
                strlcpy(n->method, (const char *)val, MIN(len + 1, sizeof n->method));
            } else if (!strcmp(prop, "device_type")) {
                strlcpy(n->device_type, (const char *)val, MIN(len + 1, sizeof n->device_type));
            } else if (depth == 1 && !strcmp(prop, "model")) {
                strlcpy(plat.model, (const char *)val, MIN(len + 1, sizeof plat.model));
            } else if (depth == 2 && !strcmp(prop, "bootargs") && !strncmp(n->name, "chosen", 6)) {
                strlcpy(plat.bootargs, (const char *)val, MIN(len + 1, sizeof plat.bootargs));
            }
        } else if (tok == FDT_END_NODE) {
            if (depth > 0) {
                process(&stack[depth], &stack[depth - 1]);
                depth--;
            }
        } else if (tok == FDT_END) {
            break;
        } else if (tok != FDT_NOP) {
            return false;
        }
    }
    /* list virtio slots in address order */
    for (int i = 1; i < plat.nvirtio; i++)
        for (int j = i; j > 0 && plat.virtio[j] < plat.virtio[j - 1]; j--) {
            uintptr_t t = plat.virtio[j];
            plat.virtio[j] = plat.virtio[j - 1];
            plat.virtio[j - 1] = t;
        }
    plat.from_dtb = true;
    return true;
}
