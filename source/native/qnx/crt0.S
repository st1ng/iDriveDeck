@ crt0.S - process start for the SDK-free ShiftDeck worker (an executable for QNX 6.5's ldqnx.so.2).
@
@ The same steps as the start code qcc links into shift-deck-qnx (release package, _start at 0x1012d0, disassembled):
@ keep r0 (the loader's exit function), find argc, argv, envp and the auxiliary vector on the stack, call
@ _init_libc(argc, argv, envp, auxv, exit function) with the fifth argument on the stack, then main(argc, argv, envp),
@ then exit() with its result. qcc's start also runs the preinit/init/fini arrays and registers _fini with atexit; the
@ worker has no constructors or destructors (build-clang.sh fails if any object has an init or fini array), so those
@ calls are left out.
    .syntax unified
    .arm
    .text
    .globl  _start
    .type   _start, %function
_start:
    mov     r4, r0              @ exit function handed over by the loader
    ldr     r0, [sp]            @ argc
    add     r1, sp, #4          @ argv
    add     r2, r1, r0, lsl #2
    add     r2, r2, #4          @ envp: after argv's terminating 0
    mov     r3, r2
1:  ldr     r12, [r3], #4       @ auxv: after envp's terminating 0
    teq     r12, #0
    bne     1b
    str     r4, [sp, #-4]!      @ fifth argument
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    bl      _init_libc
    add     sp, sp, #4
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    bl      main
    bl      exit
2:  b       2b
    .size   _start, . - _start

@ The note qcc puts into shift-deck-qnx, copied byte for byte: type 3, name "QNX", the words 0 and 0x1000.
    .section .note.qnx, "a", %note
    .balign 4
    .word   4, 8, 3
    .asciz  "QNX"
    .word   0, 0x1000

    .section .note.GNU-stack,"",%progbits
