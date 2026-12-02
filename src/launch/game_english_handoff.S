/* SPDX-License-Identifier: MIT
 * Adapted from PSBBN-MMCE v09 native_english_v05.S. Use the same PS2SDK
 * language field rule before the two game transfers in the pinned receiver.
 */
.set noreorder
.set noat
.text
.globl nx_game_english_handoff
nx_game_english_handoff:
    addiu $sp, $sp, -32
    sw $a0, 4($sp)
    sw $a1, 8($sp)
    sw $a2, 12($sp)
    sw $a3, 16($sp)
    sw $ra, 20($sp)
    or $a0, $sp, $zero
    addiu $v1, $zero, 75         /* GetOsdConfigParam. */
    syscall
    /* Use the same scratch register numbers in both assembler ABIs. */
    lw $8, 0($sp)
    andi $9, $8, 0xe000         /* ConfigParam.version. */
    bnez $9, modern_language
    nop
    ori $8, $8, 0x10            /* Legacy English bit. */
    b write_language
    nop
modern_language:
    lui $9, 0xffe0
    ori $9, $9, 0xffff
    and $8, $8, $9
    lui $9, 1
    or $8, $8, $9               /* English = 1 in bits 16–20. */
write_language:
    sw $8, 0($sp)
    or $a0, $sp, $zero
    addiu $v1, $zero, 74         /* SetOsdConfigParam, volatile. */
    syscall
    lw $a0, 4($sp)
    lw $a1, 8($sp)
    lw $a2, 12($sp)
    lw $a3, 16($sp)
    lw $ra, 20($sp)
#ifdef NX_LINKED_ENGLISH_HANDOFF
    j _ExecPS2
#else
    j 0x118bf0                 /* Original _ExecPS2 in the pinned receiver. */
#endif
    addiu $sp, $sp, 32
