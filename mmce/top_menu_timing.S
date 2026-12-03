/* SPDX-License-Identifier: MIT
 * Forward the original Top Menu sound-status call with its PIC target in t9.
 * The call site restores gp itself. Preserve both return registers.
 */
.set noreorder
.section .text.entry,"ax",@progbits
.globl nx_menu_status
nx_menu_status:
    addiu $sp,$sp,-32
    sw $ra,28($sp)
    sw $gp,24($sp)
    jalr $t9
    nop
    sw $v0,20($sp)
    sw $v1,16($sp)
    jal nx_menu_tick
    move $a0,$v0
    lw $v0,20($sp)
    lw $v1,16($sp)
    lw $gp,24($sp)
    lw $ra,28($sp)
    jr $ra
    addiu $sp,$sp,32
