/* SPDX-License-Identifier: MIT. Fixed internal exFAT card identities. */
#ifndef NEXUS_VMC_FIXED_H
#define NEXUS_VMC_FIXED_H
#include "nexus_mmce_internal.h"
#define NXV_FIXED_DEVICE NX_MMCE_INTERNAL_PATH
#define NXV_FIXED_COUNT 4
#define NXV_FIXED_PS2_SLOT1 "/VMC/NEXUS64.bin"
#define NXV_FIXED_PS2_SLOT2 "/VMC/NEXUS64-2.bin"
#define NXV_FIXED_PS1_SLOT1 "/POPS/CARDS/NX_SHARED/card0.vmc"
#define NXV_FIXED_PS1_SLOT2 "/POPS/CARDS/NX_SHARED/card1.vmc"
#define NXV_FIXED_PATHS(prefix) {prefix NXV_FIXED_PS2_SLOT1, prefix NXV_FIXED_PS2_SLOT2, \
                                prefix NXV_FIXED_PS1_SLOT1, prefix NXV_FIXED_PS1_SLOT2}
#define NXV_CREATOR_LOCK "/opt0/bn/nexus/vmc/create-preview.lock"
#define NXV_LIBRARY_LOCK "/opt0/bn/nexus/library/lock"
#define NXV_PS1_LOCK "/opt0/bn/nexus/library/ps1/lock"
#define NXV_APPS_LOCK "/opt0/bn/nexus/apps/lock"
#endif
