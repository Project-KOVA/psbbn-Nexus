/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
.set noreorder
.text
.global guest_call
guest_call:
    move    $t9, $a0
    move    $a0, $a1
    move    $a1, $a2
    move    $a2, $a3
    lw      $a3, 16($sp)
    jr      $t9
     nop

.global guest_call5
guest_call5:
    move    $t9, $a0
    move    $a0, $a1
    move    $a1, $a2
    move    $a2, $a3
    lw      $a3, 16($sp)
    lw      $t0, 20($sp)
    sw      $t0, 16($sp)
    jr      $t9
     nop

.global collection_free_file
collection_free_file:
    lui     $t9, 0x100e
    lw      $t9, -0x686c($t9)  /* free, same imported slot used by load_file */
    jr      $t9
     nop

/* Linux o32 times(2), monotonic elapsed ticks (the pinned kernel has HZ=100). */
.global collection_ticks
collection_ticks:
    addiu   $sp, $sp, -32
    move    $a0, $sp
    li      $v0, 4043
    syscall
    jr      $ra
     addiu  $sp, $sp, 32

/* Linux o32 syscall with three arguments and a negative errno on failure. */
.global collection_settings_syscall
collection_settings_syscall:
    move    $v0, $a0
    move    $a0, $a1
    move    $a1, $a2
    move    $a2, $a3
    syscall
    beqz    $a3, 1f
     nop
    subu    $v0, $zero, $v0
1:  jr      $ra
     nop
