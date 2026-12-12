/* The caller owns the file, its temporary name and the original 192-byte frame. */
    .set noreorder
    .section .text.entry,"ax",@progbits
    .globl nx_cache_entry
nx_cache_entry:
    addiu $a1,$s2,0x248
    addiu $a2,$sp,48
    jal nx_write_cache
    move $a3,$s3
    lw $gp,32($sp)
    bltz $v0,cache_cleanup
    move $s5,$v0
    j cache_finish
    nop

    .text
    .globl nx_writev
nx_writev:
    li $v0,4146              /* Linux MIPS O32 writev */
    syscall
    beqz $a3,1f
    nop
    li $t0,4                 /* EINTR, retry with the original arguments */
    beq $v0,$t0,nx_writev
    nop
    li $v0,-1
1:  jr $ra
    nop

    .globl nx_cache_yield
nx_cache_yield:
    li $gp,0x100d9910
    lw $t9,-11676($gp)       /* existing sleep(0) import */
    jr $t9
    nop
