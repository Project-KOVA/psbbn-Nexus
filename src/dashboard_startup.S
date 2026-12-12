/* SPDX-License-Identifier: MIT */
    .set noreorder
    .text
    .globl nx_startup_call
nx_startup_call:
    move $t9, $a0
    move $a0, $a1
    move $a1, $a2
    move $a2, $a3
    lw $a3, 16($sp)
    jr $t9
    nop

    .globl nx_startup_syscall
nx_startup_syscall:
    move $v0, $a0
    move $a0, $a1
    move $a1, $a2
    move $a2, $a3
    syscall
    beqz $a3, 1f
    nop
    subu $v0, $zero, $v0
1:  jr $ra
    nop

    /* First four original n_PadState words, replayed with its original t9. */
    .globl nx_original_pad
nx_original_pad:
    lui $t9, 0x51
    ori $t9, $t9, 0x9330
    lui $gp, 0xfbc
    addiu $gp, $gp, 0x05e0
    addu $gp, $gp, $t9
    addiu $sp, $sp, -80
    j 0x519340
    nop

    .balign 4
    .globl nx_keyboard_init
nx_keyboard_init:
    /* Exact compiled RC8 Init, with a relocated GP and its redundant
     * loadkeys call removed by the host builder after linking. */
    .incbin "textim-init.bin"
