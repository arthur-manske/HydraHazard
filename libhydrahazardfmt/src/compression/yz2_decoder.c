#include <hydrahazard-fmt/compression/yz2_decoder.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define RANGE_SHIFT 15
#define RANGE_FULL (1ULL << 31)
#define LUT_SIZE (1 << RANGE_SHIFT)

// Range Decoder
static uint32_t range_dec_byte_get(struct yz2_range_dec *rd) {
    if (rd->pos < rd->size) return rd->data[rd->pos++];
    return 0;
}

static void range_dec_init(struct yz2_range_dec *rd, const uint8_t *data, size_t size) {
    rd->data = data;
    rd->size = size;
    rd->pos = 0;
    rd->width = 1 << 7;
    rd->low = range_dec_byte_get(rd);
}

static uint32_t range_dec_shift_decode(struct yz2_range_dec *rd) {
    while (rd->width <= ((uint64_t)RANGE_FULL >> 8)) {
        rd->low <<= 8;
        rd->low |= range_dec_byte_get(rd);
        rd->width <<= 8;
    }
    rd->width >>= (RANGE_SHIFT - 1);
    return (uint32_t)(rd->low / rd->width);
}

static void range_dec_shift_update(struct yz2_range_dec *rd, struct yz2_range range) {
    rd->low -= (uint32_t)rd->width * range.low;
    rd->width *= range.width;
    rd->width >>= 1;
}

// Frequency Table
static void freq_tbl_build_lut(struct yz2_freq_tbl *tbl) {
    if (!tbl->decode_tbl) return;
    memset(tbl->decode_tbl, 0, LUT_SIZE * sizeof(uint32_t));
    for (int i = 0; i < tbl->size; i++) {
        uint32_t low = tbl->out_range_tbl[i].low;
        uint32_t high = low + tbl->out_range_tbl[i].width;
        for (uint32_t j = low; j < high && j < LUT_SIZE; j++) {
            tbl->decode_tbl[j] = i;
        }
    }
    tbl->decode_tbl_flg = 1;
}

static void freq_tbl_init_pool(struct yz2_freq_tbl *tbl, int size, void **pool) {
    tbl->size = size;
    tbl->code_cnt = (uint32_t *)(*pool);
    *pool = (uint8_t *)(*pool) + (size * sizeof(uint32_t));
    tbl->out_range_tbl = (struct yz2_range *)(*pool);
    *pool = (uint8_t *)(*pool) + (size * sizeof(struct yz2_range));
    tbl->decode_tbl = (uint32_t *)(*pool);
    *pool = (uint8_t *)(*pool) + (LUT_SIZE * sizeof(uint32_t));
    tbl->decode_tbl_flg = 0;

    // 1. Temporary uniform distribution (C++ Constructor logic)
    {
        int i = 0;
        for (uint32_t j = 0; j < (1 << RANGE_SHIFT); j++) {
            tbl->code_cnt[i]++;
            if (++i >= size) i = 0;
        }

        uint32_t sum = 0;
        for (int k = 0; k < size; k++) {
            tbl->out_range_tbl[k].width = tbl->code_cnt[k];
            tbl->out_range_tbl[k].low = sum;
            sum += tbl->code_cnt[k];
        }
    }

    // 2. Now Reset counts to 1 and set check_point (C++ ReSet logic)
    for (int i = 0; i < size; i++) tbl->code_cnt[i] = 1;
    tbl->sum = size;
    tbl->bit = 0;
    while (tbl->bit < RANGE_SHIFT && tbl->sum >= (1u << tbl->bit)) {
        tbl->bit++;
    }
    tbl->check_point = 1 << tbl->bit;
}

static void freq_tbl_update_range(struct yz2_freq_tbl *tbl) {
    uint32_t sum = 0;
    uint32_t x = 1 << (RANGE_SHIFT - tbl->bit);
    for (int i = 0; i < tbl->size; i++) {
        tbl->out_range_tbl[i].width = tbl->code_cnt[i] * x;
        tbl->out_range_tbl[i].low = sum;
        sum += tbl->code_cnt[i] * x;
    }
    tbl->decode_tbl_flg = 0;
}

static void freq_tbl_update_range_half(struct yz2_freq_tbl *tbl) {
    tbl->sum = 0;
    uint32_t sum = 0;
    for (int i = 0; i < tbl->size; i++) {
        tbl->out_range_tbl[i].width = tbl->code_cnt[i];
        tbl->out_range_tbl[i].low = sum;
        sum += tbl->code_cnt[i];
        uint32_t c = tbl->code_cnt[i] >> 1;
        tbl->code_cnt[i] = (c == 0) ? 1 : c;
        tbl->sum += tbl->code_cnt[i];
    }
    tbl->decode_tbl_flg = 0;
}

static void freq_tbl_count(struct yz2_freq_tbl *tbl, int code) {
    tbl->code_cnt[code]++;
    tbl->sum++;
    if (RANGE_SHIFT > tbl->bit) {
        if (tbl->sum == tbl->check_point) {
            freq_tbl_update_range(tbl);
            tbl->bit++;
            tbl->check_point = 1 << tbl->bit;
        }
    } else if (tbl->sum >= (1u << RANGE_SHIFT)) {
        freq_tbl_update_range_half(tbl);
    }
}

static void freq_tbl_reset(struct yz2_freq_tbl *tbl) {
    // Restore Uniform Distribution (as in Constructor)
    int i = 0;
    for (uint32_t j = 0; j < (1 << RANGE_SHIFT); j++) {
        tbl->out_range_tbl[i].width = 0; // Temporary reset
        if (++i >= tbl->size) i = 0;
    }

    // We need to actually calculate the uniform widths and lows
    uint32_t sum = 0;
    uint32_t uniform_count = (1 << RANGE_SHIFT);
    for (int k = 0; k < tbl->size; k++) {
        uint32_t width = uniform_count / tbl->size;
        if (k < (uniform_count % tbl->size)) width++;
        tbl->out_range_tbl[k].width = width;
        tbl->out_range_tbl[k].low = sum;
        sum += width;
    }

    for (int k = 0; k < tbl->size; k++) tbl->code_cnt[k] = 1;
    tbl->sum = tbl->size;
    tbl->bit = 0;
    while (tbl->bit < RANGE_SHIFT && tbl->sum >= (1u << tbl->bit)) {
        tbl->bit++;
    }
    tbl->check_point = 1 << tbl->bit;
    tbl->decode_tbl_flg = 0;
}

static int freq_dec_decode_with_tbl(struct yz2_range_dec *rd, struct yz2_freq_tbl *tbl) {
    uint32_t pos = range_dec_shift_decode(rd);
    
    int low = 0, high = tbl->size - 1;
    int code = 0;
    while (low <= high) {
        int mid = low + (high - low) / 2;
        if (tbl->out_range_tbl[mid].low <= pos) {
            code = mid;
            low = mid + 1;
        } else {
            high = mid - 1;
        }
    }
    range_dec_shift_update(rd, tbl->out_range_tbl[code]);
    freq_tbl_count(tbl, code);
    return code;
}

// Dictionary
void yz2_decoder_dic_set(struct yz2_decoder *dec, uint8_t *out, uint8_t *str, int size) {
    uint8_t key = out[dec->key_pos];
    struct yz2_dictionary *dic = &dec->dic_tbl[key];
    dic->ptr[dic->cnt] = str;
    dic->lng[dic->cnt] = size;
    dic->cnt++;
    if (dic->max < dic->cnt) dic->max = dic->cnt;
    dic->cnt %= 512;
}

uint8_t *yz2_decoder_dic_search(struct yz2_decoder *dec, uint8_t *out, uint16_t code) {
    uint8_t key = out[dec->key_pos];
    struct yz2_dictionary *dic = &dec->dic_tbl[key];
    uint16_t cnt = (code + dic->cnt) % 512;
    return dic->ptr[cnt];
}

uint32_t yz2_decoder_dic_length_get(struct yz2_decoder *dec, uint8_t *out, uint16_t code) {
    uint8_t key = out[dec->key_pos];
    struct yz2_dictionary *dic = &dec->dic_tbl[key];
    uint16_t cnt = (code + dic->cnt) % 512;
    return (uint32_t)dic->lng[cnt];
}

// PPM Decoder
static int ppm_dec_decode(struct yz2_ppm_dec *pd, struct yz2_freq_tbl *fallback) {
    struct yz2_freq_tbl *ppm = &pd->ppm_tbls[pd->ppm_key];
    uint32_t pos = range_dec_shift_decode(pd->range_dec);
    
    int low = 0, high = ppm->size - 1;
    int code = 0;
    while (low <= high) {
        int mid = low + (high - low) / 2;
        if (ppm->out_range_tbl[mid].low <= pos) {
            code = mid;
            low = mid + 1;
        } else {
            high = mid - 1;
        }
    }
    range_dec_shift_update(pd->range_dec, ppm->out_range_tbl[code]);
    
    if (code == ppm->size - 1) {
        return -1; // Escape
    } else {
        freq_tbl_count(ppm, code);
        pd->ppm_key = code;
        return code;
    }
}

// Public API
int yz2_decoder_init(struct yz2_decoder *dec, const uint8_t *data, size_t size, int ppm_mode) {
    dec->ppm_mode = ppm_mode;
    range_dec_init(&dec->range_dec, data, size);
    
    size_t pool_size = 0;
    pool_size += (768 * sizeof(uint32_t)) + (768 * sizeof(struct yz2_range)) + (LUT_SIZE * sizeof(uint32_t));
    pool_size += (256 * sizeof(uint32_t)) + (256 * sizeof(struct yz2_range)) + (LUT_SIZE * sizeof(uint32_t));
    pool_size += 768 * ((768 * sizeof(uint32_t)) + (768 * sizeof(struct yz2_range)) + (LUT_SIZE * sizeof(uint32_t)));
    
    dec->mem_pool = malloc(pool_size);
    if (!dec->mem_pool) return -1;
    void *ptr = dec->mem_pool;
    
    freq_tbl_init_pool(&dec->freq_dec.freq_code768, 768, &ptr);
    // Removed freq_tbl_update_range call to maintain the Uniform initial state
    freq_tbl_build_lut(&dec->freq_dec.freq_code768);
    
    freq_tbl_init_pool(&dec->freq_dec.freq_leng, 256, &ptr);
    // Removed freq_tbl_update_range call to maintain the Uniform initial state
    freq_tbl_build_lut(&dec->freq_dec.freq_leng);
    
    dec->ppm_dec.range_dec = &dec->range_dec;
    dec->ppm_dec.tbl_size = 768;
    dec->ppm_dec.ppm_key = 0;
    dec->ppm_dec.ppm_tbls = malloc(768 * sizeof(struct yz2_freq_tbl));
    for (int i = 0; i < 768; i++) {
        freq_tbl_init_pool(&dec->ppm_dec.ppm_tbls[i], 768, &ptr);
        // Removed freq_tbl_update_range call to maintain the Uniform initial state
        freq_tbl_build_lut(&dec->ppm_dec.ppm_tbls[i]);
    }
    
    memset(dec->dic_tbl, 0, sizeof(dec->dic_tbl));
    dec->key_pos = 0;
    return 0;
}

void yz2_decoder_close(struct yz2_decoder *dec) {
    free(dec->mem_pool);
    free(dec->ppm_dec.ppm_tbls);
}

uint16_t yz2_decoder_code_get(struct yz2_decoder *dec) {
    if (!dec->ppm_mode) {
        return (uint16_t)freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_code768);
    } else {
        int code = ppm_dec_decode(&dec->ppm_dec, &dec->freq_dec.freq_code768);
        if (code == -1) {
            return (uint16_t)freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_code768);
        }
        return (uint16_t)code;
    }
}

uint32_t yz2_decoder_length_get(struct yz2_decoder *dec) {
    uint32_t rtn = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
    // printf("[LEN] rtn=%u\n", rtn);
    if (rtn == 0) {
        uint32_t b1 = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
        uint32_t b2 = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
        uint32_t b3 = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
        uint32_t b4 = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
        rtn = (b1 << 24) | (b2 << 16) | (b3 << 8) | b4;
    } else if (rtn == 1) {
        uint32_t b1 = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
        uint32_t b2 = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
        uint32_t b3 = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
        rtn = (b1 << 16) | (b2 << 8) | b3;
    } else if (rtn == 2) {
        uint32_t b1 = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
        uint32_t b2 = freq_dec_decode_with_tbl(&dec->range_dec, &dec->freq_dec.freq_leng);
        rtn = (b1 << 8) | b2;
    }
    return rtn - 3;
}

void yz2_decoder_reset(struct yz2_decoder *dec) {
    freq_tbl_reset(&dec->freq_dec.freq_code768);
    freq_tbl_reset(&dec->freq_dec.freq_leng);
    for (int i = 0; i < 768; i++) {
        freq_tbl_reset(&dec->ppm_dec.ppm_tbls[i]);
    }
    dec->ppm_dec.ppm_key = 0;
}
