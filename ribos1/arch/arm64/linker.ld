/* RibOS 1.0 arm64 kernel layout. The kernel is position independent: it is
 * linked at 0 and relocates itself (see relocate in boot.S). The same file is
 * a Linux-style arm64 Image and a UEFI PE/COFF application. */
ENTRY(_start)

SECTIONS
{
    . = 0;
    kernel_start = .;

    .text : ALIGN(4096)
    {
        KEEP(*(.text.head))
        . = ALIGN(4096);
        __efi_header_end = .;
        KEEP(*(.text.boot))
        *(.text .text.*)
    }

    .rodata : ALIGN(16)
    {
        *(.rodata .rodata.*)
    }
    . = ALIGN(4096);
    _etext = .;

    .data : ALIGN(4096)
    {
        *(.data .data.*)
        *(.data.rel.ro .data.rel.ro.*)
        *(.got .got.plt)
        . = ALIGN(8);
        __rela_start = .;
        *(.rela .rela.*)
        __rela_end = .;
        . = ALIGN(4096);
    }
    _edata = .;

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
    __pe_header_size = __efi_header_end - kernel_start;
    __pe_text_size = _etext - __efi_header_end;
    __pe_data_start = _etext - kernel_start;
    __pe_data_size = _edata - _etext;
    __pe_data_vsize = kernel_end - _etext;

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.interp) *(.dynamic) *(.dynsym) *(.dynstr)
                  *(.hash) *(.gnu.hash) }
}
