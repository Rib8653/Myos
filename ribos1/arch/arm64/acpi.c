/* RibOS - just enough ACPI to find our way around when UEFI gives us
 * ACPI tables instead of a device tree: PCI Express (MCFG), the interrupt
 * controller (MADT), how to call PSCI (FADT) and the serial port (SPCR). */
#include "arm64.h"

static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }

static void parse_madt(const uint8_t *t, uint32_t len)
{
    int version = 0;
    for (uint32_t off = 44; off + 2 <= len;) {
        const uint8_t *e = t + off;
        uint8_t type = e[0], elen = e[1];
        if (elen < 2)
            break;
        if (type == 0x0B && elen >= 68) {               /* GIC CPU interface */
            if (!plat.gic_cpu && rd64(e + 32))
                plat.gic_cpu = rd64(e + 32);
            if (!plat.gic_redist && rd64(e + 60))
                plat.gic_redist = rd64(e + 60);
            if (elen >= 76 && (rd32(e + 12) & 1) && plat.ncpus < (int)ARRAY_SIZE(plat.cpu_mpidr))
                plat.cpu_mpidr[plat.ncpus++] = rd64(e + 68) & MPIDR_AFF_MASK;
        } else if (type == 0x0C && elen >= 24) {        /* GIC distributor */
            plat.gic_dist = rd64(e + 8);
            version = e[20];
        } else if (type == 0x0E && elen >= 16) {        /* GIC redistributor range */
            plat.gic_redist = rd64(e + 4);
        }
        off += elen;
    }
    plat.gic_version = version >= 3 || (version == 0 && plat.gic_redist) ? 3 : 2;
}

bool acpi_parse(uintptr_t rsdp_addr)
{
    const uint8_t *rsdp = (const uint8_t *)rsdp_addr;
    if (!rsdp || memcmp(rsdp, "RSD PTR ", 8))
        return false;
    bool xsdt = rsdp[15] >= 2 && rd64(rsdp + 24);
    const uint8_t *root = (const uint8_t *)(xsdt ? rd64(rsdp + 24) : rd32(rsdp + 16));
    uint32_t len = rd32(root + 4), entry = xsdt ? 8 : 4;

    for (uint32_t off = 36; off + entry <= len; off += entry) {
        const uint8_t *t = (const uint8_t *)(xsdt ? rd64(root + off) : rd32(root + off));
        uint32_t tlen = rd32(t + 4);
        if (!memcmp(t, "MCFG", 4) && tlen >= 60) {
            plat.ecam = rd64(t + 44);
            plat.pci_bus_start = t[54];
            plat.pci_bus_end = t[55];
            plat.ecam_size = (uint64_t)(plat.pci_bus_end + 1) << 20;
        } else if (!memcmp(t, "APIC", 4)) {
            parse_madt(t, tlen);
        } else if (!memcmp(t, "FACP", 4) && tlen >= 131) {
            uint16_t arm_flags = rd16(t + 129);
            plat.psci = !(arm_flags & 1) ? 0 : (arm_flags & 2) ? 1 : 2;
        } else if (!memcmp(t, "SPCR", 4) && tlen >= 52) {
            if (t[36] == 0x03 || t[36] == 0x0E)            /* PL011 or SBSA UART */
                plat.uart = rd64(t + 44);
        }
    }
    char oem[7];
    memcpy(oem, root + 10, 6);
    oem[6] = 0;
    ksnprintf(plat.model, sizeof plat.model, "%s", !strncmp(oem, "BOCHS", 5) ? "QEMU virt machine" : "Virtual machine");
    plat.from_acpi = true;
    return true;
}
