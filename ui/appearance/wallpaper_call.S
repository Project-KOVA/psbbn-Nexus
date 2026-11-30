/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
.set noreorder
.include "wallpaper_addresses.inc"
.text
.global wp_set_arrays
wp_set_arrays:
    li $t9,WP_SET_ARRAYS
    jr $t9
     nop
.global wp_draw_arrays
wp_draw_arrays:
    li $t9,WP_DRAW_ARRAYS
    jr $t9
     nop
.global wp_call
wp_call:
    move $t9,$a0
    move $a0,$a1
    move $a1,$a2
    move $a2,$a3
    lw $a3,16($sp)
    jr $t9
     nop
.global wp_ticks
wp_ticks:
    addiu $sp,$sp,-32
    move $a0,$sp
    li $v0,4043
    syscall
    jr $ra
     addiu $sp,$sp,32
.global wp_syscall
wp_syscall:
    move $v0,$a0
    move $a0,$a1
    move $a1,$a2
    move $a2,$a3
    syscall
    beqz $a3,1f
     nop
    subu $v0,$zero,$v0
1:  jr $ra
     nop
.global wallpaper_loader
wallpaper_loader:
    addiu $sp,$sp,-112
    sw $v0,16($sp)
    sw $v1,20($sp)
    sw $a0,24($sp)
    sw $a1,28($sp)
    sw $a2,32($sp)
    sw $a3,36($sp)
    sw $t0,40($sp)
    sw $t1,44($sp)
    sw $t2,48($sp)
    sw $t3,52($sp)
    sw $t4,56($sp)
    sw $t5,60($sp)
    sw $t6,64($sp)
    sw $t7,68($sp)
    sw $t8,72($sp)
    sw $t9,76($sp)
    sw $ra,80($sp)
    mfhi $t0
    sw $t0,84($sp)
    mflo $t0
    sw $t0,88($sp)
    lw $a0,0x20($s5)
    jal wallpaper_apply
     nop
    lw $t0,84($sp)
    mthi $t0
    lw $t0,88($sp)
    mtlo $t0
    lw $v0,16($sp)
    lw $v1,20($sp)
    lw $a0,24($sp)
    lw $a1,28($sp)
    lw $a2,32($sp)
    lw $a3,36($sp)
    lw $t0,40($sp)
    lw $t1,44($sp)
    lw $t2,48($sp)
    lw $t3,52($sp)
    lw $t4,56($sp)
    lw $t5,60($sp)
    lw $t6,64($sp)
    lw $t7,68($sp)
    lw $t8,72($sp)
    lw $t9,76($sp)
    lw $ra,80($sp)
    j 0xa00000
     addiu $sp,$sp,112
