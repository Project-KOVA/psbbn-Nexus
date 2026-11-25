/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#include "nexus_abi_numbers.h"
    .set noreorder
    .text
    .globl nx_raw_fstat64
    .ent nx_raw_fstat64
nx_raw_fstat64:
    li $2,NX_NR_FSTAT64
    syscall
    beq $7,$0,1f
    nop
    subu $2,$0,$2
1:
    jr $31
    nop
    .end nx_raw_fstat64
