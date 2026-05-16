#ifndef HYDRAHAZARD_UTIL_YZ2_H
#define HYDRAHAZARD_UTIL_YZ2_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Decompress YZ2 data.
 * The input buffer should include the 32-byte ASCII header.
 * 
 * @param in Input buffer
 * @param in_size Input buffer size
 * @param out Output buffer
 * @param out_size Output buffer size (decompressed size)
 * @param bytes_written Pointer to store the number of bytes written to 'out'
 * @return 0 on success, negative on error.
 */
int yz2_mem_inflate(const uint8_t *in, size_t in_size,
                    uint8_t *out, size_t out_size, size_t *bytes_written);

/**
 * Compress data with YZ2.
 * The output will include the 32-byte ASCII header.
 * 
 * @param in Input buffer
 * @param in_size Input buffer size
 * @param out Output buffer (should be large enough, e.g., in_size + 32 + small margin)
 * @param out_size Pointer to store the size of the compressed data
 * @return 0 on success, negative on error.
 */
int yz2_mem_deflate(const uint8_t *in, size_t in_size,
                    uint8_t *out, size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif
