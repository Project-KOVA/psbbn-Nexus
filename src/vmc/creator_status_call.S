/* SPDX-License-Identifier: MIT */
    .set noreorder
    .abicalls
    .text
    .globl nxvr_status_native
nxvr_status_native:
    li      $28, 0x100d9910
    or      $25, $4, $0
    or      $4, $5, $0
    jr      $25
     or     $5, $6, $0
