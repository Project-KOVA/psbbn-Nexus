/* SPDX-License-Identifier: AFL-2.0 */
#ifndef NEXUS_MMCE_DEV9_H
#define NEXUS_MMCE_DEV9_H

/* Both results are non-resident IOP module exits. The successful result
 * is also the Linux boot-info PCIC value for the expansion bay. */
#define NEXUS_DEV9_UNAVAILABLE 1
#define NEXUS_DEV9_EXPBAY 3
#define NEXUS_DEV9_HDD_PRESENT 0x0100u

#endif
