/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
SECTIONS {
    .text 0xa00e00 : { *(.text .text.*) *(.rodata .rodata.*) }
    .bss 0xa10000 (NOLOAD) : { *(.bss .bss.* COMMON) state_end = .; }
    /DISCARD/ : { *(*) }
}
