/* RibOS - arm64 exception vectors.
 * Every exception saves the complete register state, including the FP/SIMD
 * registers (the compiler may use them anywhere), into a frame on the stack
 * and calls exception_handler(frame) in exceptions.c. */

#define FRAME_SIZE 832      /* see struct frame in arm64.h */

.macro VECTOR type
.balign 0x80
    sub     sp, sp, #FRAME_SIZE
    stp     x0, x1, [sp, #0]
    mov     x0, #\type
    b       exception_common
.endm

.section .text
.balign 0x800
.global vectors
vectors:
    VECTOR 0        /* current EL, SP_EL0: sync */
    VECTOR 1        /* irq */
    VECTOR 2        /* fiq */
    VECTOR 3        /* serror */
    VECTOR 4        /* current EL, SP_ELx: sync */
    VECTOR 5        /* irq */
    VECTOR 6        /* fiq */
    VECTOR 7        /* serror */
    VECTOR 8        /* lower EL, AArch64 */
    VECTOR 9
    VECTOR 10
    VECTOR 11
    VECTOR 12       /* lower EL, AArch32 */
    VECTOR 13
    VECTOR 14
    VECTOR 15

exception_common:
    stp     x2, x3, [sp, #16]
    stp     x4, x5, [sp, #32]
    stp     x6, x7, [sp, #48]
    stp     x8, x9, [sp, #64]
    stp     x10, x11, [sp, #80]
    stp     x12, x13, [sp, #96]
    stp     x14, x15, [sp, #112]
    stp     x16, x17, [sp, #128]
    stp     x18, x19, [sp, #144]
    stp     x20, x21, [sp, #160]
    stp     x22, x23, [sp, #176]
    stp     x24, x25, [sp, #192]
    stp     x26, x27, [sp, #208]
    stp     x28, x29, [sp, #224]
    str     x30, [sp, #240]
    mrs     x1, sp_el0              /* a program's stack pointer */
    str     x1, [sp, #248]
    mrs     x1, elr_el1
    str     x1, [sp, #256]
    mrs     x1, spsr_el1
    str     x1, [sp, #264]
    mrs     x1, esr_el1
    str     x1, [sp, #272]
    mrs     x1, far_el1
    str     x1, [sp, #280]
    str     x0, [sp, #288]          /* vector type */
    add     x1, sp, #304
    stp     q0, q1, [x1, #0]
    stp     q2, q3, [x1, #32]
    stp     q4, q5, [x1, #64]
    stp     q6, q7, [x1, #96]
    stp     q8, q9, [x1, #128]
    stp     q10, q11, [x1, #160]
    stp     q12, q13, [x1, #192]
    stp     q14, q15, [x1, #224]
    stp     q16, q17, [x1, #256]
    stp     q18, q19, [x1, #288]
    stp     q20, q21, [x1, #320]
    stp     q22, q23, [x1, #352]
    stp     q24, q25, [x1, #384]
    stp     q26, q27, [x1, #416]
    stp     q28, q29, [x1, #448]
    stp     q30, q31, [x1, #480]
    mrs     x2, fpcr
    str     x2, [sp, #816]
    mrs     x2, fpsr
    str     x2, [sp, #824]

    mov     x0, sp
    bl      exception_handler

/* also the way into a program: user_resume (user.S) builds a frame and
 * jumps here */
.global exception_return
exception_return:
    ldr     x2, [sp, #816]
    msr     fpcr, x2
    ldr     x2, [sp, #824]
    msr     fpsr, x2
    add     x1, sp, #304
    ldp     q0, q1, [x1, #0]
    ldp     q2, q3, [x1, #32]
    ldp     q4, q5, [x1, #64]
    ldp     q6, q7, [x1, #96]
    ldp     q8, q9, [x1, #128]
    ldp     q10, q11, [x1, #160]
    ldp     q12, q13, [x1, #192]
    ldp     q14, q15, [x1, #224]
    ldp     q16, q17, [x1, #256]
    ldp     q18, q19, [x1, #288]
    ldp     q20, q21, [x1, #320]
    ldp     q22, q23, [x1, #352]
    ldp     q24, q25, [x1, #384]
    ldp     q26, q27, [x1, #416]
    ldp     q28, q29, [x1, #448]
    ldp     q30, q31, [x1, #480]
    ldr     x1, [sp, #256]
    msr     elr_el1, x1
    ldr     x1, [sp, #264]
    msr     spsr_el1, x1
    ldr     x1, [sp, #248]
    msr     sp_el0, x1
    ldp     x0, x1, [sp, #0]
    ldp     x2, x3, [sp, #16]
    ldp     x4, x5, [sp, #32]
    ldp     x6, x7, [sp, #48]
    ldp     x8, x9, [sp, #64]
    ldp     x10, x11, [sp, #80]
    ldp     x12, x13, [sp, #96]
    ldp     x14, x15, [sp, #112]
    ldp     x16, x17, [sp, #128]
    ldp     x18, x19, [sp, #144]
    ldp     x20, x21, [sp, #160]
    ldp     x22, x23, [sp, #176]
    ldp     x24, x25, [sp, #192]
    ldp     x26, x27, [sp, #208]
    ldp     x28, x29, [sp, #224]
    ldr     x30, [sp, #240]
    add     sp, sp, #FRAME_SIZE
    eret
