/* RibOS programs start here: the kernel passes argc in x0, argv in x1 and
 * a stack in sp, and has already cleared the program's memory. */
.section .text.start
.global _start
_start:
    mov     x29, #0
    mov     x30, #0
    bl      main
    bl      exit
1:  b       1b
