/* RibOS - ARM Generic Interrupt Controller, versions 2 and 3.
 * RibOS only needs one interrupt (the timer); other devices are polled. */
#include "arm64.h"

/* distributor (both versions) */
#define GICD_CTLR        0x000
#define GICD_ISENABLER   0x100
#define GICD_IPRIORITYR  0x400
/* v2 CPU interface */
#define GICC_CTLR        0x000
#define GICC_PMR         0x004
#define GICC_IAR         0x00C
#define GICC_EOIR        0x010
/* v3 redistributor */
#define GICR_WAKER       0x0014
#define GICR_SGI         0x10000
#define GICR_IGROUPR0    (GICR_SGI + 0x080)
#define GICR_ISENABLER0  (GICR_SGI + 0x100)
#define GICR_IPRIORITYR  (GICR_SGI + 0x400)

static void set_priority(uintptr_t reg_base, int intid, uint8_t prio)
{
    uintptr_t reg = reg_base + (intid & ~3);
    int shift = (intid & 3) * 8;
    uint32_t v = mmio_read32(reg);
    v = (v & ~(0xFFu << shift)) | ((uint32_t)prio << shift);
    mmio_write32(reg, v);
}

/* GICv3: each processor has its own redistributor; find the one whose
 * affinity matches this processor's MPIDR */
static uintptr_t redist_of[MAX_CPUS];

static uintptr_t my_redist(void)
{
    int c = cpu_id();
    if (redist_of[c])
        return redist_of[c];
    uint64_t mpidr = sysreg_read(mpidr_el1);
    uint32_t aff = (uint32_t)((mpidr & 0xFFFFFF) | ((mpidr >> 8) & 0xFF000000));
    uintptr_t rd = plat.gic_redist;
    for (int i = 0; i < 64; i++) {
        uint64_t typer = (uint64_t)mmio_read32(rd + 8) | (uint64_t)mmio_read32(rd + 12) << 32;
        if ((uint32_t)(typer >> 32) == aff)
            return redist_of[c] = rd;
        if (typer & (1 << 4))                   /* the last one */
            break;
        rd += (typer & 2) ? 0x40000 : 0x20000;  /* with virtual LPIs the frames are twice as big */
    }
    return redist_of[c] = plat.gic_redist;
}

void gic_cpu_init(void)
{
    if (plat.gic_version == 3) {
        uintptr_t rd = my_redist();
        mmio_write32(rd + GICR_WAKER, mmio_read32(rd + GICR_WAKER) & ~2u);
        for (int i = 0; i < 1000000 && (mmio_read32(rd + GICR_WAKER) & 4); i++)
            ;
        mmio_write32(rd + GICR_IGROUPR0, 0xFFFFFFFF);
        uint64_t sre = sysreg_read(s3_0_c12_c12_5);                       /* ICC_SRE_EL1 */
        sysreg_write(s3_0_c12_c12_5, sre | 1);
        __asm__ volatile("isb");
        sysreg_write(s3_0_c4_c6_0, 0xF0);                                 /* ICC_PMR_EL1 */
        sysreg_write(s3_0_c12_c12_3, 0);                                  /* ICC_BPR1_EL1 */
        sysreg_write(s3_0_c12_c12_7, 1);                                  /* ICC_IGRPEN1_EL1 */
        __asm__ volatile("isb");
    } else {
        mmio_write32(plat.gic_cpu + GICC_PMR, 0xF0);                      /* banked: this processor's */
        mmio_write32(plat.gic_cpu + GICC_CTLR, 1);
    }
}

void gic_init(void)
{
    if (plat.gic_version == 3)
        mmio_write32(plat.gic_dist + GICD_CTLR, (1 << 4) | (1 << 1) | 1);   /* ARE, Group 1, Group 0 */
    else
        mmio_write32(plat.gic_dist + GICD_CTLR, 1);
    gic_cpu_init();
}

void gic_enable(int intid)
{
    if (plat.gic_version == 3 && intid < 32) {
        set_priority(my_redist() + GICR_IPRIORITYR, intid, 0xA0);
        mmio_write32(my_redist() + GICR_ISENABLER0, 1u << intid);
    } else {
        set_priority(plat.gic_dist + GICD_IPRIORITYR, intid, 0xA0);
        mmio_write32(plat.gic_dist + GICD_ISENABLER + (intid / 32) * 4, 1u << (intid % 32));
    }
}

void gic_handle_irq(void)
{
    for (;;) {
        uint32_t iar = plat.gic_version == 3 ? (uint32_t)sysreg_read(s3_0_c12_c12_0)   /* ICC_IAR1_EL1 */
                                             : mmio_read32(plat.gic_cpu + GICC_IAR);
        uint32_t id = iar & 0xFFFFFF;
        if (id >= 1020)
            return;                 /* spurious: nothing (more) pending */
        if (id == TIMER_INTID)
            timer_irq();
        if (plat.gic_version == 3)
            sysreg_write(s3_0_c12_c12_1, iar);                                 /* ICC_EOIR1_EL1 */
        else
            mmio_write32(plat.gic_cpu + GICC_EOIR, iar);
    }
}
