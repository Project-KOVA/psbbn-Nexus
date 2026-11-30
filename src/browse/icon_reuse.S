/* SPDX-License-Identifier: MIT */
    .text
    .set noreorder
    .set noat

    .globl nx_icon_job
nx_icon_job:
    addiu   $sp, $sp, -944
    sw      $ra, 936($sp)
    sw      $zero, 32($sp)
    sw      $zero, 36($sp)
    jalr    $t9                     # Original loadMCSaveDataPS2.
    sw      $zero, 40($sp)
    move    $a0, $v0
    jal     nx_icon_finish_job
    addiu   $a1, $sp, 32
    lw      $ra, 936($sp)
    jr      $ra
    addiu   $sp, $sp, 944

    .globl nx_icon_model
nx_icon_model:
    addiu   $t0, $sp, 2448          # 2416-byte physical loader frame + 32.
    addiu   $sp, $sp, -48
    sw      $ra, 40($sp)
    sw      $t0, 24($sp)
    jalr    $t9                     # Original loadIconPS2.
    sw      $a2, 28($sp)
nx_icon_model_loaded:
    move    $a0, $v0
    lw      $a1, 24($sp)
    jal     nx_icon_finish_model
    lw      $a2, 28($sp)
    lw      $ra, 40($sp)
    jr      $ra
    addiu   $sp, $sp, 48

    .globl nx_icon_read_entry
nx_icon_read_entry:
    lw      $t0, 204($sp)           # Caller saved by stock loadIconPS2.
    lui     $t1, %hi(nx_icon_model_loaded)
    addiu   $t1, $t1, %lo(nx_icon_model_loaded)
    beq     $t0, $t1, 1f
    nop
    jr      $t9                     # All other stock model readers.
    nop
1:
    lw      $a3, 232($sp)           # 208-byte loadIconPS2 frame + 24.
    lw      $t0, 0($s3)             # Old libstdc++ basic_string data pointer.
    addiu   $t1, $sp, 32            # Pinned BBlstat result.
    addiu   $sp, $sp, -48
    sw      $ra, 40($sp)
    sw      $t0, 16($sp)
    jal     nx_icon_read
    sw      $t1, 20($sp)
    lw      $ra, 40($sp)
    jr      $ra
    addiu   $sp, $sp, 48

    .globl nx_icon_stock_read
nx_icon_stock_read:
    lui     $t9, 0x007c
    ori     $t9, $t9, 0x84c0       # BBreadCPP
    jr      $t9
    nop

    .globl nx_icon_alloc
nx_icon_alloc:
    lui     $t9, 0x100d
    lw      $t9, 0x5204($t9)        # Guest malloc GOT entry.
    jr      $t9
    nop

    .globl nx_icon_free
nx_icon_free:
    lui     $t9, 0x100e
    lw      $t9, -0x686c($t9)       # Guest free GOT entry.
    jr      $t9
    nop
