/* SPDX-License-Identifier: MIT */
/* EE firmware entry points from the pinned PS2SDK syscall table. */
    .set noreorder
    .text
    .globl nx_igr_firmware_autoboot
nx_igr_firmware_autoboot:
    move    $a0, $zero
    move    $a1, $zero
    addiu   $v1, $zero, 0x7b    /* _ExecOSD with no boot arguments */
    syscall
    move    $a0, $zero
    addiu   $v1, $zero, 4       /* KExit if _ExecOSD returns */
    syscall
1:  b       1b
    nop
