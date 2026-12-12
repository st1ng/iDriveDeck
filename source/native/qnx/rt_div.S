@ rt_div.S - the 64-bit division helpers clang calls, hidden in each part (see rt.c for why no part imports them).
@ AEABI: dividend r0:r1, divisor r2:r3; quotient back in r0:r1, remainder in r2:r3.
    .syntax unified
    .arm
    .text

    .globl  __aeabi_uldivmod
    .hidden __aeabi_uldivmod
    .type   __aeabi_uldivmod, %function
__aeabi_uldivmod:
    push    {r11, lr}
    sub     sp, sp, #16          @ [sp] = pointer argument, [sp+8] = remainder; sp stays 8-byte aligned
    add     r12, sp, #8
    str     r12, [sp]
    bl      qnx_rt_udivmod64     @ (n, d, &rem) -> quotient in r0:r1
    ldr     r2, [sp, #8]
    ldr     r3, [sp, #12]
    add     sp, sp, #16
    pop     {r11, pc}
    .size   __aeabi_uldivmod, . - __aeabi_uldivmod

    .globl  __aeabi_ldivmod
    .hidden __aeabi_ldivmod
    .type   __aeabi_ldivmod, %function
__aeabi_ldivmod:
    push    {r11, lr}
    sub     sp, sp, #16
    add     r12, sp, #8
    str     r12, [sp]
    bl      qnx_rt_sdivmod64
    ldr     r2, [sp, #8]
    ldr     r3, [sp, #12]
    add     sp, sp, #16
    pop     {r11, pc}
    .size   __aeabi_ldivmod, . - __aeabi_ldivmod

    .section .note.GNU-stack,"",%progbits
