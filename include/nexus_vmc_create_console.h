/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_VMC_CREATE_CONSOLE_H
#define NEXUS_VMC_CREATE_CONSOLE_H
#define NXVC_CREATE_ENABLED "/opt0/bn/nexus/vmc/create-console.cap"
#define NXVC_CREATE_TOKEN "Nexus internal exFAT VMC 1\n"
#define NXVC_CREATE_JOURNAL "/opt0/bn/nexus/vmc/card-create.txn"
#define NXVC_FIXED_ENABLED "/opt0/bn/nexus/vmc/fixed-cards.cap"
#define NXVC_PROVISION_FIXED_ARG "provision-fixed"
#define NXVC_EDIT_SAVE_ARG "edit-save"

/* Progress bytes on the creator's stdout socket. These are independent of
 * the worker exit codes and the persisted journal format. */
enum nxvc_create_step {
    NXVC_STEP_START = 1, NXVC_STEP_LOCKS, NXVC_STEP_DEVICE, NXVC_STEP_LAYOUT,
    NXVC_STEP_SYNC, NXVC_STEP_ATA, NXVC_STEP_TEMPLATE, NXVC_STEP_PLAN,
    NXVC_STEP_SEAL, NXVC_STEP_JOURNAL, NXVC_STEP_WRITE, NXVC_STEP_PUBLISH,
    NXVC_STEP_READBACK, NXVC_STEP_VOLUME, NXVC_STEP_COUNT
};
#endif
