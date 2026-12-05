/* SPDX-License-Identifier: MIT. Byte-only worker/dashboard reply. */
#ifndef NEXUS_PS1_ASSIGNMENT_H
#define NEXUS_PS1_ASSIGNMENT_H
struct nx_ps1_set_choice {
    char uri[40], digest[65];
    unsigned char count, initial, multiple, assigned, active;
    char member[4][72];
};
#endif
