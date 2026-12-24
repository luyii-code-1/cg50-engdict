#ifndef LZ4LITE_H
#define LZ4LITE_H

#include <stdint.h>

/*
 * Tiny, zero-allocation LZ77 (LZ4-lite) block decompressor.
 *
 * Stream format (repeat until src >= src_end):
 *   token = *src++
 *   lit_len = token >> 4;  if (lit_len == 15) read varbytes (+b while b == 255)
 *   copy lit_len literal bytes from src to dst
 *   if (src >= src_end) break
 *   offset = (src[0] << 8) | src[1]; src += 2   (big-endian, 1..65535)
 *   match_len = (token & 0x0F) + 4; if (token & 0x0F) == 15 read varbytes
 *   copy match_len bytes from dst - offset to dst (overlapping allowed)
 *
 * Returns decompressed byte count on success, or -1 on malformed input / overflow.
 */
int lz4lite_decompress(const uint8_t *src, int src_len, uint8_t *dst, int dst_cap);

#endif /* LZ4LITE_H */
