#include <hydrahazard-fmt/compression/lfs.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include "../portability.h"

static int is_lfs_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  uint32_t magic;
  int ok = (fread(&magic, 1, sizeof(magic), f) == sizeof(magic));
  fclose(f);
  return ok && magic == 0x584C4452;
}

#define LFSX_VERSION "1.1.0"

static void usage(const char *name) {
  fprintf(stderr, "HydraHazard LFS Tool v%s\n", LFSX_VERSION);
  fprintf(stderr, "Usage: %s [options] <file>\n", name);
  fprintf(stderr, "\nOptions:\n");
  fprintf(stderr, "  -d         Force decompress\n");
  fprintf(stderr, "  -c         Force compress (not implemented)\n");
  fprintf(stderr, "  -o <path>  Specify output path ('-' for stdout)\n");
  fprintf(stderr, "  -v         Verbose output\n");
  fprintf(stderr, "  -V         Show version\n");
  fprintf(stderr, "  -h, -?     Show this help\n");
  fprintf(stderr, "\n(default)  Auto-detect mode based on file magic.\n");
}

int main(int argc, char **argv) {
  if (argc < 2) { usage(argv[0]); return 1; }

  int mode = 0; // 0=auto, 1=decompress, 2=compress
  const char *src = NULL;
  const char *out_path = NULL;
  int verbose = 0;
  int i = 1;

  while (i < argc && argv[i][0] == '-') {
    if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "-?") == 0) {
      usage(argv[0]); return 0;
    }
    if (strcmp(argv[i], "-V") == 0) {
      printf("lfsx v%s\n", LFSX_VERSION); return 0;
    }
    if (strcmp(argv[i], "-d") == 0) {
      mode = 1;
    } else if (strcmp(argv[i], "-c") == 0) {
      mode = 2;
    } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
      out_path = argv[++i];
    } else if (strcmp(argv[i], "-v") == 0) {
      verbose = 1;
    } else {
      fprintf(stderr, "Unknown option: %s\n", argv[i]); return 1;
    }
    i++;
  }

  if (i >= argc) { usage(argv[0]); return 1; }
  src = argv[i];

  if (mode == 0) {
    mode = is_lfs_file(src) ? 1 : 2;
  }

  if (mode == 1) {
    char dst[1024];
    if (out_path) {
      struct stat st;
      if (stat(out_path, &st) == 0 && S_ISDIR(st.st_mode)) {
        const char *base = strrchr(src, '/');
        if (!base) base = src; else base++;
        snprintf(dst, sizeof(dst), "%s/%s.out", out_path, base);
      } else {
        strncpy(dst, out_path, sizeof(dst)-1);
        dst[sizeof(dst)-1] = 0;
      }
    } else {
      snprintf(dst, sizeof(dst), "%s.out", src);
    }

    if (strcmp(dst, "-") == 0) {
      char *buf = NULL;
      ssize_t ret = lfs_extract_full_file(src, &buf);
      if (ret < 0) {
        fprintf(stderr, "Error: decompress to stdout failed\n");
        return 1;
      }
      fwrite(buf, 1, ret, stdout);
      free(buf);
    } else {
      ssize_t ret = lfs_extract_file_to(src, dst);
      if (ret < 0) {
        fprintf(stderr, "Error: decompress failed (errno=%d)\n", errno);
        return 1;
      }
      if (verbose) fprintf(stderr, "Decompressed %zd bytes -> %s\n", ret, dst);
    }
  } else {
    fprintf(stderr, "Compression mode not implemented yet.\n");
    return 1;
  }

  return 0;
}
