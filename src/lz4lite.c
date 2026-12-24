#include "lz4lite.h"

int lz4lite_decompress(const uint8_t *src, int src_len, uint8_t *dst, int dst_cap) {
    if (!src || !dst || src_len < 0 || dst_cap < 0) return -1;
    const uint8_t *sp = src;
    const uint8_t *send = src + src_len;
    uint8_t *dp = dst;
    uint8_t *dend = dst + dst_cap;

    while (sp < send) {
        uint8_t token = *sp++;

        /* Literals */
        int lit_len = (int)(token >> 4);
        if (lit_len == 15) {
            uint8_t b;
            do {
                if (sp >= send) return -1;
                b = *sp++;
                lit_len += (int)b;
            } while (b == 255);
        }
        if (lit_len > send - sp || lit_len > dend - dp) return -1;
        for (int i = 0; i < lit_len; i++) {
            *dp++ = *sp++;
        }

        if (sp >= send) break;

        /* Match offset (big-endian 16-bit) */
        if (send - sp < 2) return -1;
        int off = ((int)sp[0] << 8) | (int)sp[1];
        sp += 2;
        if (off <= 0 || off > dp - dst) return -1;

        /* Match length */
        int match_len = (int)(token & 0x0F) + 4;
        if ((token & 0x0F) == 15) {
            uint8_t b;
            do {
                if (sp >= send) return -1;
                b = *sp++;
                match_len += (int)b;
            } while (b == 255);
        }
        if (match_len > dend - dp) return -1;
        const uint8_t *mp = dp - off;
        for (int i = 0; i < match_len; i++) {
            *dp++ = *mp++;
        }
    }

    return (int)(dp - dst);
}
