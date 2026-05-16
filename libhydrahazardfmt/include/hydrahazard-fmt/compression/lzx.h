#ifndef HYDRAHAZARD_UTIL_LZX_H
#define HYDRAHAZARD_UTIL_LZX_H

#include <stdint.h>
#include <stddef.h>

typedef struct lzx_state lzx_state_t;

lzx_state_t *lzx_state_create(uint32_t window_size);
void lzx_state_destroy(lzx_state_t *st);

int lzx_inflate_with_state(lzx_state_t *st, const uint8_t *in, size_t in_size,
                           uint8_t *out, size_t out_size, size_t *bytes_written,
                           int has_intel_header);
void lzx_state_set_be(lzx_state_t *st, int be);

int lzx_mem_inflate(const uint8_t *in, size_t in_size,
                     uint8_t *out, size_t out_size, size_t *bytes_written,
                     int has_intel_header);

int lzx_mem_deflate(const uint8_t *in, size_t in_size,
                     uint8_t *out, size_t *out_size, unsigned int window_bits);

#endif
