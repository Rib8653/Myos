/* RibOS 1.0 - arm64 entry point.
 *
 * The image starts with the standard arm64 Linux "Image" header, so any
 * loader that can start a Linux kernel (QEMU -kernel, U-Boot booti, UTM's
 * "boot from kernel image") can start RibOS. The loader passes the address
 * of the flattened device tree in x0. */

.section .text.boot, "ax"
.global _start
_start:
    b       entry                   /* code0 */
    .long   0                       /* code1 */
    .quad   0x80000                 /* text_offset: load at RAM base + 512 KiB */
    .quad   _kernel_size            /* image_size, including .bss */
    .quad   0x2                     /* flags: little endian, 4 KiB pages */
    .quad   0, 0, 0                 /* reserved */
    .ascii  "ARM\x64"               /* magic */
    .long   0                       /* reserved (PE header offset) */

entry:
    mov     x19, x0                 /* device tree */

    /* only the first CPU starts RibOS, the others sleep */
    mrs     x1, mpidr_el1
    and     x1, x1, #0xFF
    cbnz    x1, park

    /* if we were started in EL2 (hypervisor mode), drop to EL1 */
    mrs     x1, CurrentEL
    lsr     x1, x1, #2
    cmp     x1, #2
    b.ne    at_el1
    mov     x1, #(1 << 31)          /* HCR_EL2.RW: EL1 runs AArch64 */
    msr     hcr_el2, x1
    mov     x1, #3                  /* let EL1 use the physical counter and timer */
    msr     cnthctl_el2, x1
    msr     cntvoff_el2, xzr
    mov     x1, #0x33FF             /* CPTR_EL2: don't trap FP/SIMD */
    msr     cptr_el2, x1
    mrs     x1, id_aa64pfr0_el1     /* GICv3 system registers present? */
    ubfx    x1, x1, #24, #4
    cbz     x1, 1f
    mrs     x1, s3_4_c12_c9_5       /* ICC_SRE_EL2 */
    orr     x1, x1, #0xF            /* SRE | DFB | DIB | Enable (for EL1) */
    msr     s3_4_c12_c9_5, x1
    isb
1:  ldr     x1, =0x30d00800         /* SCTLR_EL1: RES1 bits, MMU and caches off */
    msr     sctlr_el1, x1
    mov     x1, #0x3c5              /* SPSR: EL1h with all exceptions masked */
    msr     spsr_el2, x1
    adr     x1, at_el1
    msr     elr_el2, x1
    eret

at_el1:
    ldr     x1, =stack_top
    mov     sp, x1
    mov     x1, #(3 << 20)          /* CPACR_EL1.FPEN: allow FP/SIMD */
    msr     cpacr_el1, x1
    isb
    ldr     x1, =vectors
    msr     vbar_el1, x1
    isb

    ldr     x1, =__bss_start        /* clear .bss */
    ldr     x2, =__bss_end
2:  cmp     x1, x2
    b.hs    3f
    str     xzr, [x1], #8
    b       2b
3:
    mov     x0, x19
    bl      arch_start
park:
    wfe
    b       park

.section .bss
.balign 16
stack_bottom:
    .space  65536
.global stack_top
stack_top:
