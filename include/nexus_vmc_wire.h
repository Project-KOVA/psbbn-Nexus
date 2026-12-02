/* SPDX-License-Identifier: MIT. Dedicated VMC worker protocol, little endian.
 * No native pointer, path or host ABI structure crosses the pipe.
 */
#ifndef NEXUS_VMC_WIRE_H
#define NEXUS_VMC_WIRE_H
#include "nexus_vmc.h"
#define NXVW_MAGIC 0x5756584eu
#define NXVW_COMMAND_MAGIC 0x4356584eu
#define NXVW_VERSION 1u
#define NXVW_HEADER_BYTES 40u
#define NXVW_COMMAND_BYTES 24u
#define NXVW_SAVE_BYTES 76u
#define NXVW_ICON_PREFIX_BYTES 128u
#define NXVW_MAX_PAYLOAD (128u+964u+196608u)
enum { NXVW_CARD=1,NXVW_ROW=2,NXVW_READY=3,NXVW_INFO=4,NXVW_ICON=5,NXVW_ERROR=6,NXVW_CLOSED=7 };
enum { NXVW_GET_INFO=1,NXVW_GET_ICON=2,NXVW_CLOSE=3 };
typedef struct {
    nxv_u64 session;
    nxv_u32 type,request,index,payload_bytes;
    int status;
} nxvw_frame;
/* Caller owns fixed bounded staging memory, requires an exact frame and never
 * publishes rows before READY. Retired generations reject all their frames. */
int nxvw_decode_header(const unsigned char *,size_t,nxv_u64 expected_session,nxvw_frame *);
int nxvw_validate_payload(const nxvw_frame *,const void *,size_t);
/* Output: magic, version, type, session low/high, request, save index, signed
 * status, payload length, reserved zero. CARD payload has six u32 counts.
 * ROW/INFO: name[33]+zero pad to36, mode, attributes, created[8], modified[8],
 * file_count, logical_bytes, allocated_clusters, raw directory-entry count.
 * ICON: SJIS title[65]+pad to68, break, reason, model length, decoded model
 * bytes, texture bytes, model name[33]+pad to124, sys length; then sys/model.
 * READY commits the complete initial list; never publish partial ROW frames.
 * Input: command magic, version, opcode, strictly increasing nonzero request,
 * index, reserved zero. INFO/ICON require index<validated save_count.
 * Unknown opcodes are rejected. There is no mutation or raw-path command.
 */
#endif
