/* SPDX-License-Identifier: MIT */
enum { SHUTDOWN_IDLE, SHUTDOWN_CONFIRM, SHUTDOWN_DRAIN, SHUTDOWN_STATUS, SHUTDOWN_EXIT };
enum { MSGBOX_OPEN = 0x4b4168, MSGBOX_SYNC = 0x4b5078, SHUTDOWN_EXIT_CODE = 86 };

static const char navigator_shutdown_link[] = "file:/opt0/bn/script/nexus-shutdown.xml";
static const char navigator_shutdown_action[] = "shutdown";
static const char shutdown_backend[] = "/etc/rc.d/nexus-poweroff";
static const char shutdown_flush[] = "/sbin/nexus-hdd-flush";
static struct { int phase, wait_for_save; unsigned deadline; } shutdown_state;

extern int guest_call5(uint32_t entry, uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4);

static int shutdown_dialog(int type, const char *message, const char *yes, const char *no)
{
    /* Flag 0 leaves the signed dialog's default on its second button. */
    return guest_call5(MSGBOX_OPEN, type, (uintptr_t)message, (uintptr_t)yes, (uintptr_t)no, 0);
}

static int shutdown_ready(void)
{
    /* o32 access(X_OK). rc.bn owns the privileged transition after cleanup. */
    return collection_settings_syscall(4033, (uintptr_t)shutdown_backend, 1, 0) == 0 &&
           collection_settings_syscall(4033, (uintptr_t)shutdown_flush, 1, 0) == 0;
}

static void navigator_shutdown_start(void)
{
    if (shutdown_state.phase != SHUTDOWN_IDLE) return;
    if (!shutdown_ready()) {
        shutdown_dialog(1, "Shutdown unavailable.", "OK", "");
        return;
    }
    if (shutdown_dialog(2, "Shut down the console?", "Shut Down", "Cancel")) {
        shutdown_state.wait_for_save = settings_write.pid != 0;
        shutdown_state.phase = SHUTDOWN_CONFIRM;
    }
}

static void navigator_shutdown_poll(void)
{
    if (shutdown_state.phase == SHUTDOWN_CONFIRM) {
        int answer = guest_call(MSGBOX_SYNC, 0, 0, 0, 0);
        if (!answer) return;
        shutdown_state.phase = SHUTDOWN_IDLE;
        if (answer != 1) return;
        shutdown_state.wait_for_save |= settings_write.pid != 0;
        shutdown_state.phase = SHUTDOWN_DRAIN;
        shutdown_state.deadline = collection_ticks() + 300;
    }
    if (shutdown_state.phase == SHUTDOWN_DRAIN) {
        settings_save_poll();
        if (settings_write.pid && (int)(collection_ticks() - shutdown_state.deadline) < 0) return;
        if (settings_write.pid ||
            (shutdown_state.wait_for_save && settings_write.result == SETTINGS_SAVE_FAILED) || !shutdown_ready()) {
            shutdown_state.phase = SHUTDOWN_IDLE;
            shutdown_dialog(1, "Could not finish shutdown. Check settings and try again.", "OK", "");
            return;
        }
        if (!shutdown_dialog(0, "Shutting down...", "", "")) {
            shutdown_state.phase = SHUTDOWN_IDLE;
            return;
        }
        shutdown_state.phase = SHUTDOWN_STATUS;
        shutdown_state.deadline = collection_ticks() + 50;
    }
    if (shutdown_state.phase == SHUTDOWN_STATUS && (int)(collection_ticks() - shutdown_state.deadline) >= 0) {
        shutdown_state.phase = SHUTDOWN_EXIT;
        navigator_request_dashboard_exit();
    }
}

int navigator_finish_dashboard(void)
{
    if (shutdown_state.phase == SHUTDOWN_EXIT) return SHUTDOWN_EXIT_CODE;
    guest_call(0x4d0050, 0, 0, 0, 0); /* Stock bnReboot on every other exit. */
    return 0;
}
