/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_LIBRARY_POLICY_H
#define NEXUS_LIBRARY_POLICY_H
#include <stddef.h>
enum { NX_CORE_NEUTRINO=1, NX_CORE_OPL=2, NX_CORE_BOTH=3 };
/* NXLP1 blocks both cores. NXLP2 lines are N|ID, O|ID or B|ID denials.
 * The parser rejects the whole policy on malformed or duplicate entries. */
int nx_library_policy_valid(const char *data,size_t size);
/* Lookup requires the validated buffer with a trailing NUL appended. */
unsigned nx_library_policy_cores(const char *data,const char *id);
int nx_library_policy_settings(const char *data,const char *id,const char *settings);
#endif
