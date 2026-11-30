/* SPDX-License-Identifier: MIT
 * Called after each core's existing IGR cleanup/reset and hook removal.
 * Start firmware with no app, Browser-only or relaunch arguments. This is a
 * firmware warm restart, not a claimed electrical reset or proven HDD boot.
 */
static void nx_igr_restart(void)
{
    ExecOSD(0, NULL);
    /* A returned firmware call must not resume a game or retry its launch. */
    for (;;) SleepThread();
}
