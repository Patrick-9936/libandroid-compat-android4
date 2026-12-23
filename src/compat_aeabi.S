/*
 * AAPCS register-pair wrappers for the 64-bit ARM EABI division helpers.
 * C cannot express "quotient in r0:r1 and remainder in r2:r3" as a return
 * value (a struct is returned through a hidden sret pointer), so the public
 * entry points are written in ARM assembly.  They are hidden and bind only
 * inside libandroid-compat.so.
 */
    .syntax unified
    .arm
    .text

    .hidden __aeabi_uldivmod
    .global __aeabi_uldivmod
    .type __aeabi_uldivmod, %function
__aeabi_uldivmod:
    push    {r4-r10, lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r3
    bl      compat_udiv64
    mov     r8, r0
    mov     r9, r1
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    mov     r3, r7
    bl      compat_urem64
    mov     r2, r0
    mov     r3, r1
    mov     r0, r8
    mov     r1, r9
    pop     {r4-r10, pc}
    .size __aeabi_uldivmod, .-__aeabi_uldivmod

    .hidden __aeabi_ldivmod
    .global __aeabi_ldivmod
    .type __aeabi_ldivmod, %function
__aeabi_ldivmod:
    push    {r4-r10, lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r3
    bl      compat_sdiv64
    mov     r8, r0
    mov     r9, r1
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    mov     r3, r7
    bl      compat_srem64
    mov     r2, r0
    mov     r3, r1
    mov     r0, r8
    mov     r1, r9
    pop     {r4-r10, pc}
    .size __aeabi_ldivmod, .-__aeabi_ldivmod

    .section .note.GNU-stack,"",%progbits
