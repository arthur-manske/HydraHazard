#include <hydrahazard-fmt/archive/pack.h>
#include <hydrahazard-fmt/compression/yz2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "../portability.h"

static inline uint32_t le32(const uint8_t *p) {
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[1] << 8)  |  (uint32_t)p[0];
}

#define UDASCLI_VERSION "1.1.0"

static void usage(const char *name) {
    fprintf(stderr, "HydraHazard UDAS/DAS Tool v%s\n", UDASCLI_VERSION);
    fprintf(stderr, "Usage: %s [options] <file.udas|file.das>\n", name);
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  -o <path> Specify output directory\n");
    fprintf(stderr, "  -v        Verbose output\n");
    fprintf(stderr, "  -V        Show version\n");
    fprintf(stderr, "  -h, -?    Show this help\n");
}

static int verbose = 0;
#define V(fmt, ...) do { if (verbose) fprintf(stderr, fmt, ##__VA_ARGS__); } while(0)

static const char *base_name(const char *path) {
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

int main(int argc, char **argv) {
    if (argc < 2) { usage(argv[0]); return 1; }

    char *out_path = NULL;
    int i = 1;
    while (i < argc && argv[i][0] == '-') {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "-?") == 0) {
            usage(argv[0]); return 0;
        }
        if (strcmp(argv[i], "-V") == 0) {
            printf("udascli v%s\n", UDASCLI_VERSION); return 0;
        }
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(argv[i], "-v") == 0) {
            verbose = 1;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]); return 1;
        }
        i++;
    }

    if (i >= argc) { usage(argv[0]); return 1; }
    const char *path = argv[i];

    struct udas_container *uc = udas_open_file(path);
    if (!uc) { fprintf(stderr, "%s: invalid .udas or .lfs\n", path); return 1; }

    char outdir[1024];
    const char *base = base_name(path);
    char ext_base[256];
    strncpy(ext_base, base, sizeof(ext_base) - 1);
    ext_base[sizeof(ext_base) - 1] = '\0';
    char *dot = strrchr(ext_base, '.');
    if (dot) *dot = '\0';

    if (out_path) {
        strncpy(outdir, out_path, sizeof(outdir) - 1);
    } else {
        snprintf(outdir, sizeof(outdir), "%s", ext_base);
    }
    HH_MKDIR(outdir, 0755);

    char top_path[1024];
    snprintf(top_path, sizeof(top_path), "%s/%s_TOP", outdir, ext_base);
    FILE *fo = fopen(top_path, "wb");
    if (fo) {
        fwrite(uc->raw_data, 1, uc->entries[0].offset, fo);
        fclose(fo);
        V("  extracted: %s (%u bytes)\n", top_path, uc->entries[0].offset);
    }

    if (uc->entries[0].type == 0 && uc->entries[0].length > 0) {
        char dat_dir[1024];
        snprintf(dat_dir, sizeof(dat_dir), "%s/%s_DAT", outdir, ext_base);
        HH_MKDIR(dat_dir, 0755);

        const uint8_t *dat_data = uc->dat_decompressed ? uc->dat_decompressed
                                                       : uc->raw_data + uc->entries[0].offset;
        size_t dat_len = uc->dat_decompressed ? uc->dat_decompressed_size
                                              : uc->entries[0].length;

        struct pack_container *pc = pack_open(dat_data, dat_len);
        if (pc) {
            /* Re-parse the raw DAT to restore original offsets and extensions */
            if (dat_len >= 16) {
                uint32_t amt = le32(dat_data);
                if (amt > 0 && amt <= 0x10000) {
                    uint32_t u2 = le32(dat_data + 4);
                    uint32_t u3 = le32(dat_data + 8);
                    uint32_t u4 = le32(dat_data + 12);
                    uint32_t tbl = (u2 || u3 || u4) ? 0x04 : 0x10;
                    uint32_t name_off = tbl + amt * 4;
                    uint32_t count = amt < pc->num_files ? amt : pc->num_files;
                    for (uint32_t i = 0; i < count; i++) {
                        uint32_t no = name_off + i * 4;
                        if (no + 4 > dat_len) break;
                        if (dat_data[no] || dat_data[no+1] || dat_data[no+2] || dat_data[no+3]) {
                            memcpy(pc->entries[i].ext, dat_data + no, 4);
                            pc->entries[i].ext[4] = '\0';
                            int w = 0;
                            for (int j = 0; pc->entries[i].ext[j]; j++) {
                                unsigned char c = pc->entries[i].ext[j];
                                if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                                    (c >= '0' && c <= '9')) {
                                    pc->entries[i].ext[w++] = c;
                                }
                            }
                            pc->entries[i].ext[w] = '\0';
                        }
                        /* Restore original offset and size from the offset table */
                        uint32_t oi = le32(dat_data + tbl + i * 4);
                        if (oi > 0 && oi < dat_len) {
                            pc->entries[i].offset = oi;
                            pc->entries[i].data = pc->raw_data + oi;
                            uint32_t next = (uint32_t)dat_len;
                            if (i + 1 < amt) {
                                uint32_t oi1 = le32(dat_data + tbl + (i + 1) * 4);
                                if (oi1 > oi && oi1 <= dat_len) next = oi1;
                            }
                            pc->entries[i].size = next - oi;
                        }
                    }
                }
            }
            
            for (uint32_t i = 0; i < pc->num_files; i++) {
                char fname[1024];
                if (pc->entries[i].ext[0])
                    snprintf(fname, sizeof(fname), "%s/%s_%03u.%s", dat_dir, ext_base, i, pc->entries[i].ext);
                else
                    snprintf(fname, sizeof(fname), "%s/%s_%03u", dat_dir, ext_base, i);
                if (pc->entries[i].sub && pc->entries[i].sub->num_files > 0) continue;
                if (pc->entries[i].size > 0) {
                    FILE *fout = fopen(fname, "wb");
                    if (fout) {
                        fwrite(pc->entries[i].data, 1, pc->entries[i].size, fout);
                        fclose(fout);
                        V("  extracted: %s (%u bytes)\n", fname, pc->entries[i].size);
                    }
                }
            }
            V("  %s: %u files\n", dat_dir, pc->num_files);
            pack_close(pc);
        } else {
            char dat_path[1024];
            snprintf(dat_path, sizeof(dat_path), "%s/%s_DAT.raw", outdir, ext_base);
            fo = fopen(dat_path, "wb");
            if (fo) { fwrite(dat_data, 1, dat_len, fo); fclose(fo); }
        }
    }

    if (uc->entries[1].type != 0xFFFFFFFF && uc->entries[1].length > 0) {
        char end_path[1024];
        const char *end_ext = (uc->entries[1].type == 0xFFFFFFFE) ? ".EMPTY" : ".SND";
        snprintf(end_path, sizeof(end_path), "%s/%s_END%s", outdir, ext_base, end_ext);
        fo = fopen(end_path, "wb");
        if (fo) {
            fwrite(uc->raw_data + uc->entries[1].offset, 1, uc->entries[1].length, fo);
            fclose(fo);
            V("  extracted: %s (%u bytes)\n", end_path, uc->entries[1].length);
        }
    }

    if (verbose) fprintf(stderr, "%s: extracted to %s/\n", path, outdir);
    udas_close(uc);
    return 0;
}
