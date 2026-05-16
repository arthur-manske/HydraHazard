#ifndef HYDRAHAZARD_FMT_COMPRESSION_YZ2_DECODER_H
#define HYDRAHAZARD_FMT_COMPRESSION_YZ2_DECODER_H

#include <stddef.h>
#include <stdint.h>

struct yz2_range {
	uint16_t low;
	uint16_t width;
};

struct yz2_dictionary {
	uint16_t cnt;
	uint16_t max;
	uint8_t *ptr[512];
	int32_t  lng[512];
};

struct yz2_freq_tbl {
	uint32_t         *code_cnt;
	uint32_t          sum;
	int               bit;
	uint32_t          check_point;
	struct yz2_range *out_range_tbl;
	uint32_t         *decode_tbl;
	int               decode_tbl_flg;
	int               size;
};

struct yz2_range_dec {
	const uint8_t *data;
	size_t         size;
	size_t         pos;
	uint32_t       width;
	uint32_t       low;
};

struct yz2_freq_dec {
	struct yz2_range_dec *range_dec;
	struct yz2_freq_tbl   freq_code768;
	struct yz2_freq_tbl   freq_leng;
};

struct yz2_ppm_dec {
	struct yz2_range_dec *range_dec;
	struct yz2_freq_tbl  *ppm_tbls;
	uint16_t              ppm_key;
	int                   tbl_size;
};

struct yz2_decoder {
	struct yz2_range_dec  range_dec;
	struct yz2_freq_dec   freq_dec;
	struct yz2_ppm_dec    ppm_dec;
	int                   ppm_mode;
	struct yz2_dictionary dic_tbl[256];
	size_t                key_pos;
	void                 *mem_pool;
};

int      yz2_decoder_init(struct yz2_decoder *dec, const uint8_t *data, size_t size, int ppm_mode);
void     yz2_decoder_close(struct yz2_decoder *dec);
uint16_t yz2_decoder_code_get(struct yz2_decoder *dec);
uint32_t yz2_decoder_length_get(struct yz2_decoder *dec);
void     yz2_decoder_reset(struct yz2_decoder *dec);
void     yz2_decoder_dic_set(struct yz2_decoder *dec, uint8_t *out, uint8_t *str, int size);
uint8_t *yz2_decoder_dic_search(struct yz2_decoder *dec, uint8_t *out, uint16_t code);
uint32_t yz2_decoder_dic_length_get(struct yz2_decoder *dec, uint8_t *out, uint16_t code);

#endif
