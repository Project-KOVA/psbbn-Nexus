/* SPDX-License-Identifier: MIT */
#include <stdint.h>

enum {
    AMX_ALLOT = 0x78b1f0, AMX_RELEASE = 0x78b938,
    DISP_2D = 0x4c2bd8, VALID = 0x4c2cb8, SET_COLOR = 0x4c7440,
    SET_OPTION = 0x4c7b30, SET_TEXT = 0x4c81f0, GET_SYSTEM = 0x51b0a0,
    LOCAL_TIME = 0x521b28, LOCAL_DATE = 0x521cb8, STOCK_FORMAT_DATE = 0x4963b8,
    TIME_FORMAT = 717, DATE_FORMAT = 718,
    NAVIGATOR_POLL = 0x24f0, NAVIGATOR_CODE = 1516, NAVIGATOR_DATA = 25076,
    CLOCK_INTERVAL = 100, TEXT_CELLS = 16,
};

extern int guest_call(uint32_t entry, void *amx, uintptr_t a1, uintptr_t a2, uintptr_t a3);
extern unsigned collection_ticks(void);
extern int prior_receive(void *amx, const int *args);
extern int label_under(void *amx, int parent, float x, float y, int size);

static struct {
    int parent, time_label, date_label;
    unsigned next_read;
    unsigned shown_time, shown_date;
} clock;

static int native(uint32_t entry, void *amx, const int *args)
{
    return guest_call(entry, amx, (uintptr_t)args, 0, 0);
}

static int real(float value)
{
    union { float value; int bits; } cell = {value};
    return cell.bits;
}

static int tag(const char key[4])
{
    return (uint32_t)key[0] | (uint32_t)key[1] << 8 |
           (uint32_t)key[2] << 16 | (uint32_t)key[3] << 24;
}

static int make_label(void *amx, int parent, float y, int size, int subdued)
{
    int label = label_under(amx, parent, 584, y, size);
    if (label <= 0)
        return 0;
    native(SET_OPTION, amx, (int[]){12, label, tag("HALN"), 2});
    if (subdued)
        native(SET_COLOR, amx, (int[]){20, label, real(.75f), real(.84f), real(.96f), real(1)});
    return label;
}

static int *two_digits(int *output, unsigned value)
{
    *output++ = '0' + value / 10;
    *output++ = '0' + value % 10;
    return output;
}

static void format_time(int *output, unsigned hour, unsigned minute, int twelve_hour)
{
    unsigned h = hour;
    if (twelve_hour) {
        h = hour % 12;
        if (h == 0)
            h = 12;
    }
    if (!twelve_hour || h >= 10)
        *output++ = '0' + h / 10;
    *output++ = '0' + h % 10;
    *output++ = ':';
    output = two_digits(output, minute);
    if (twelve_hour) {
        *output++ = ' ';
        *output++ = hour < 12 ? 'A' : 'P';
        *output++ = 'M';
    }
    *output = 0;
}

static void literal(int *output, const char *message)
{
    while (*message)
        *output++ = (unsigned char)*message++;
    *output = 0;
}

static void update_labels(void *amx, int offset, int *buffer)
{
    int fields[] = {12, offset, offset + 4, offset + 8};
    buffer[0] = buffer[1] = buffer[2] = -1;
    native(LOCAL_TIME, amx, fields);
    unsigned hour = buffer[0], minute = buffer[1], second = buffer[2];
    buffer[0] = buffer[1] = buffer[2] = -1;
    native(LOCAL_DATE, amx, fields);
    unsigned year = buffer[0], month = buffer[1], day = buffer[2];

    /* A local midnight between the two stock calls must not pair yesterday's
     * time with today's date. An unstable sample is retried on the next tick. */
    if ((hour == 23 && minute == 59 && second == 59) ||
        (hour == 0 && minute == 0 && second == 0)) {
        native(LOCAL_TIME, amx, fields);
        if (hour != (unsigned)buffer[0] || minute != (unsigned)buffer[1])
            return;
    }

    int twelve_hour = native(GET_SYSTEM, amx, (int[]){4, TIME_FORMAT}) == 1;
    int date_format = native(GET_SYSTEM, amx, (int[]){4, DATE_FORMAT});
    if ((unsigned)date_format > 2)
        date_format = 0;
    int available = hour < 24 && minute < 60 && second < 60 &&
                    year >= 2000 && year <= 9999 && month >= 1 && month <= 12 &&
                    day >= 1 && day <= 31;
    unsigned time_key = available ? 1 + (hour * 60 + minute) * 2 + twelve_hour : 1u << 31;
    unsigned date_key = available ? ((year * 16 + month) * 32 + day) * 3 + date_format : 1u << 31;
    if (time_key != clock.shown_time || date_key != clock.shown_date) {
        if (available)
            format_time(buffer, hour, minute, twelve_hour);
        else
            literal(buffer, "--:--");
        native(SET_TEXT, amx, (int[]){12, clock.time_label, tag("UTF8"), offset});
        const char *date = available ?
            (const char *)(uintptr_t)(uint32_t)guest_call(STOCK_FORMAT_DATE, (void *)(uintptr_t)year,
                                                         month, day, date_format) :
            "Set clock";
        literal(buffer, date);
        native(SET_TEXT, amx, (int[]){12, clock.date_label, tag("UTF8"), offset});
        clock.shown_time = time_key;
        clock.shown_date = date_key;
    }
}

int navigator_clock_receive(void *amx, const int *args)
{
    int result = guest_call((uintptr_t)prior_receive, amx, (uintptr_t)args, 0, 0);
    const uint32_t *context = amx;
    if (result || args[0] != 20 || context[4] != NAVIGATOR_POLL)
        return result;
    const uint32_t *header = (const void *)(uintptr_t)context[0];
    if (header[3] != NAVIGATOR_CODE || header[4] != NAVIGATOR_DATA)
        return result;

    /* The labels are scene children. The engine destroys them with Navigator. */
    int parent = native(DISP_2D, amx, (int[]){4, 0});
    if (parent <= 0)
        return result;
    unsigned now = collection_ticks();
    if (parent == clock.parent && clock.shown_time && (int32_t)(now - clock.next_read) < 0)
        return result;

    if (parent != clock.parent) {
        clock.parent = parent;
        clock.time_label = clock.date_label = 0;
    }
    if (clock.time_label <= 0 || !native(VALID, amx, (int[]){4, clock.time_label})) {
        clock.time_label = make_label(amx, parent, 47, 22, 0);
        clock.shown_time = 0;
    }
    if (clock.date_label <= 0 || !native(VALID, amx, (int[]){4, clock.date_label})) {
        clock.date_label = make_label(amx, parent, 70, 14, 1);
        clock.shown_date = 0;
    }
    clock.next_read = now + CLOCK_INTERVAL;
    int offset, *buffer;
    if (clock.time_label && clock.date_label &&
        guest_call(AMX_ALLOT, amx, TEXT_CELLS, (uintptr_t)&offset, (uintptr_t)&buffer) == 0) {
        update_labels(amx, offset, buffer);
        guest_call(AMX_RELEASE, amx, offset, 0, 0);
    }
    return result;
}
