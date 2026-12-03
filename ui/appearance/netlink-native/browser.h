/* SPDX-License-Identifier: MIT */
#ifndef NETLINK_BROWSER_H
#define NETLINK_BROWSER_H
_Static_assert(sizeof(unsigned int) == 4, "GS pixels require 32 bits");

typedef enum { BACK, OPEN, OPTIONS, UP, DOWN, PREV_PAGE, NEXT_PAGE,
               PREV_LETTER, NEXT_LETTER, PLAY_DISC, SOURCES, SHOW_ACTIVITY } Action;
int browser_input(Action action); /* zero requests return to the caller */
typedef enum { DISC_ABSENT, DISC_DIFFERENT, DISC_UNREADABLE } DiscError;
DiscError play_disc(const char *expected);
const char *browser_disc_request(void);
void browser_disc_error(DiscError error);
int browser_home(void);
int browser_draw(unsigned int *pixels);
#endif
