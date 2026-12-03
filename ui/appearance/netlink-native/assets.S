.section .rodata
.balign 128
.global ring_rgba
ring_rgba: .incbin "/out/ring.rgba"
.balign 16
.global boards_z
boards_z: .incbin "/out/boards.z"
