/* The worker validates the title, descriptor, card binding and current volume. */
#include "../../include/nexus_ps1_assignment.h"
static struct nx_ps1_set_choice disc_choice;
static int settings_group_count(void)
{
    char path[] = "/opt0/bn/nexus/library/ps1/group-0000000000000000";
    unsigned char count;
    if (!settings_managed_record(options.url,'P')) return 0;
    for (unsigned i=0;i<16;++i)
        path[sizeof(path)-17+i]=(char)options.url[sizeof("pfs:/PP.NEXUS.P")-1+i];
    return read_title_state(path,&count,1)==1 && count>=2 && count<=4 ? count : 0;
}

static int settings_has_disc_set(void)
{
    char path[] = "/opt0/bn/nexus/library/ps1/set-0000000000000000";
    unsigned char digest[32];
    if (!settings_managed_record(options.url, 'P')) return -1;
    for (unsigned i = 0; i < 16; ++i)
        path[sizeof(path)-17+i] = (char)options.url[sizeof("pfs:/PP.NEXUS.P")-1+i];
    return read_title_state(path, digest, sizeof(digest));
}

static int settings_set_command(const char *action, const char *argument)
{
    char command[176];
    const char *prefix = "/opt0/bn/nexus/library/ps1/worker ";
    unsigned i, used = 0;
    if (!settings_managed_record(options.url, 'P')) return 0;
    if (argument == disc_choice.digest) {
        for (i = 0; i < 64; ++i)
            if (!((argument[i] >= '0' && argument[i] <= '9') ||
                  (argument[i] >= 'a' && argument[i] <= 'f'))) return 0;
        if (argument[64]) return 0;
    }
    while (*prefix) command[used++] = *prefix++;
    while (*action) command[used++] = *action++;
    command[used++] = ' ';
    for (i = 0; options.url[i]; ++i) command[used++] = (char)options.url[i];
    if (argument) {
        command[used++] = ' ';
        while (*argument) command[used++] = *argument++;
    }
    command[used] = 0;
    return guest_call(0x911ba0, command, 0, 0, 0) == 0;
}

static void settings_set_list(int next)
{
    unsigned i;
    int result = settings_set_command("sets", next ? disc_choice.digest : 0);
    disc_choice.count = disc_choice.active = disc_choice.multiple = 0;
    disc_choice.assigned = 1; /* Unknown until a complete reply is read. */
    settings.stock_page = SETTINGS_CLOSED;
    if (result && read_title_state("/opt0/bn/nexus/library/ps1/set-choice",
            (unsigned char *)&disc_choice, sizeof(disc_choice)) == sizeof(disc_choice) &&
        disc_choice.count <= 4 && (!disc_choice.count || (disc_choice.count >= 2 &&
        disc_choice.initial < disc_choice.count))) {
        for (i = 0; i < sizeof(disc_choice.uri) && disc_choice.uri[i] == options.url[i]; ++i)
            if (!disc_choice.uri[i]) {
                for (i = 0; i < disc_choice.count; ++i)
                    disc_choice.member[i][sizeof(disc_choice.member[i])-1] = 0;
                settings.status = disc_choice.count ? "Disc order shown below"
                    : "No set for this title and card pair";
                return;
            }
    }
    disc_choice.count = disc_choice.multiple = disc_choice.active = 0;
    disc_choice.assigned = 1;
    settings.status = "Could not read disc sets";
}

static const char *settings_set_row(int row, int *checked, int *disabled)
{
    if (!row) { *checked = !disc_choice.assigned; return settings.disc_count ? "Automatic disc set" : "Single disc"; }
    if (row == 1) { *checked = disc_choice.active; return "Use this disc set"; }
    if (row == 2) { *disabled = !disc_choice.multiple; return "Next disc set"; }
    *checked = (unsigned)(row-3) == disc_choice.initial;
    *disabled = 1;
    return disc_choice.member[row-3];
}

static void settings_set_confirm(void)
{
    if (settings.cursor == 2 && disc_choice.multiple) {
        settings_set_list(1);
        return;
    }
    if (settings.cursor > 1) return;
    if (settings_set_command("assign", settings.cursor ? disc_choice.digest : "single")) {
        disc_choice.assigned = disc_choice.active = settings.cursor != 0;
        settings.stock_page = SETTINGS_CLOSED;
        settings.status = settings.cursor ? "Disc set assigned" :
            settings.disc_count ? "Automatic disc set restored" : "Single-disc launch saved";
    } else settings.status = "Could not save disc assignment";
}
