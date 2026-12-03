ENTRY(refresh_status)
guest_call = 0xa18930;
collection_settings_syscall = 0xa18998;
refresh = 0xbc01d0;
SECTIONS {
    . = 0xb17cc0;
    .status : { *(.text.refresh_status) *(.text.poll_refresh*) *(.text.cells*) *(.text.character*) *(.text.matches*) *(.rodata*) }
    ASSERT(SIZEOF(.status) <= 0x340, "status callback exceeds RX padding")
    /DISCARD/ : { *(.text.entry) *(.reginfo) *(.MIPS.abiflags) *(.comment) *(.pdr) *(.eh_frame*) }
}
