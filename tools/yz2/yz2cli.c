#include <errno.h>
#include <hydrahazard-fmt/compression/yz2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../portability.h"

#define YZ2CLI_VERSION "1.1.0"

static void usage(const char *name) {
  fprintf(stderr, "HydraHazard YZ2 Tool v%s\n", YZ2CLI_VERSION);
  fprintf(stderr, "Usage: %s [options] <file>\n", name);
  fprintf(stderr, "\nOptions:\n");
  fprintf(stderr, "  -d         Decompress .yz2 file (default)\n");
  fprintf(stderr, "  -c         Compress to .yz2 file\n");
  fprintf(stderr, "  -o <path>  Specify output path ('-' for stdout)\n");
  fprintf(stderr, "  -v         Verbose output\n");
  fprintf(stderr, "  -V         Show version\n");
  fprintf(stderr, "  -h, -?     Show this help\n");
}

int main(int argc, char **argv) {
  if (argc < 2) {
    usage(argv[0]);
    return 1;
  }

  int mode = 0; // 0=decompress, 1=compress
  const char *src = NULL;
  const char *out_path = NULL;
  int verbose = 0;
  int i = 1;

  while (i < argc && argv[i][0] == '-') {
    if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "-?") == 0) {
      usage(argv[0]);
      return 0;
    }
    if (strcmp(argv[i], "-V") == 0) {
      printf("yz2cli v%s\n", YZ2CLI_VERSION);
      return 0;
    }
    if (strcmp(argv[i], "-d") == 0) {
      mode = 0;
    } else if (strcmp(argv[i], "-c") == 0) {
      mode = 1;
    } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
      out_path = argv[++i];
    } else if (strcmp(argv[i], "-v") == 0) {
      verbose = 1;
    } else {
      fprintf(stderr, "Unknown option: %s\n", argv[i]);
      return 1;
    }
    i++;
  }

  if (i >= argc) {
    usage(argv[0]);
    return 1;
  }
  src = argv[i];

  FILE *f = fopen(src, "rb");
  if (!f) {
    fprintf(stderr, "Error: cannot open %s\n", src);
    return 1;
  }
  fseek(f, 0, SEEK_END);
  long fsize = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t *data = (uint8_t *)malloc(fsize);
  if (!data) {
    fclose(f);
    return 1;
  }
  fread(data, 1, fsize, f);
  fclose(f);

  if (mode == 0) {
    // Parse header to get decompressed size
    if (fsize < 32) {
      fprintf(stderr, "Error: file too small\n");
      free(data);
      return 1;
    }
    char header[33];
    memcpy(header, data, 32);
    header[32] = 0;
    unsigned int comp_sz = 0, decomp_sz = 0;
    if (sscanf(header, "%x %x", &comp_sz, &decomp_sz) < 2) {
      fprintf(stderr, "Error: invalid YZ2 header\n");
      free(data);
      return 1;
    }
    if (verbose)
      fprintf(stderr, "YZ2: comp=%u decomp=%u\n", comp_sz, decomp_sz);

    uint8_t *out = (uint8_t *)malloc(decomp_sz);
    if (!out) {
      free(data);
      return 1;
    }
    size_t written = 0;
    int ret = yz2_mem_inflate(data, fsize, out, decomp_sz, &written);
    free(data);
    if (ret < 0) {
      fprintf(stderr, "Error: decompress failed\n");
      free(out);
      return 1;
    }

    if (out_path && strcmp(out_path, "-") == 0) {
      fwrite(out, 1, written, stdout);
    } else {
      char dst[1024];
      if (out_path) {
        struct stat st;
        if (stat(out_path, &st) == 0 && S_ISDIR(st.st_mode)) {
          const char *base = strrchr(src, '/');
          if (!base)
            base = src;
          else
            base++;
          snprintf(dst, sizeof(dst), "%s/%s.out", out_path, base);
        } else {
          strncpy(dst, out_path, sizeof(dst) - 1);
          dst[sizeof(dst) - 1] = 0;
        }
      } else {
        snprintf(dst, sizeof(dst), "%s.out", src);
      }
      FILE *fo = fopen(dst, "wb");
      if (!fo) {
        perror(dst);
        free(out);
        return 1;
      }
      fwrite(out, 1, written, fo);
      fclose(fo);
      if (verbose)
        fprintf(stderr, "Decompressed %zu bytes -> %s\n", written, dst);
    }
    free(out);
  } else {
    size_t out_sz = fsize + 32 + 256;
    uint8_t *out = (uint8_t *)malloc(out_sz);
    if (!out) {
      free(data);
      return 1;
    }
    int ret = yz2_mem_deflate(data, fsize, out, &out_sz);
    free(data);
    if (ret < 0) {
      fprintf(stderr, "Error: compress failed\n");
      free(out);
      return 1;
    }

    if (out_path && strcmp(out_path, "-") == 0) {
      fwrite(out, 1, out_sz, stdout);
    } else {
      char dst[1024];
      if (out_path) {
        struct stat st;
        if (stat(out_path, &st) == 0 && S_ISDIR(st.st_mode)) {
          const char *base = strrchr(src, '/');
          if (!base)
            base = src;
          else
            base++;
          snprintf(dst, sizeof(dst), "%s/%s.yz2", out_path, base);
        } else {
          strncpy(dst, out_path, sizeof(dst) - 1);
          dst[sizeof(dst) - 1] = 0;
        }
      } else {
        snprintf(dst, sizeof(dst), "%s.yz2", src);
      }
      FILE *fo = fopen(dst, "wb");
      if (!fo) {
        perror(dst);
        free(out);
        return 1;
      }
      fwrite(out, 1, out_sz, fo);
      fclose(fo);
      if (verbose)
        fprintf(stderr, "Compressed %zu bytes -> %s\n", out_sz, dst);
    }
    free(out);
  }
  return 0;
}
