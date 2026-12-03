/* SPDX-License-Identifier: MIT
 * An o32 call boundary lets the kernel use the caller's scratch registers.
 */
.set noreorder
.text
.globl menu_syscall
menu_syscall:
    move $v0,$a0
    move $a0,$a1
    move $a1,$a2
    move $a2,$a3
    syscall
    beq $a3,$zero,1f
    nop
    subu $v0,$zero,$v0
1:  jr $ra
    nop
