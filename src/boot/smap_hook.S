/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 * SPDX-License-Identifier: MIT
 */

.set noreorder
.set noat
.text
.global nexus_smap_hook
nexus_smap_hook:
    lui     $v0, 0x0100
    lui     $v1, 0x0c40
    ori     $v1, $v1, 0x1402
    lw      $t0, 0x1e28($v0)
    bne     $t0, $v1, resume_exec
     lui    $t0, 0x2402
    sw      $t0, 0x1e28($v0)
    sw      $t0, 0x2340($v0)
    lui     $v0, 0x0101
    ori     $t0, $t0, 1
    sw      $t0, -0x6080($v0)
resume_exec:
    j       0x018002c0
     nop
