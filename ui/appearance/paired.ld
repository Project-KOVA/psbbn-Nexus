/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
SECTIONS {
    .text 0xa0d000 : { *(.text .text.*) *(.rodata .rodata.*) }
    .bss 0xa14000 (NOLOAD) : { *(.bss .bss.* COMMON) state_end = .; }
    /DISCARD/ : { *(*) }
}
