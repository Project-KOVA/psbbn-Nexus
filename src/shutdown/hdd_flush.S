/* SPDX-License-Identifier: MIT */
/* Linux PS2 o32. Drain the fixed internal ATA drive after all volumes are
 * read-only. ide_wait_cmd returns only after the command has completed. */
    .set noreorder
    .text
    .globl _start
    .ent _start
_start:
    la      $a0, drive
    move    $a1, $zero               /* O_RDONLY */
    li      $v0, 4005                /* open */
    syscall
    bnez    $a3, failure
     move   $s0, $v0

    move    $a0, $s0
    li      $a1, 0x031f              /* HDIO_DRIVE_CMD */
    la      $a2, request
    li      $v0, 4054                /* ioctl */
    syscall
    bnez    $a3, failure
     nop
    bnez    $v0, failure
     nop
    lbu     $t0, request             /* returned ATA status */
    andi    $t1, $t0, 0x40           /* DRDY */
    beqz    $t1, failure
     nop
    andi    $t0, $t0, 0xa9           /* BSY | DF | DRQ | ERR */
    bnez    $t0, failure
     nop

    move    $a0, $s0
    li      $v0, 4006                /* close */
    syscall
    bnez    $a3, failure
     move   $a0, $zero
    b       finish
     nop
failure:
    li      $a0, 1
finish:
    li      $v0, 4001                /* exit */
    syscall
    break   0
    .end _start

    .section .rodata
drive:
    .asciz "/dev/hda"
    .data
request:
    .byte 0xe7, 0, 0, 0             /* ATA FLUSH CACHE, no data transfer */
