/* RibOS 1.0 arm64 kernel layout. QEMU's "virt" machine has RAM at
 * 0x40000000 and loads an arm64 Image at RAM + text_offset (0x80000). */
ENTRY(_start)

SECTIONS
{
    . = 0x40080000;
    kernel_start = .;

    .text : ALIGN(4096)
    {
        KEEP(*(.text.boot))
        *(.text .text.*)
    }

    .rodata : ALIGN(4096)
    {
        *(.rodata .rodata.*)
    }

    .data : ALIGN(4096)
    {
        *(.data .data.*)
    }

    .bss (NOLOAD) : ALIGN(16)
    {
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(16);
        __bss_end = .;
    }

    . = ALIGN(4096);
    kernel_end = .;
    _kernel_size = kernel_end - kernel_start;

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
