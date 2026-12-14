/* SPDX-License-Identifier: Apache-2.0
 * Research only. AArch64 little-endian, unaligned normal memory.
 * x0, x1 = operands; x2 = limit <= 259; result = prefix length or 0
 * when fewer than four bytes match. Neither operand requires padding.
 */
#if !defined(__aarch64__) || defined(__AARCH64EB__)
#error This experiment requires little-endian AArch64.
#endif
#ifdef __APPLE__
#define NAME _klzp_match_arm64
#else
#define NAME klzp_match_arm64
#endif
.text
.p2align 2
.globl NAME
NAME:
    mov     x3, #0
    cmp     x2, #16
    b.lo    2f
1:
    ldp     x4, x5, [x0], #16
    ldp     x6, x7, [x1], #16
    eor     x4, x4, x6
    cbnz    x4, 5f
    eor     x4, x5, x7
    add     x3, x3, #8
    cbnz    x4, 5f
    add     x3, x3, #8
    sub     x2, x2, #16
    cmp     x2, #16
    b.hs    1b
2:
    cbz     x2, 6f
3:
    ldrb    w4, [x0], #1
    ldrb    w5, [x1], #1
    cmp     w4, w5
    b.ne    6f
    add     x3, x3, #1
    subs    x2, x2, #1
    b.ne    3b
    b       6f
5:
    /* Count matching low-order bytes in the first differing word. */
    rbit    x4, x4
    clz     x4, x4
    add     x3, x3, x4, lsr #3
6:
    cmp     x3, #4
    csel    x0, x3, xzr, hs
    ret
#if defined(__ELF__)
.section .note.GNU-stack,"",%progbits
#endif
