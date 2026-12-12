/* O32 XML loader bridge. The original file buffer, signing key and output
 * length are the first five arguments. Use the remaining outgoing slots
 * for the resolved path, page URI and current PSML version. */
    .set noreorder
    .section .text.entry,"ax",@progbits
    .globl nx_script_cache_entry
nx_script_cache_entry:
    lw $t0,48($sp)
    sw $t0,20($sp)
    lw $t0,32($s5)
    sw $t0,24($sp)
    lw $t0,128($s5)
    j nx_verify_menu_script
    sw $t0,28($sp)
