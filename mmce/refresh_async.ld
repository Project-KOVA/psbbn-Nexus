ENTRY(refresh_menu)
guest_call = 0xa18930;
collection_settings_syscall = 0xa18998;
refresh = 0xbc01d0;
SECTIONS {
    . = 0xa1cc20;
    .menu : { *(.text.entry) *(.text*) *(.rodata*) *(.data*) }
    ASSERT(SIZEOF(.menu) <= 0x3e0, "refresh callback exceeds the existing alignment gap")
    /DISCARD/ : { *(.reginfo) *(.MIPS.abiflags) *(.comment) *(.pdr) *(.eh_frame*) }
}
