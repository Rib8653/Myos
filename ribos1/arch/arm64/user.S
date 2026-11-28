/* RibOS - switching between the kernel and a program (EL0).
 *
 * user_resume(frame, kctx) saves the kernel's callee-saved registers and
 * stack pointer in kctx, copies the program's saved frame onto the stack and
 * returns into the program through exception_return. When the program has to
 * stop (a system call that waits, the end of its time slice, a fault, exit),
 * the exception handler saves its frame and calls user_exit(kctx, reason),
 * which makes user_resume return "reason" to its caller. */

#define FRAME_SIZE 832

.section .text
.global user_resume
user_resume:
    stp     x19, x20, [x1, #0]
    stp     x21, x22, [x1, #16]
    stp     x23, x24, [x1, #32]
    stp     x25, x26, [x1, #48]
    stp     x27, x28, [x1, #64]
    stp     x29, x30, [x1, #80]
    mov     x2, sp
    str     x2, [x1, #96]
    stp     d8, d9, [x1, #104]
    stp     d10, d11, [x1, #120]
    stp     d12, d13, [x1, #136]
    stp     d14, d15, [x1, #152]
    sub     sp, sp, #FRAME_SIZE
    mov     x2, sp
    mov     x3, #FRAME_SIZE
1:  ldp     x4, x5, [x0], #16
    stp     x4, x5, [x2], #16
    subs    x3, x3, #16
    b.ne    1b
    b       exception_return

.global user_exit
user_exit:
    ldp     x19, x20, [x0, #0]
    ldp     x21, x22, [x0, #16]
    ldp     x23, x24, [x0, #32]
    ldp     x25, x26, [x0, #48]
    ldp     x27, x28, [x0, #64]
    ldp     x29, x30, [x0, #80]
    ldr     x2, [x0, #96]
    mov     sp, x2
    ldp     d8, d9, [x0, #104]
    ldp     d10, d11, [x0, #120]
    ldp     d12, d13, [x0, #136]
    ldp     d14, d15, [x0, #152]
    mov     x0, x1
    ret
