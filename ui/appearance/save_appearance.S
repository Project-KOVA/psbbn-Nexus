/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Invoked on the PSBBN XML loader's original local page argument. */
.set noreorder
.set noat
.text
.global save_appearance
save_appearance:
    sw      $v1, 0($s0)
    lw      $a1, 0x20($s5)
    lw      $t1, -16($a1)
    sltiu   $t2, $t1, 5
    bnez    $t2, resume_loader
     move   $t0, $a1
    lw      $t2, 0($t0)
    lui     $t3, 0x656c
    ori     $t3, $t3, 0x6966          /* "file" */
    bne     $t2, $t3, start_match
     lbu    $t2, 4($t0)
    li      $t3, 58                   /* ':' */
    bne     $t2, $t3, start_match
     nop
    addiu   $t0, $t0, 5
    addiu   $t1, $t1, -5

start_match:
    /* Ordinary pages leave through the same continuation. */
    la      $t2, choices
    la      $t3, choices_end
next_choice:
    beq     $t2, $t3, resume_loader
     nop
    lw      $t4, 0($t2)
    lw      $t5, 4($t2)
    bne     $t4, $t1, reject_choice
     move   $t6, $t0
match_byte:
    lbu     $t7, 0($t5)
    lbu     $t8, 0($t6)
    bne     $t7, $t8, reject_choice
     addiu  $t4, $t4, -1
    addiu   $t5, $t5, 1
    bnez    $t4, match_byte
     addiu  $t6, $t6, 1
    b       save_choice
     nop
reject_choice:
    b       next_choice
     addiu  $t2, $t2, 16

save_choice:
    addiu   $sp, $sp, -96
    sw      $t2, 80($sp)
    la      $t3, pending_template
    addiu   $t4, $sp, 16
copy_pending:
    lbu     $t5, 0($t3)
    sb      $t5, 0($t4)
    addiu   $t3, $t3, 1
    bnez    $t5, copy_pending
     addiu  $t4, $t4, 1

    /* Use a per-thread Linux PID for the temporary name and publish with rename. */
    li      $v0, 4020                 /* getpid */
    syscall
    addiu   $t4, $sp, 16 + (pending_end - pending_template - 2)
    li      $t5, 8
write_pid:
    andi    $t6, $v0, 15
    addiu   $t6, $t6, 65              /* A through P */
    sb      $t6, 0($t4)
    srl     $v0, $v0, 4
    addiu   $t4, $t4, -1
    addiu   $t5, $t5, -1
    bnez    $t5, write_pid
     nop

    /* Remove a stale temporary link left by a reused PID. */
    addiu   $a0, $sp, 16
    li      $v0, 4010                 /* unlink */
    syscall
    lw      $t2, 80($sp)
    lw      $a0, 8($t2)
    addiu   $a1, $sp, 16
    li      $v0, 4083                 /* symlink */
    syscall
    bnez    $a3, save_finished
     nop
    lw      $t2, 80($sp)
    addiu   $a0, $sp, 16
    lw      $a1, 12($t2)
    li      $v0, 4038                 /* rename */
    syscall
    beqz    $a3, save_finished
     nop
    addiu   $a0, $sp, 16
    li      $v0, 4010                 /* unlink */
    syscall
save_finished:
    addiu   $sp, $sp, 96

resume_loader:
    lw      $a1, 0x20($s5)
    j       0x005ab418
     nop

.macro choice group, preset, target, palette=
    .word   .Luri_end\@ - .Luri\@ - 1, .Luri\@, .Llink\@, \target
    .pushsection .rodata.strings
.Luri\@:
    .asciz  "/opt0/bn/script/nexus-\group\()-\preset\().xml"
.Luri_end\@:
.Llink\@:
    .asciz  "../\group\()/\preset"
.Llink_end\@:
    .popsection
    .ifnb \palette
    .pushsection .rodata.palette_choices
    .word   .Llink_end\@ - .Llink\@ - 1, .Llink\@, \palette
    .popsection
    .endif
.endm

.section .rodata.palette_choices
.balign 4
palette_choices:

.section .rodata
.balign 4
choices:
    .include "appearance-choices.inc"
choices_end:
crystals_state:
    .asciz  "/opt0/bn/nexus/appearance/state/crystals"
accents_state:
    .asciz  "/opt0/bn/nexus/appearance/state/accents"
pending_template:
    .asciz  "/opt0/bn/nexus/appearance/state/.apply-00000000"
pending_end:

.section .rodata.palette_choices
palette_choices_end:

.section .text.palette,"ax",@progbits
.balign 4
tint_set_color:
    lui     $t9, 0x004c
    ori     $t9, $t9, 0x7440
    b       tint_label
     li     $t0, 20
tint_anim_color:
    lui     $t9, 0x004c
    ori     $t9, $t9, 0xa3c0
    b       tint_label
     li     $t0, 32

tint_label:
    lw      $t1, 0($a1)
    bne     $t0, $t1, original_color
     nop
    lw      $t1, 8($a1)
    lw      $t2, 12($a1)
    lw      $t3, 16($a1)
    bne     $t1, $t2, accent_label
     nop

    /* Known yellow headings are sometimes rendered as a plane holding text. */
    li      $t4, 0x3f66e979
    li      $t5, 0x3e5c28f6
    bne     $t1, $t4, check_guide_title
     nop
    beq     $t3, $t5, check_title_script
     nop
    b       check_yellow_label
     nop
check_guide_title:
    li      $t4, 0x3f66e2eb
    li      $t5, 0x3e5cc63f
    bne     $t1, $t4, check_yellow_label
     nop
    bne     $t3, $t5, check_yellow_label
     nop

check_title_script:
    lwl     $t2, 3($a0)
    lwr     $t2, 0($a0)
    lwl     $t4, 15($t2)
    lwr     $t4, 12($t2)
    lwl     $t5, 19($t2)
    lwr     $t5, 16($t2)
    la      $t6, heading_scripts
    la      $t7, heading_scripts_end
next_heading_script:
    beq     $t6, $t7, check_label_object
     nop
    lw      $t8, 0($t6)
    bne     $t4, $t8, skip_heading_script
     lw     $t8, 4($t6)
    beq     $t5, $t8, white_heading
     nop
skip_heading_script:
    b       next_heading_script
     addiu  $t6, $t6, 8

check_yellow_label:
    bnez    $t3, accent_label
     nop
    /* An exact yellow family is also used for art. Confirm the object is text. */
    la      $t4, yellow_label_values
    la      $t5, yellow_label_values_end
next_yellow_value:
    beq     $t4, $t5, accent_label
     nop
    lw      $t6, 0($t4)
    bne     $t1, $t6, next_yellow_value
     addiu  $t4, $t4, 4
    b       check_label_object
     nop

accent_label:
    /* Restrict user accent colors to the signed top_list script's item labels. */
    lwl     $t2, 3($a0)
    lwr     $t2, 0($a0)             /* AMX::base */
    lwl     $t3, 15($t2)
    lwr     $t3, 12($t2)            /* Code offset */
    li      $t4, 2644
    bne     $t3, $t4, original_color
     lwl    $t3, 19($t2)
    lwr     $t3, 16($t2)            /* Data offset */
    li      $t4, 64976
    bne     $t3, $t4, original_color
     lw     $t1, 8($a1)
    lw      $t2, 12($a1)
    lw      $t3, 16($a1)
    li      $t4, 0x3e5c28f6         /* Enabled label RGB */
    li      $t5, 0x3f353f7d
    li      $t6, 0x3f7fbe77
    bne     $t1, $t4, check_dim
     nop
    bne     $t2, $t5, original_color
     nop
    bne     $t3, $t6, original_color
     move   $t7, $zero
    b       read_accent
     nop
check_dim:
    li      $t4, 0x3cf5c28f         /* Disabled label RGB */
    li      $t5, 0x3e3851ec
    li      $t6, 0x3eb851ec
    bne     $t1, $t4, original_color
     nop
    bne     $t2, $t5, original_color
     nop
    bne     $t3, $t6, original_color
     li     $t7, 12

.macro save_color_arguments
    addiu   $sp, $sp, -112
    sw      $ra, 104($sp)
    sw      $a0, 100($sp)
    sw      $a1, 96($sp)
    sw      $t9, 92($sp)
    sw      $t7, 88($sp)
.endm

read_accent:
    save_color_arguments
    la      $a0, accents_state
    addiu   $a1, $sp, 56
    li      $a2, 24
    li      $v0, 4085               /* readlink */
    syscall
    bnez    $a3, unchanged_color
     nop

    la      $t0, palette_choices
    la      $t1, palette_choices_end
next_palette:
    beq     $t0, $t1, unchanged_color
     nop
    lw      $t2, 0($t0)
    lw      $t3, 4($t0)
    bne     $v0, $t2, reject_palette
     addiu  $t4, $sp, 56
match_palette:
    lbu     $t5, 0($t3)
    lbu     $t6, 0($t4)
    bne     $t5, $t6, reject_palette
     addiu  $t2, $t2, -1
    addiu   $t3, $t3, 1
    bnez    $t2, match_palette
     addiu  $t4, $t4, 1
    b       new_color
     lw     $t6, 8($t0)
reject_palette:
    b       next_palette
     addiu  $t0, $t0, 12

white_heading:
    move    $t7, $zero
    save_color_arguments
    b       apply_white
     nop

check_label_object:
    move    $t7, $zero
    save_color_arguments
    lw      $a0, 4($a1)
    li      $t9, 0x004b5930         /* ObjectTable::Get */
    jalr    $t9
     nop
    beqz    $v0, unchanged_color
     nop
    lw      $t0, 0x10($v0)         /* Object's primary vtable */
    li      $t1, 0x100ca698         /* Label */
    beq     $t0, $t1, apply_white
     nop
    li      $t1, 0x100ca9b0         /* MultilineLabel */
    beq     $t0, $t1, apply_white
     nop
    li      $t1, 0x100ca838         /* TextField */
    bne     $t0, $t1, unchanged_color
     nop
apply_white:
    la      $t6, white_palette

new_color:
    /* Pass a private copy so the script's own argument cells remain intact. */
    lw      $a0, 100($sp)
    lw      $t0, 96($sp)
    addiu   $a1, $sp, 16
    lw      $t2, 0($t0)
    addu    $t2, $t2, $t0
    move    $t3, $a1
copy_args:
    lw      $t4, 0($t0)
    sw      $t4, 0($t3)
    addiu   $t3, $t3, 4
    bne     $t0, $t2, copy_args
     addiu  $t0, $t0, 4
    lw      $t7, 88($sp)
    addu    $t6, $t6, $t7
    lw      $t0, 0($t6)
    lw      $t1, 4($t6)
    lw      $t2, 8($t6)
    sw      $t0, 8($a1)
    sw      $t1, 12($a1)
    sw      $t2, 16($a1)
    lw      $t9, 92($sp)
    jalr    $t9
     nop
    lw      $ra, 104($sp)
    jr      $ra
     addiu  $sp, $sp, 112

unchanged_color:
    lw      $ra, 104($sp)
    lw      $a0, 100($sp)
    lw      $a1, 96($sp)
    lw      $t9, 92($sp)
    addiu   $sp, $sp, 112
original_color:
    jr      $t9
     nop

.section .rodata.palette
.balign 4
amber_palette:
    .float  1.0, 0.64, 0.16
    .float  0.42, 0.24, 0.055
violet_palette:
    .float  0.77, 0.53, 1.0
    .float  0.27, 0.14, 0.43
green_palette:
    .float  0.32, 1.0, 0.55
    .float  0.07, 0.38, 0.17
red_palette:
    .float  1.0, 0.20, 0.13
    .float  0.43, 0.055, 0.035
white_palette:
    .float  1.0, 1.0, 1.0
yellow_label_values:
    .word   0x3f800000, 0x3f48c7e3, 0x3f733333, 0x3f4ccccd, 0x3f35c28f, 0x3f19999a
yellow_label_values_end:

/* Code and data offsets of signed scripts with audited yellow text headings. */
heading_scripts:
    .word   2788, 89048             /* game/game */
    .word   2092, 43136             /* help/help */
    .word   2980, 84520             /* movie/movie */
    .word   2572, 58936             /* movie/movie_dialog */
    .word   2692, 58628             /* movie/movie_player */
    .word   2476, 79472             /* music/music */
    .word   1924, 52608             /* music/music_dialog */
    .word   2644, 107928            /* music/music_player */
    .word   3148, 145264            /* photo/photo */
    .word   1516, 25076             /* system/navimenu/navimenu */
    .word   2644, 64976             /* top_list */
    .word   2812, 102624            /* utility/browser */
    .word   1204, 15568             /* utility/browser_fileinfo */
    .word   3628, 151376            /* utility/browser_thumb */
    .word   364, 2256               /* utility/menu/title */
    .word   1228, 16748             /* guide/text_tex and feegaguide/text_tex */
heading_scripts_end:
