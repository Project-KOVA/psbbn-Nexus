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
    move $a0, $sp
    li $v1, 75                  /* GetOsdConfigParam. */
    syscall
    lw $t0, 0($sp)
    andi $t1, $t0, 0xe000       /* ConfigParam.version. */
    bnez $t1, modern_language
    nop
    ori $t0, $t0, 0x10          /* Legacy English bit. */
    b write_language
    nop
modern_language:
    lui $t1, 0xffe0
    ori $t1, $t1, 0xffff
    and $t0, $t0, $t1
    lui $t1, 1
    or $t0, $t0, $t1            /* English = 1 in bits 16–20. */
write_language:
    sw $t0, 0($sp)
    move $a0, $sp
    li $v1, 74                  /* SetOsdConfigParam, volatile. */
    syscall
    lw $a0, 4($sp)
    lw $a1, 8($sp)
    lw $a2, 12($sp)
    lw $a3, 16($sp)
    lw $ra, 20($sp)
    j 0x118bf0                 /* Original _ExecPS2 in the pinned receiver. */
    addiu $sp, $sp, 32
