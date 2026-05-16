#include <hydrahazard-fmt/compression/yz2.h>
#include "../../../refs/RE4_DASYZ2_TOOL/YZ2_TOOLS/YZ2/InEvM.h"
#include "../../../refs/RE4_DASYZ2_TOOL/YZ2_TOOLS/YZ2/OutEvM.h"
#include "../../../refs/RE4_DASYZ2_TOOL/YZ2_TOOLS/YZ2/yz2Code/yz2Decode.cxx"
#include "../../../refs/RE4_DASYZ2_TOOL/YZ2_TOOLS/YZ2/yz2Code/yz2Encode.cxx"

#include <cstdio>
#include <cstring>
#include <cstdlib>

extern "C" {

int yz2_mem_inflate(const uint8_t *in, size_t in_size,
                    uint8_t *out, size_t out_size, size_t *bytes_written) {
    if (in_size < 32) return -1;

    char header[33];
    memcpy(header, in, 32);
    header[32] = '\0';

    unsigned int comp_sz_header = 0;
    unsigned int decomp_sz_header = 0;
    if (sscanf(header, "%x %x", &comp_sz_header, &decomp_sz_header) < 2) {
        return -1;
    }

    if (in_size < 32 + comp_sz_header) return -1;
    if (out_size < decomp_sz_header) return -1;

    InEvM in_ev((unsigned char *)in + 32, comp_sz_header);
    yz2Decode<InEvM> yz2_dec(in_ev, false);

    yz2_dec.DecodeArea((unsigned char *)out, (long)decomp_sz_header);
    int ret = yz2_dec.Decode((long)decomp_sz_header);

    if (ret == 0) {
        if (bytes_written) *bytes_written = decomp_sz_header;
        return 0;
    }
    return -1;
}

int yz2_mem_deflate(const uint8_t *in, size_t in_size,
                    uint8_t *out, size_t *out_size) {
    if (!out_size || *out_size < 32 + in_size) return -1;

    unsigned int max_out = (unsigned int)(*out_size - 32);
    OutEvM out_ev((unsigned char *)out + 32, max_out);

    {
        yz2Encode<OutEvM> yz2_enc(out_ev, false);
        yz2_enc.EncodeArea((unsigned char *)in);
        yz2_enc.Encode((long)in_size, (long)in_size);
    }

    unsigned int compressed_size = (unsigned int)out_ev.GetPosition();
    
    char header[33];
    memset(header, 0, sizeof(header));
    snprintf(header, 32, "%x\t%x\n", compressed_size, (unsigned int)in_size);
    memcpy(out, header, 32);

    *out_size = 32 + compressed_size;
    return 0;
}

}
