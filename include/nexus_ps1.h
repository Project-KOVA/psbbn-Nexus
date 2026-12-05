/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_PS1_H
#define NEXUS_PS1_H
#include <stddef.h>
#include <stdint.h>

#define NX_PS1_TOKEN_BYTES 177u
#define NX_PS1_PATH_BYTES 67u
#define NX_PS1_IMAGE_MAX 0x7fffffffU
#define NX_PS1_EXEC "hdd0:PP.NEXUS.PSX:pfs:/psxcore/psxcore.elf"
#define NX_PS1_SHARED_DIR "/POPS/CARDS/NX_SHARED"
#define NX_PS1_CARD_DEFAULT_NAME "card-default"
#define NX_PS1_CARD_CHOICE_PREFIX "choice-"
#define NX_PS1_CARD_CHOICE_MAGIC "NXPC"
enum { NX_PS1_USE_DEFAULT, NX_PS1_USE_VIRTUAL, NX_PS1_USE_PHYSICAL, NX_PS1_CHOICE_MISSING };
enum {
    NX_PS1_CARD_GAME = 0,
    NX_PS1_CARD_SHARED = 1,
    NX_PS1_CARD_PHYSICAL_READ = 2,
    NX_PS1_CARD_PHYSICAL_WRITE = 4,
    NX_PS1_CARD_PHYSICAL = NX_PS1_CARD_PHYSICAL_READ | NX_PS1_CARD_PHYSICAL_WRITE,
    NX_PS1_CARD_MODE_MAX = NX_PS1_CARD_PHYSICAL_WRITE | NX_PS1_CARD_SHARED
};
/* In-process data, never serialize the native struct. Token integers are LE.
 * Marker is PsxCore's 16-byte volume identity, not the exFAT serial.
 * modified_token is Nexus's packed exFAT timestamp, not a POSIX timestamp. */
struct nx_ps1_request {
    uint64_t id, modified_token, volume_offset, volume_bytes;
    uint32_t image_bytes, volume_serial;
    unsigned card_mode;
    unsigned char volume_id[16], header_sha1[20];
    unsigned char set_sha256[32]; /* Zero for standalone VCDs. */
    char path[NX_PS1_PATH_BYTES]; /* relative POPS/...VCD, UTF-8 bytes */
};
struct nx_ps1_arguments {
    char file[80], cards[2][80], volume[33];
    char descriptor[96];
    char *argv[19];
    int argc;
};
/* Failed encodes/decodes clear the output. Callers must use distinct buffers. */
int nx_ps1_request_valid(const struct nx_ps1_request *request);
int nx_ps1_token_encode(const struct nx_ps1_request *request, char out[NX_PS1_TOKEN_BYTES]);
int nx_ps1_token_decode(const char *token, struct nx_ps1_request *out);
/* Dashboard-side observation match includes geometry, timestamp and header.
 * The native guard separately documents the fields available after reset. */
int nx_ps1_selected_match(const struct nx_ps1_request *expected, const struct nx_ps1_request *observed);
int nx_ps1_arguments_build(const struct nx_ps1_request *request, struct nx_ps1_arguments *out);
int nx_ps1_descriptor_path(const unsigned char digest[32], char out[96]);
#endif
