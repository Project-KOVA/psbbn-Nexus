/* SPDX-License-Identifier: MIT */
static _Noreturn void nx_igr_restart(void)
{
    /* The resident cores disable the SDK's execution-argument setup. Use
     * their original firmware exit syscall after IOP and hook cleanup. */
    KExit(0);
}
