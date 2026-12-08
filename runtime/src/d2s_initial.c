#include "d2r/d2s_initial.h"

#include <string.h>

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int d2r_d2s_initial_inspect(const uint8_t *buf, size_t len,
                           d2r_d2s_initial_info *out)
{
    if (!out)
        return D2R_D2S_ERR_ARG;
    memset(out, 0, sizeof(*out));
    if (!buf)
        return D2R_D2S_ERR_ARG;
    if (len < D2R_D2S_INITIAL_SIZE)
        return D2R_D2S_ERR_TRUNCATED;
    if (read_le32(buf) != 0xAA55AA55u)
        return D2R_D2S_ERR_MAGIC;
    if (read_le32(buf + D2R_D2S_OFF_VERSION) != D2R_D2S_VERSION)
        return D2R_D2S_ERR_VERSION;
    if (len > UINT32_MAX || read_le32(buf + D2R_D2S_OFF_SIZE) != len)
        return D2R_D2S_ERR_SIZE;
    if (read_le32(buf + D2R_D2S_OFF_CHECKSUM) != d2r_d2s_checksum(buf, len))
        return D2R_D2S_ERR_CHECKSUM;

    out->version = read_le32(buf + D2R_D2S_OFF_VERSION);
    out->file_size = read_le32(buf + D2R_D2S_OFF_SIZE);
    out->checksum = read_le32(buf + D2R_D2S_OFF_CHECKSUM);
    memcpy(out->name, buf + 0x14, D2R_D2S_NAME_LEN);
    out->status = buf[0x24];
    out->cls = buf[0x28];
    out->level = buf[0x2B];
    out->truncated = len < D2R_D2S_HEADER_SIZE;
    out->state = len == D2R_D2S_INITIAL_SIZE ? D2R_D2S_INITIAL_INCOMPLETE :
        out->truncated ? D2R_D2S_INITIAL_TRUNCATED_HEADER :
                         D2R_D2S_INITIAL_BODY_UNCHECKED;
    return D2R_D2S_OK;
}
