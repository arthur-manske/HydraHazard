#include <hydrahazard-fmt/compression/yz2.h>
#include <hydrahazard-fmt/compression/yz2_decoder.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static void dic_set(struct yz2_decoder *dec, uint8_t *out, size_t key_pos, uint8_t *str, int size) {
    yz2_decoder_dic_set(dec, out, str, size);
}

static uint8_t *dic_search(struct yz2_decoder *dec, uint8_t *out, uint16_t code) {
    return yz2_decoder_dic_search(dec, out, code);
}

int yz2_mem_inflate(const uint8_t *in, size_t in_size,
                     uint8_t *out, size_t out_size, size_t *bytes_written) {
    if (in_size < 32) return -1;

    char header[33];
    memcpy(header, in, 32);
    header[32] = '\0';

    unsigned int comp_sz = 0, decomp_sz = 0;
    if (sscanf(header, "%x %x", &comp_sz, &decomp_sz) < 2) return -1;

    if (in_size < 32 + comp_sz) return -1;
    if (out_size < decomp_sz) return -1;

    struct yz2_decoder dec;
    yz2_decoder_init(&dec, in + 32, in_size - 32, 0);

    size_t pos = 0;
    while (pos < decomp_sz) {
        uint16_t code = yz2_decoder_code_get(&dec);
        uint32_t size = 0;
        uint8_t *moto = NULL;

        if (code >= 1024) {
            out[pos++] = (uint8_t)(code - 1024);
            size = 1;
        } else {
            if (code < 512) {
                size = yz2_decoder_length_get(&dec) + 2;
                moto = dic_search(&dec, out, code);
            } else {
                size = yz2_decoder_dic_length_get(&dec, out, code);
                moto = dic_search(&dec, out, code - 512);
            }

            if (pos + size > out_size) {
                yz2_decoder_close(&dec);
                return -1;
            }
            if (!moto) {
                yz2_decoder_close(&dec);
                return -1;
            }
            memcpy(&out[pos], moto, size);
            pos += size;
        }
        
        if (dec.key_pos < pos - 1) {
            dic_set(&dec, out, dec.key_pos, &out[dec.key_pos + 1], (int)size);
            dec.key_pos = pos - 1;
        }
    }

    if (bytes_written) *bytes_written = pos;
    yz2_decoder_close(&dec);
    return 0;
}

int yz2_mem_deflate(const uint8_t *in, size_t in_size,
                    uint8_t *out, size_t *out_size) {
    return -1; // Not implemented in C99 yet
}
