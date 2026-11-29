/* RibOS - arm64 entry points.
 *
 * The image starts with the standard arm64 Linux "Image" header, so any
 * loader that can start a Linux kernel (QEMU -kernel, U-Boot booti) can start
 * RibOS, and that header doubles as a PE/COFF header ("MZ", like Linux's EFI
 * stub), so UEFI firmware can start the very same file as BOOTAA64.EFI.
 *
 * The kernel is position independent: it is linked at address 0 and
 * relocate() fixes up its absolute pointers for wherever it was loaded. */

#define R_AARCH64_RELATIVE 1027

.section .text.head, "ax"
.global _start
_start:
    .long   0x91005a4d              /* "MZ" (and a harmless add x13, x18, #0x16) */
    b       entry                   /* Linux-style entry, device tree in x0 */
    .quad   0x80000                 /* text_offset */
    .quad   _kernel_size            /* image_size, including .bss */
    .quad   0xA                     /* flags: little endian, 4 KiB pages, load anywhere */
    .quad   0, 0, 0                 /* reserved */
    .ascii  "ARM\x64"               /* magic */
    .long   pe_header - _start      /* where the PE header is */

/* ---- PE/COFF header for UEFI ------------------------------------------- */
pe_header:
    .ascii  "PE\0\0"
    .short  0xAA64                  /* machine: arm64 */
    .short  2                       /* number of sections */
    .long   0                       /* time stamp */
    .long   0, 0                    /* symbol table */
    .short  section_table - optional_header
    .short  0x0206                  /* executable, line numbers and debug info stripped */
optional_header:
    .short  0x020B                  /* PE32+ */
    .byte   2, 20                   /* linker version */
    .long   __pe_text_size          /* size of code */
    .long   __pe_data_size          /* size of initialised data */
    .long   0                       /* size of uninitialised data */
    .long   efi_entry - _start      /* entry point */
    .long   __pe_header_size        /* base of code */
    .quad   0                       /* image base (we relocate ourselves) */
    .long   4096                    /* section alignment */
    .long   512                     /* file alignment */
    .short  0, 0, 0, 0, 0, 0        /* OS, image and subsystem versions */
    .long   0                       /* Win32 version */
    .long   _kernel_size            /* size of image */
    .long   __pe_header_size        /* size of headers */
    .long   0                       /* checksum */
    .short  10                      /* subsystem: EFI application */
    .short  0                       /* DLL characteristics */
    .quad   0, 0, 0, 0              /* stack and heap reserve/commit */
    .long   0                       /* loader flags */
    .long   6                       /* number of data directories */
    .quad   0, 0, 0, 0, 0, 0        /* no exports, imports, resources, relocations, ... */
section_table:
    .ascii  ".text\0\0\0"
    .long   __pe_text_size          /* virtual size */
    .long   __pe_header_size        /* virtual address */
    .long   __pe_text_size          /* size of raw data */
    .long   __pe_header_size        /* pointer to raw data */
    .long   0, 0
    .short  0, 0
    .long   0x60000020              /* code, execute, read */
    .ascii  ".data\0\0\0"
    .long   __pe_data_vsize         /* virtual size, including .bss */
    .long   __pe_data_start         /* virtual address */
    .long   __pe_data_size          /* size of raw data */
    .long   __pe_data_start         /* pointer to raw data */
    .long   0, 0
    .short  0, 0
    .long   0xC0000040              /* initialised data, read, write */

/* if we were started in EL2 (hypervisor mode), drop to EL1 and go on at
 * "target". Clobbers x1. */
.macro DROP_TO_EL1 target
    mrs     x1, CurrentEL
    lsr     x1, x1, #2
    cmp     x1, #2
    b.ne    \target
    mov     x1, #(1 << 31)          /* HCR_EL2.RW: EL1 runs AArch64 */
    msr     hcr_el2, x1
    mov     x1, #3                  /* let EL1 use the physical counter and timer */
    msr     cnthctl_el2, x1
    msr     cntvoff_el2, xzr
    mov     x1, #0x33FF             /* CPTR_EL2: don't trap FP/SIMD */
    msr     cptr_el2, x1
    mrs     x1, id_aa64pfr0_el1     /* GICv3 system registers present? */
    ubfx    x1, x1, #24, #4
    cbz     x1, 1001f
    mrs     x1, s3_4_c12_c9_5       /* ICC_SRE_EL2 */
    orr     x1, x1, #0xF            /* SRE | DFB | DIB | Enable (for EL1) */
    msr     s3_4_c12_c9_5, x1
    isb
1001: ldr   x1, =0x30d00800         /* SCTLR_EL1: RES1 bits, MMU and caches off */
    msr     sctlr_el1, x1
    mov     x1, #0x3c5              /* SPSR: EL1h with all exceptions masked */
    msr     spsr_el2, x1
    adr     x1, \target
    msr     elr_el2, x1
    eret

.endm

/* ---- common start-up -------------------------------------------------------
 * Code must not live in the header page: UEFI maps the headers non-executable. */
.section .text.boot, "ax"
entry:
    msr     daifset, #0xF
    mov     x19, x0                 /* device tree (or 0) */

    /* only the first CPU starts RibOS, the others sleep */
    mrs     x1, mpidr_el1
    and     x1, x1, #0xFF
    cbnz    x1, park

    bl      relocate

    DROP_TO_EL1 at_el1

at_el1:
    adrp    x1, stack_top
    add     x1, x1, :lo12:stack_top
    mov     sp, x1
    mov     x1, #(3 << 20)          /* CPACR_EL1.FPEN: allow FP/SIMD */
    msr     cpacr_el1, x1
    isb
    adrp    x1, vectors
    add     x1, x1, :lo12:vectors
    msr     vbar_el1, x1
    msr     tpidr_el1, xzr          /* processor number 0 */
    isb

    adrp    x1, __bss_start         /* clear .bss */
    add     x1, x1, :lo12:__bss_start
    adrp    x2, __bss_end
    add     x2, x2, :lo12:__bss_end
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

/* ---- the other processors, started by smp.c with PSCI CPU_ON -------------
 * x0 = the processor's number. The MMU is off, so this reads nothing that
 * the first processor may still hold in its cache: it sets up its own stack,
 * vectors and MMU (the same tables and settings as mmu.c) and calls
 * secondary_main(number). */
.global secondary_entry
secondary_entry:
    msr     daifset, #0xF
    mov     x19, x0
    DROP_TO_EL1 secondary_el1
secondary_el1:
    adrp    x1, cpu_stacks
    add     x1, x1, :lo12:cpu_stacks
    add     x2, x19, #1
    lsl     x2, x2, #16             /* 64 KiB each */
    add     sp, x1, x2
    mov     x1, #(3 << 20)
    msr     cpacr_el1, x1
    adrp    x1, vectors
    add     x1, x1, :lo12:vectors
    msr     vbar_el1, x1
    msr     tpidr_el1, x19
    mov     x1, #0xFF00             /* MAIR: index 0 Device-nGnRnE, index 1 Normal write-back */
    msr     mair_el1, x1
    mrs     x1, id_aa64mmfr0_el1
    and     x1, x1, #0xF
    mov     x2, #5
    cmp     x1, x2
    csel    x1, x2, x1, hi
    lsl     x1, x1, #32
    ldr     x2, =0x803510           /* T0SZ 16, write-back walks, inner shareable, 4K, no TTBR1 */
    orr     x1, x1, x2
    msr     tcr_el1, x1
    adrp    x1, l0_table
    add     x1, x1, :lo12:l0_table
    msr     ttbr0_el1, x1
    isb
    dsb     ish
    tlbi    vmalle1
    dsb     ish
    isb
    mrs     x1, sctlr_el1
    orr     x1, x1, #1
    orr     x1, x1, #(1 << 2)
    orr     x1, x1, #(1 << 12)
    bic     x1, x1, #2
    msr     sctlr_el1, x1
    isb
    ic      iallu
    dsb     ish
    isb
    mov     x0, x19
    bl      secondary_main
1:  wfe
    b       1b

/* Apply R_AARCH64_RELATIVE fix-ups: *(base + offset) = base + addend.
 * Running it twice is harmless. Clobbers x0-x5. */
relocate:
    adr     x0, _start
    adrp    x1, __rela_start
    add     x1, x1, :lo12:__rela_start
    adrp    x2, __rela_end
    add     x2, x2, :lo12:__rela_end
1:  cmp     x1, x2
    b.hs    2f
    ldp     x3, x4, [x1], #16       /* r_offset, r_info */
    ldr     x5, [x1], #8            /* r_addend */
    cmp     w4, #R_AARCH64_RELATIVE
    b.ne    1b
    add     x5, x5, x0
    str     x5, [x0, x3]
    b       1b
2:  ret

/* ---- UEFI entry: efi_entry(ImageHandle, SystemTable) ------------------- */
.global efi_entry
efi_entry:
    stp     x29, x30, [sp, #-32]!
    mov     x29, sp
    stp     x0, x1, [sp, #16]
    bl      relocate
    ldp     x0, x1, [sp, #16]
    bl      efi_main                /* only returns on failure */
    ldp     x29, x30, [sp], #32
    ret

/* efi_enter_kernel(dtb, image_start, image_end): called after
 * ExitBootServices. Writes the image back to memory, turns the firmware's MMU
 * and caches off, and enters RibOS the same way a Linux-style loader would. */
.global efi_enter_kernel
efi_enter_kernel:
    msr     daifset, #0xF
    mov     x19, x0
    mrs     x3, ctr_el0             /* smallest data cache line */
    ubfx    x3, x3, #16, #4
    mov     x4, #4
    lsl     x4, x4, x3
    sub     x5, x4, #1
    bic     x1, x1, x5
1:  dc      civac, x1
    add     x1, x1, x4
    cmp     x1, x2
    b.lo    1b
    dsb     sy
    mrs     x1, CurrentEL
    cmp     x1, #(2 << 2)
    b.eq    2f
    mrs     x1, sctlr_el1
    bic     x1, x1, #1
    bic     x1, x1, #(1 << 2)
    bic     x1, x1, #(1 << 12)
    msr     sctlr_el1, x1
    b       3f
2:  mrs     x1, sctlr_el2
    bic     x1, x1, #1
    bic     x1, x1, #(1 << 2)
    bic     x1, x1, #(1 << 12)
    msr     sctlr_el2, x1
3:  isb
    ic      iallu
    dsb     nsh
    isb
    mov     x0, x19
    b       entry

.section .bss
.balign 16
stack_bottom:
    .space  65536
.global stack_top
stack_top:
