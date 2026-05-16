#include <errno.h>
#include <hydrahazard-fmt/compression/lfs.h>
#include <hydrahazard-fmt/compression/lzx.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LFS_MAGIC_LE 0x584C4452 // "XLDR"
#define LFS_MAGIC_BE 0x52444C58 // "RDLX"

struct lfs_header {
  uint32_t magic1;
  uint32_t magic2;
  uint32_t size_decomp;
  uint32_t size_comp;
  uint32_t num_chunks;
};

struct lfs_chunk_entry {
  uint16_t size_comp;
  uint16_t size_decomp;
  uint32_t offset;
};

static inline uint16_t swap16(uint16_t v) { return (v << 8) | (v >> 8); }
static inline uint32_t swap32(uint32_t v) {
  return ((v & 0xFF) << 24) | ((v & 0xFF00) << 8) | ((v & 0xFF0000) >> 8) | (v >> 24);
}

static uint8_t *read_file_full(const char *pathname, size_t *size) {
  FILE *f = fopen(pathname, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  *size = (size_t)ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t *buf = (uint8_t *)malloc(*size);
  if (buf) fread(buf, 1, *size, f);
  fclose(f);
  return buf;
}

static ssize_t decompress_lfs_internal(const uint8_t *data, size_t data_size,
                                       char *out_buf, size_t out_capacity) {
  if (data_size < 20) {
    errno = EINVAL;
    return -1;
  }

  struct lfs_header hdr = *(struct lfs_header *)data;
  int be = (hdr.magic1 == LFS_MAGIC_BE);
  if (be) {
    hdr.magic1 = swap32(hdr.magic1);
    hdr.magic2 = swap32(hdr.magic2);
    hdr.size_decomp = swap32(hdr.size_decomp);
    hdr.size_comp = swap32(hdr.size_comp);
    hdr.num_chunks = swap32(hdr.num_chunks);
  }

  if (hdr.magic1 != LFS_MAGIC_LE) {
    errno = EINVAL;
    return -1;
  }

  if (out_capacity < hdr.size_decomp) {
    errno = ENOMEM;
    return -1;
  }

  const struct lfs_chunk_entry *entries = (const struct lfs_chunk_entry *)(data + 20);
  lzx_state_t *lzx_st = lzx_state_create(131072);
  if (!lzx_st) {
    errno = ENOMEM;
    return -1;
  }
  
  if (be) lzx_state_set_be(lzx_st, 1);

  size_t out_pos = 0;
  for (uint32_t i = 0; i < hdr.num_chunks; i++) {
    struct lfs_chunk_entry entry = entries[i];
    if (be) {
      entry.size_comp = swap16(entry.size_comp);
      entry.size_decomp = swap16(entry.size_decomp);
      entry.offset = swap32(entry.offset);
    }

    uint32_t comp_sz = entry.size_comp ? entry.size_comp : 65536;
    uint32_t decomp_sz = entry.size_decomp ? entry.size_decomp : 65536;
    const uint8_t *src = data + 20 + (entry.offset & ~1u);

    if (!(entry.offset & 1)) {
      if (out_pos + comp_sz > out_capacity) comp_sz = (uint32_t)(out_capacity - out_pos);
      memcpy(out_buf + out_pos, src, comp_sz);
      out_pos += comp_sz;
    } else {
      size_t written = 0;
      size_t chunk_out_sz = decomp_sz;
      if (chunk_out_sz > out_capacity - out_pos) chunk_out_sz = out_capacity - out_pos;
      if (lzx_inflate_with_state(lzx_st, src, comp_sz, (uint8_t *)out_buf + out_pos, chunk_out_sz, &written, 1) < 0) {
        lzx_state_destroy(lzx_st);
        errno = EIO;
        return -1;
      }
      out_pos += written;
    }
  }

  lzx_state_destroy(lzx_st);
  return (ssize_t)out_pos;
}

ssize_t lfs_extract_full_file(const char *pathname, char **buf) {
  size_t file_sz = 0;
  uint8_t *file_data = read_file_full(pathname, &file_sz);
  if (!file_data) return -1;
  if (file_sz < 20) { free(file_data); return -1; }
  
  uint32_t magic = *(uint32_t *)file_data;
  uint32_t decomp_sz = *(uint32_t *)(file_data + 8);
  if (magic == LFS_MAGIC_BE) decomp_sz = swap32(decomp_sz);

  *buf = (char *)malloc(decomp_sz);
  if (!*buf) { free(file_data); return -1; }
  ssize_t ret = decompress_lfs_internal(file_data, file_sz, *buf, decomp_sz);
  free(file_data);
  return ret;
}

ssize_t lfs_extract_file_to(const char *src, const char *dst) {
  char *buf = NULL;
  ssize_t size = lfs_extract_full_file(src, &buf);
  if (size < 0) return -1;
  FILE *f = fopen(dst, "wb");
  if (!f) { free(buf); return -1; }
  fwrite(buf, 1, size, f);
  fclose(f);
  free(buf);
  return size;
}

ssize_t lfs_extract_file(const char *pathname, char *buf, size_t capacity) {
  size_t file_sz = 0;
  uint8_t *file_data = read_file_full(pathname, &file_sz);
  if (!file_data) return -1;
  ssize_t ret = decompress_lfs_internal(file_data, file_sz, buf, capacity);
  free(file_data);
  return ret;
}

ssize_t lfs_create_file(const char *pathname, char *buf, size_t capacity) {
  (void)pathname; (void)buf; (void)capacity; return -1;
}
