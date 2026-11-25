/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
.set noreorder
.text
.global provider_call
provider_call:
    move $t9,$a0
    move $a0,$a1
    move $a1,$a2
    move $a2,$a3
    lw $a3,16($sp)
    jr $t9
    nop
.global provider_call5
provider_call5:
    move $t9,$a0
    move $a0,$a1
    move $a1,$a2
    move $a2,$a3
    lw $a3,16($sp)
    lw $t0,20($sp)
    sw $t0,16($sp)
    jr $t9
    nop
.global provider_open
provider_open:
    move $a1,$zero
    li $v0,4005
    b provider_syscall
    nop
.global provider_read
provider_read:
    li $v0,4003
    b provider_syscall
    nop
.global provider_close
provider_close:
    li $v0,4006
provider_syscall:
    syscall
    beq $a3,$zero,1f
    nop
    subu $v0,$zero,$v0
1:  jr $ra
    nop
