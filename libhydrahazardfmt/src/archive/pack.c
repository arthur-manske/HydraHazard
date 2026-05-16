#include <hydrahazard-fmt/archive/pack.h>
#include <hydrahazard-fmt/compression/yz2.h>
#include <hydrahazard-fmt/compression/lfs.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static inline uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static inline uint32_t le32(const uint8_t *p) {
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[1] << 8)  |  (uint32_t)p[0];
}

static int is_yz2_header(const uint8_t *data, size_t size) {
    if (!data || size < 32) return 0;
    int has_tab = 0, has_nl = 0;
    for (int i = 0; i < 32; i++) {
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

static void validate_ext(char *ext) {
    int e = 0;
    for (int i = 0; ext[i]; i++) {
        char c = ext[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9')) {
            ext[e++] = c;
        }
    }
    ext[e] = '\0';
}

struct pack_container *pack_open(const uint8_t *data, size_t size) {
    if (size < 16) { errno = EINVAL; return NULL; }

    /* Try YZ2 decompression first */
    const uint8_t *dat = data;
    size_t dat_sz = size;
    uint8_t *decompressed = NULL;

    if (is_yz2_header(data, size)) {
        unsigned int comp_sz = 0, decomp_sz = 0;
        if (sscanf((const char *)data, "%x %x", &comp_sz, &decomp_sz) >= 2 && decomp_sz > 0) {
            decompressed = malloc(decomp_sz);
            if (decompressed) {
                size_t written = 0;
                if (yz2_mem_inflate(data, size, decompressed, (size_t)decomp_sz, &written) == 0) {
                    dat = decompressed;
                    dat_sz = written;
                } else {
                    free(decompressed);
                    decompressed = NULL;
                }
            }
        }
    }

    /* Try format detection in order: section, raw LE32, DAT */
    uint32_t amount = 0;
    uint32_t table_off = 0;
    uint32_t ext_off = 0;
    
    /* 1) Section format: [section_id:4][count:LE32/BE32][offsets...][exts...] */
    if (amount == 0 && dat_sz >= 12) {
        uint32_t cnt_le = le32(dat + 4);
        uint32_t cnt_be = be32(dat + 4);
        
        uint32_t counts[2] = {cnt_le, cnt_be};
        int endians[2] = {0, 1}; /* 0=LE, 1=BE */
        
        for (int e = 0; e < 2; e++) {
            uint32_t cnt = counts[e];
            if (cnt > 0 && cnt <= 0x10000) {
                uint32_t tbl = 8;
                int ok = 1;
                uint32_t prev_v = 0;
                for (uint32_t i = 0; i < cnt && ok; i++) {
                    uint32_t pos = tbl + i * 4;
                    if (pos + 4 > dat_sz) { ok = 0; break; }
                    uint32_t v = (endians[e] == 0) ? le32(dat + pos) : be32(dat + pos);
                    if (v == 0 || v >= dat_sz) { ok = 0; break; }
                    if (i > 0 && v <= prev_v) { ok = 0; break; }
                    prev_v = v;
                }
                if (ok) {
                    amount = cnt;
                    table_off = tbl;
                    ext_off = tbl + cnt * 4;
                    break;
                }
            }
        }
    }
    
    /* 2) Raw LE32 offset table (offsets at byte 4, 0-terminated) */
    if (amount == 0 && dat_sz >= 8) {
        uint32_t max = (uint32_t)((dat_sz - 4) / 4);
        uint32_t cnt = 0;
        for (uint32_t i = 0; i < max; i++) {
            uint32_t v = le32(dat + 4 + i * 4);
            if (v == 0) break;
            if (v >= dat_sz) { cnt = 0; break; }
            if (i > 0 && v <= le32(dat + 4 + (i-1) * 4)) { cnt = 0; break; }
            cnt = i + 1;
        }
        if (cnt > 0) { amount = cnt; table_off = 4; ext_off = 4 + cnt * 4; }
    }
    
    /* 3) DAT format (BE amount at byte 0, E3/Final) */
    if (amount == 0) {
        uint32_t amt = be32(dat);
        if (amt == 0 || amt > 0x10000) {
            uint32_t alt = le32(dat);
            if (alt > 0 && alt <= 0x10000) amt = alt;
        }
        if (amt > 0 && amt <= 0x10000) {
            uint32_t u2 = be32(dat + 4), u3 = be32(dat + 8), u4 = be32(dat + 12);
            uint32_t tbl = (u2 || u3 || u4) ? 0x04 : 0x10;
            if (tbl + amt * 8 <= dat_sz) {
                amount = amt; table_off = tbl; ext_off = tbl + amt * 4;
            }
        }
    }
    
    /* If no format matched, create single entry with whole content */
    if (amount == 0) {
        amount = 1;
        table_off = 0;
        ext_off = 0;
    }
    
    /* Allocate container */
    struct pack_container *pc = calloc(1, sizeof(*pc));
    if (!pc) { free(decompressed); return NULL; }
    pc->num_files = amount;
    pc->entries = calloc(amount, sizeof(struct pack_entry));
    if (!pc->entries) { free(pc); free(decompressed); return NULL; }
    pc->raw_data = malloc(dat_sz);
    if (!pc->raw_data) { free(pc->entries); free(pc); free(decompressed); return NULL; }
    memcpy(pc->raw_data, dat, dat_sz);
    pc->raw_size = dat_sz;
    free(decompressed);
    
    uint32_t stride = 4;
    /* Detect if we should use 8-byte stride (common in DAT/Section formats) */
    if (table_off > 0 && amount > 1 && table_off + (amount * 4) <= dat_sz) {
        /* Check 8-byte stride monotonicity */
        int ok8 = 1;
        uint32_t prev8 = 0;
        uint32_t count_to_check = (amount > 16) ? 16 : amount;
        if (table_off + (count_to_check * 8) <= dat_sz) {
            for (uint32_t i = 0; i < count_to_check; i++) {
                const uint8_t *p = pc->raw_data + table_off + (i * 8);
                uint32_t v = be32(p);
                if (v > dat_sz) v = le32(p);
                if (v == 0 || v >= dat_sz || (i > 0 && v <= prev8)) { ok8 = 0; break; }
                prev8 = v;
            }
        } else {
            ok8 = 0;
        }
        
        /* Check 4-byte stride monotonicity */
        int ok4 = 1;
        uint32_t prev4 = 0;
        for (uint32_t i = 0; i < count_to_check; i++) {
            const uint8_t *p = pc->raw_data + table_off + (i * 4);
            uint32_t v = be32(p);
            if (v > dat_sz) v = le32(p);
            if (v == 0 || v >= dat_sz || (i > 0 && v <= prev4)) { ok4 = 0; break; }
            prev4 = v;
        }
        
        /* If 8-byte is monotonic but 4-byte "Something" words are suspicious, 
           or if Logic 3 (DAT) was likely intended which usually uses 8-byte. */
        if (ok8 && (!ok4 || (prev8 < prev4 / 2))) {
            stride = 8;
            ext_off = table_off + amount * 8;
        }
    }
    
    /* If fallback (table_off=0), dump whole file as single entry */
    if (table_off == 0 && amount == 1) {
        pc->entries[0].offset = 0;
        pc->entries[0].size = (uint32_t)dat_sz;
        pc->entries[0].data = pc->raw_data;
        pc->entries[0].sub = NULL;
        pc->entries[0].ext[0] = '\0';
    } else {
        int use_be = 0;
        if (amount > 1) {
            uint32_t off0_le = le32(pc->raw_data + table_off);
            uint32_t off1_le = le32(pc->raw_data + table_off + stride);
            uint32_t off0_be = be32(pc->raw_data + table_off);
            uint32_t off1_be = be32(pc->raw_data + table_off + stride);
            
            if (off0_le > dat_sz || off1_le > dat_sz || off1_le <= off0_le) {
                if (off0_be <= dat_sz && off1_be <= dat_sz && off1_be > off0_be) {
                    use_be = 1;
                }
            }
        }
        
        for (uint32_t i = 0; i < amount; i++) {
            const uint8_t *p = pc->raw_data + table_off + (i * stride);
            pc->entries[i].offset = use_be ? be32(p) : le32(p);
            pc->entries[i].sub = NULL;
            
            if (ext_off > 0 && ext_off + (i * 4) + 4 <= dat_sz) {
                memcpy(pc->entries[i].ext, pc->raw_data + ext_off + (i * 4), 4);
                pc->entries[i].ext[4] = '\0';
                validate_ext(pc->entries[i].ext);
            } else {
                pc->entries[i].ext[0] = '\0';
            }
        }
        
        for (uint32_t i = 0; i < amount; i++) {
            uint32_t next;
            if (i < amount - 1) {
                const uint8_t *p = pc->raw_data + table_off + ((i + 1) * stride);
                next = use_be ? be32(p) : le32(p);
                if (next > dat_sz) next = (uint32_t)dat_sz;
                if (next < pc->entries[i].offset) {
                    next = pc->entries[i].offset;
                }
            } else {
                next = (uint32_t)dat_sz;
            }
            if (pc->entries[i].offset > dat_sz) {
                amount = i;
                break;
            }
            pc->entries[i].size = next - pc->entries[i].offset;
            pc->entries[i].data = pc->raw_data + pc->entries[i].offset;
        }
        pc->num_files = amount;
    }
    
    /* Auto-decompress YZ2 entries */
    for (uint32_t i = 0; i < amount; i++) {
        if (strcmp(pc->entries[i].ext, "YZ2") == 0 || is_yz2_header(pc->entries[i].data, pc->entries[i].size)) {
            unsigned int comp_sz = 0, decomp_sz = 0;
            if (sscanf((const char *)pc->entries[i].data, "%x %x", &comp_sz, &decomp_sz) >= 2 && decomp_sz > 0) {
                uint8_t *dec = malloc(decomp_sz);
                if (!dec) continue;
                size_t written = 0;
                if (yz2_mem_inflate(pc->entries[i].data, pc->entries[i].size,
                                     dec, (size_t)decomp_sz, &written) == 0) {
                    pc->entries[i].allocated_ptr = dec;
                    pc->entries[i].data = dec;
                    pc->entries[i].size = (uint32_t)written;
                    pc->entries[i].offset = 0;
                    strncpy(pc->entries[i].ext, "YZ2", 4);
                } else {
                    free(dec);
                }
            }
        }
    }
    
    /* Magic-based extension detection + trim prefix/extension-table suffix */
    for (uint32_t i = 0; i < amount; i++) {
        if (!pc->entries[i].data || pc->entries[i].size < 4) continue;
        
        const uint8_t *d = pc->entries[i].data;
        uint32_t sz = pc->entries[i].size;
        uint32_t skip = 0;
        char magic_ext[5] = {0};
        
        /* Skip 16-byte pack entry header [size:4][0xFFFFFFFF:4][pad:8] if present */
        uint32_t base_off = (sz >= 8 && d[4] == 0xFF && d[5] == 0xFF && d[6] == 0xFF && d[7] == 0xFF) ? 16 : 0;
        
        for (uint32_t off = base_off; off < 64 && off + 4 <= sz; off++) {
            const uint8_t *m = d + off;
            const char *ext = NULL;
            if      (m[0]==0x44 && m[1]==0x44 && m[2]==0x53 && m[3]==0x20) ext = "DDS";
            else if (m[0]==0x89 && m[1]==0x50 && m[2]==0x4E && m[3]==0x47) ext = "PNG";
            else if (m[0]==0xFF && m[1]==0xD8 && m[2]==0xFF)               ext = "JPG";
            else if (m[0]==0x42 && m[1]==0x4D)                              ext = "BMP";
            else if (m[0]==0x47 && m[1]==0x4E && m[2]==0x46 && m[3]==0x20) ext = "GNF";
            else if (m[0]==0x52 && m[1]==0x49 && m[2]==0x46 && m[3]==0x20) ext = "RIFF";
            else if (m[0]==0x4F && m[1]==0x67 && m[2]==0x67 && m[3]==0x53) ext = "OGG";
            if (!ext && m[0]<=0x03 && m[1]==0x00 && (m[2]==2 || m[2]==3 || m[2]==10 || m[2]==11)
                && off <= 20) {
                ext = "TGA";
            }
            
            if (ext) {
                skip = off;
                strncpy(magic_ext, ext, 4);
                break;
            }
        }
        
        if (skip > 0 || magic_ext[0]) {
            if (magic_ext[0]) strncpy(pc->entries[i].ext, magic_ext, 4);
            
            /* First 4 bytes of the 16-byte per-file header contain the size */
            uint32_t hdr_sz = le32(d);
            if (hdr_sz > 0 && hdr_sz < sz - skip) {
                pc->entries[i].data = d + skip;
                pc->entries[i].size = hdr_sz;
                pc->entries[i].offset += skip;
            } else {
                /* Fallback: just skip prefix */
                pc->entries[i].data = d + skip;
                pc->entries[i].size = sz - skip;
                pc->entries[i].offset += skip;
            }
        }
    }
    
    return pc;
}

struct pack_container *pack_open_file(const char *pathname) {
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

    struct pack_container *pc = pack_open(data, size);
    if (!pc) {
        if (lfs_data) free(lfs_data);
        else free(data);
        return NULL;
    }

    /* Since pack_open copies the data into pc->raw_data, we can free our local buffer.
     * However, to be more efficient, we could modify pack_open to take ownership, 
     * but following the current pattern of pack_open copying is safer for now. */
    if (lfs_data) free(lfs_data);
    else free(data);

    return pc;
}

static int try_expand_entry(struct pack_entry *entry) {
    if (!entry || !entry->data) return 0;
    if (entry->sub) return 0;
    
    // If it's easily identifiable as TGA or DDS, it's not a sub-pack
    if (strcmp(entry->ext, "TGA") == 0 || strcmp(entry->ext, "DDS") == 0) {
        return 0;
    }
    
    struct pack_container *sub = pack_open(entry->data, entry->size);
    if (!sub) return 0;
    
    // Reject the fallback container (single entry wrapping the whole data)
    if (sub->num_files == 1 && sub->entries[0].offset == 0 &&
        sub->entries[0].size == entry->size) {
        pack_close(sub);
        return 0;
    }
    
    // Reject the fallback container (single entry wrapping the whole data)
    if (sub->num_files == 1 && sub->entries[0].offset == 0 &&
        sub->entries[0].size == entry->size) {
        pack_close(sub);
        return 0;
    }
    
    entry->sub = sub;
    return 1;
}

static int pack_expand_depth(struct pack_container *pc, int depth);

int pack_expand_all(struct pack_container *pc) {
    return pack_expand_depth(pc, 3);
}

static int pack_expand_depth(struct pack_container *pc, int depth) {
    if (!pc || depth <= 0) return -1;
    int total = 0;
    for (uint32_t i = 0; i < pc->num_files; i++) {
        if (try_expand_entry(&pc->entries[i])) {
            total++;
            pack_expand_depth(pc->entries[i].sub, depth - 1);
        }
    }
    return total;
}

void pack_close(struct pack_container *pc) {
    if (!pc) return;
    for (uint32_t i = 0; i < pc->num_files; i++) {
        if (pc->entries[i].sub) pack_close(pc->entries[i].sub);
        if (pc->entries[i].allocated_ptr) free(pc->entries[i].allocated_ptr);
    }
    free(pc->entries);
    free(pc->raw_data);
    free(pc);
}

ssize_t pack_create_from_dir(const char *pack_path, const char *in_dir, uint32_t flags) {
    char cmd[4096];
    snprintf(cmd, sizeof(cmd), "find '%s' -maxdepth 1 -type f | sort", in_dir);
    FILE *fp = popen(cmd, "r");
    if (!fp) return -1;
    
    char **files = NULL;
    uint32_t count = 0, cap = 0;
    char line[4096];
    while (fgets(line, sizeof(line), fp)) {
        size_t len = strlen(line);
        if (len > 0 && line[len-1] == '\n') line[len-1] = '\0';
        if (cap <= count) {
            cap = cap ? cap * 2 : 64;
            files = realloc(files, cap * sizeof(char *));
        }
        files[count] = strdup(line);
        count++;
    }
    pclose(fp);
    if (count == 0) { errno = ENOENT; return -1; }
    
    uint32_t hdr_base = 8;
    uint32_t tbl_size = count * 4;
    uint32_t *sizes = calloc(count, sizeof(uint32_t));
    uint32_t *offsets = calloc(count, sizeof(uint32_t));
    uint32_t data_off = hdr_base + tbl_size;
    
    for (uint32_t i = 0; i < count; i++) {
        FILE *f = fopen(files[i], "rb");
        if (!f) { sizes[i] = 0; continue; }
        fseek(f, 0, SEEK_END);
        sizes[i] = (uint32_t)ftell(f);
        fclose(f);
        offsets[i] = data_off;
        data_off += 16 + sizes[i];
    }
    
    FILE *out = fopen(pack_path, "wb");
    if (!out) { errno = EIO; return -1; }
    
    uint32_t zero = 0;
    fwrite(&zero, 4, 1, out);
    fwrite(&count, 4, 1, out);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t rel = offsets[i];
        fwrite(&rel, 4, 1, out);
    }
    
    uint8_t fhdr[16] = {0};
    for (uint32_t i = 0; i < count; i++) {
        memset(fhdr, 0, 16);
        *(uint32_t *)fhdr = sizes[i];
        fhdr[4] = 0xFF; fhdr[5] = 0xFF; fhdr[6] = 0xFF; fhdr[7] = 0xFF;
        fwrite(fhdr, 1, 16, out);
        FILE *in = fopen(files[i], "rb");
        if (in) {
            if (flags & PACK_FL_VERBOSE) fprintf(stderr, "  adding %s\n", files[i]);
            uint8_t buf[65536]; size_t n;
            while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
            fclose(in);
        }
        free(files[i]);
    }
    free(files); free(sizes); free(offsets);
    fclose(out);
    return (ssize_t)count;
}

ssize_t pack_extract_to_dir(const char *pack_path, const char *out_dir, uint32_t flags) {
    FILE *f = fopen(pack_path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *data = malloc(size);
    if (!data) { fclose(f); return -1; }
    fread(data, 1, size, f);
    fclose(f);
    
    struct pack_container *pc = pack_open(data, size);
    free(data);
    if (!pc) return -1;
    
    pack_expand_all(pc);
    mkdir(out_dir, 0755);
    
    /* Recursive extraction */
    struct { struct pack_container *pc; char *prefix; int depth; } stack[64];
    int sp = 0;
    stack[sp].pc = pc;
    stack[sp].prefix = (char *)out_dir;
    stack[sp].depth = 0;
    sp++;
    
    while (sp > 0) {
        sp--;
        struct pack_container *cur = stack[sp].pc;
        char *pfx = stack[sp].prefix;
        
        for (uint32_t i = 0; i < cur->num_files; i++) {
            char fname[1024];
            if (cur->entries[i].ext[0]) {
                snprintf(fname, sizeof(fname), "%s/%03u.%s", pfx, i, cur->entries[i].ext);
            } else {
                snprintf(fname, sizeof(fname), "%s/%03u", pfx, i);
            }
            
            if (cur->entries[i].sub) {
                mkdir(fname, 0755);
                if (sp < 64) {
                    stack[sp].pc = cur->entries[i].sub;
                    stack[sp].prefix = strdup(fname);
                    stack[sp].depth = stack[sp].depth + 1;
                    sp++;
                }
            } else {
                FILE *fo = fopen(fname, "wb");
                if (fo) {
                    if (flags & PACK_FL_VERBOSE) fprintf(stderr, "  extracting %s\n", fname);
                    fwrite(cur->entries[i].data, 1, cur->entries[i].size, fo);
                    fclose(fo);
                }
            }
        }
        if (stack[sp].depth > 0) free(stack[sp].prefix);
    }
    
    ssize_t total = 0;
    pack_expand_all(pc); /* just for counting, ignore */
    pack_close(pc);
    return total;
}
