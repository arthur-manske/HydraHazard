#include <hydrahazard-fmt/archive/pack.h>
#include <hydrahazard-fmt/compression/yz2.h>
#include <hydrahazard-fmt/compression/lfs.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static inline uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static inline uint32_t le32(const uint8_t *p) {
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[1] << 8)  |  (uint32_t)p[0];
}

static int is_valid_udas_type(uint32_t t) {
    return t == 0 || t == 4 || t == 0xFFFFFFFE || t == 0xFFFFFFFF;
}

static int is_yz2(const uint8_t *data, size_t size) {
    if (!data || size < 32) return 0;
    int has_tab = 0, has_nl = 0;
    for (size_t i = 0; i < 32; i++) {
        unsigned char c = data[i];
        if (c == 0x09) has_tab = 1;
        else if (c == 0x0A) has_nl = 1;
        else if (c == 0) continue;
        else if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                 (c >= 'A' && c <= 'F')) continue;
        else return 0;
    }
    return has_tab && has_nl;
}

struct udas_container *udas_open(const uint8_t *data, size_t size) {
    if (!data || size < 0x80) { errno = EINVAL; return NULL; }

    int is_be = 0;
    uint32_t t0_le = le32(data + 0x20);
    uint32_t o0_le = le32(data + 0x2C);
    uint32_t t0_be = be32(data + 0x20);
    uint32_t o0_be = be32(data + 0x2C);

    int le_ok = is_valid_udas_type(t0_le) && o0_le > 0x20 && o0_le < (uint32_t)size;
    int be_ok = is_valid_udas_type(t0_be) && o0_be > 0x20 && o0_be < (uint32_t)size;

    if (le_ok && !be_ok) is_be = 0;
    else if (be_ok && !le_ok) is_be = 1;
    else if (le_ok && be_ok) {
        uint32_t t1_le = le32(data + 0x40);
        uint32_t t1_be = be32(data + 0x40);
        int le_ok2 = is_valid_udas_type(t1_le);
        int be_ok2 = is_valid_udas_type(t1_be);
        if (le_ok2 && !be_ok2) is_be = 0;
        else if (be_ok2 && !le_ok2) is_be = 1;
        else is_be = 0;
    } else {
        errno = EINVAL;
        return NULL;
    }

    struct udas_container *uc = calloc(1, sizeof(*uc));
    if (!uc) return NULL;

#define RD(o) (is_be ? be32(data + (o)) : le32(data + (o)))
    uc->entries[0].type   = RD(0x20);
    uc->entries[0].length = RD(0x24);
    uc->entries[0].unused = RD(0x28);
    uc->entries[0].offset = RD(0x2C);
    uc->entries[1].type   = RD(0x40);
    uc->entries[1].length = RD(0x44);
    uc->entries[1].unused = RD(0x48);
    uc->entries[1].offset = RD(0x4C);
#undef RD

    for (int i = 0; i < 2; i++) {
        if (uc->entries[i].offset > (uint32_t)size)
            uc->entries[i].offset = (uint32_t)size;
        if ((uint64_t)uc->entries[i].offset + uc->entries[i].length > size)
            uc->entries[i].length = (uint32_t)(size - uc->entries[i].offset);
    }

    uc->raw_data = malloc(size);
    if (!uc->raw_data) { free(uc); errno = ENOMEM; return NULL; }
    memcpy(uc->raw_data, data, size);
    uc->raw_size = size;

    if (uc->entries[0].type == 0 && uc->entries[0].length > 0) {
        const uint8_t *seg = uc->raw_data + uc->entries[0].offset;
        uint32_t seg_len = uc->entries[0].length;
        if (is_yz2(seg, seg_len)) {
            unsigned int comp_sz = 0, decomp_sz = 0;
            if (sscanf((const char *)seg, "%x %x", &comp_sz, &decomp_sz) >= 2 && decomp_sz > 0
                && decomp_sz <= 64 * 1024 * 1024) {
                uint8_t *dec = malloc(decomp_sz);
                if (dec) {
                    size_t written = 0;
                    if (yz2_mem_inflate(seg, seg_len, dec, (size_t)decomp_sz, &written) == 0) {
                        uc->dat_decompressed = dec;
                        uc->dat_decompressed_size = written;
                    } else {
                        free(dec);
                    }
                }
            }
        }
    }

    return uc;
}

struct udas_container *udas_open_file(const char *pathname) {
    if (!pathname) return NULL;

    uint8_t *data = NULL;
    char *lfs_data = NULL;
    size_t size = 0;
    int is_lfs = 0;

    const char *ext = strrchr(pathname, '.');
    if (ext && strcasecmp(ext, ".lfs") == 0) {
        is_lfs = 1;
    }

    if (is_lfs) {
        ssize_t ret = lfs_extract_full_file(pathname, &lfs_data);
        if (ret < 0) return NULL;
        data = (uint8_t *)lfs_data;
        size = (size_t)ret;
    } else {
        FILE *f = fopen(pathname, "rb");
        if (!f) {
            if (errno == ENOENT) {
                char lfs_path[1024];
                snprintf(lfs_path, sizeof(lfs_path), "%s.lfs", pathname);
                ssize_t ret = lfs_extract_full_file(lfs_path, &lfs_data);
                if (ret >= 0) {
                    data = (uint8_t *)lfs_data;
                    size = (size_t)ret;
                } else {
                    return NULL;
                }
            } else {
                return NULL;
            }
        } else {
            fseek(f, 0, SEEK_END);
            size = ftell(f);
            fseek(f, 0, SEEK_SET);
            data = malloc(size);
            if (!data) {
                fclose(f);
                return NULL;
            }
            if (fread(data, 1, size, f) != size) {
                free(data);
                fclose(f);
                return NULL;
            }
            fclose(f);
        }
    }

    struct udas_container *uc = udas_open(data, size);
    if (!uc) {
        if (lfs_data) free(lfs_data);
        else free(data);
        return NULL;
    }

    if (lfs_data) free(lfs_data);
    else free(data);

    return uc;
}

void udas_close(struct udas_container *uc) {
    if (!uc) return;
    free(uc->raw_data);
    free(uc->dat_decompressed);
    free(uc);
}
