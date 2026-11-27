; RibOS 1.0 - Multiboot entry point.
; GRUB (or QEMU -kernel) loads us at 1 MiB in 32-bit protected mode with
; EAX = Multiboot magic and EBX = pointer to the Multiboot information block.

MB_MAGIC    equ 0x1BADB002
MB_FLAGS    equ (1 << 0) | (1 << 1) | (1 << 2) ; page-align, memory info, video mode
MB_CHECKSUM equ -(MB_MAGIC + MB_FLAGS)

section .multiboot
align 4
    dd MB_MAGIC
    dd MB_FLAGS
    dd MB_CHECKSUM
    dd 0, 0, 0, 0, 0            ; load address fields (unused for ELF kernels)
    dd 0                        ; preferred video: linear framebuffer
    dd 800                      ; width
    dd 600                      ; height
    dd 32                       ; bits per pixel

section .bss
align 16
stack_bottom:
    resb 65536
global stack_top
stack_top:

section .text
global _start
extern arch_start
_start:
    cli
    mov esp, stack_top
    xor ebp, ebp
    push 0
    popfd
    push ebx                    ; struct multiboot_info *
    push eax                    ; magic
    call arch_start
.hang:
    cli
    hlt
    jmp .hang

section .note.GNU-stack noalloc noexec nowrite progbits
