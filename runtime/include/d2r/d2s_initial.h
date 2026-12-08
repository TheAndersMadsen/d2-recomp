/* Read-only v96 base-header inspection; never full-save acceptance. */
#ifndef D2R_D2S_INITIAL_H
#define D2R_D2S_INITIAL_H

#include "d2r/d2s.h"

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_D2S_INITIAL_SIZE 335u /* base header ends before quests */

typedef enum d2r_d2s_initial_state {
    D2R_D2S_INITIAL_NONE = 0,
    /* Matches observed initial-save length; does not establish origin. */
    D2R_D2S_INITIAL_INCOMPLETE,
    D2R_D2S_INITIAL_TRUNCATED_HEADER, /* 336..764 bytes */
    D2R_D2S_INITIAL_BODY_UNCHECKED    /* >=765; NOT a validated full save */
} d2r_d2s_initial_state;

typedef struct d2r_d2s_initial_info {
    uint32_t version;
    uint32_t file_size;
    uint32_t checksum;          /* stored; verified against entire buffer */
    char name[D2R_D2S_NAME_LEN + 1]; /* exact 16-byte copy plus NUL */
    uint8_t status;             /* raw byte, no flag semantics inferred */
    uint8_t cls;                /* raw, not range-validated */
    uint8_t level;              /* raw, not range-validated */
    uint8_t truncated;          /* shorter than the full 765-byte header */
    d2r_d2s_initial_state state;
} d2r_d2s_initial_info;

/* Requires a complete supplied file of at least 335 bytes. Checks magic,
 * version 96, declared size == len, and checksum (reuses d2r_d2s_checksum).
 * Returns D2R_D2S_OK only for envelope/header inspection, NEVER full-save
 * acceptance. A checksummed cut-down file is indistinguishable from an
 * initial save: INITIAL_INCOMPLETE denotes length, not proven provenance.
 * No quests, stats, skills, inventory or trailing sections are parsed.
 * len < 335 returns ERR_TRUNCATED; NULL pointers return ERR_ARG.
 * On any error a non-NULL *out is zeroed; no partial metadata is exposed.
 * Input is unchanged. out must not overlap buf. No allocation or file IO.
 * Use d2r_d2s_parse[_ex] separately for full-save validation.
 */
int d2r_d2s_initial_inspect(const uint8_t *buf, size_t len,
                           d2r_d2s_initial_info *out);

#ifdef __cplusplus
}
#endif
#endif
