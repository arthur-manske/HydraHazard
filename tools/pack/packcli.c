#include "../portability.h"
#include <errno.h>
#include <hydrahazard-fmt/archive/pack.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PACKCLI_VERSION "1.1.0"

static void usage(const char *name)
{
	fprintf(stderr, "HydraHazard Pack Tool v%s\n", PACKCLI_VERSION);
	fprintf(stderr, "Usage: %s [options] <input>\n", name);
	fprintf(stderr, "\nOptions:\n");
	fprintf(stderr, "  -x, -d    Force extract mode\n");
	fprintf(stderr, "  -c        Force create/repack mode\n");
	fprintf(stderr, "  -o <path> Specify output path (directory for -x, file for -c)\n");
	fprintf(stderr, "  -v        Verbose output\n");
	fprintf(stderr, "  -V        Show version\n");
	fprintf(stderr, "  -h, -?    Show this help\n");
	fprintf(stderr, "\nAuto-detect: directories are repacked, files are extracted.\n");
}

static const char *strip_ext(const char *path)
{
	const char *base = strrchr(path, '/');
	if (!base)
		base = path;
	else
		base++;
	static char buf[512];
	strncpy(buf, base, sizeof(buf) - 1);
	buf[sizeof(buf) - 1] = 0;
	char *dot            = strstr(buf, ".pack");
	if (dot)
		*dot = '\0';
	else if ((dot = strrchr(buf, '.')))
		*dot = '\0';
	return buf;
}

static int is_dir(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int verbose = 0;
#define V(fmt, ...)                                                                                                    \
	do {                                                                                                           \
		if (verbose) fprintf(stderr, fmt, ##__VA_ARGS__);                                                      \
	} while (0)

static void do_extract(struct pack_container *pc, const char *outdir, const char *prefix)
{
	struct {
		struct pack_container *pc;
		char                   path[1024];
	} stack[256];
	int sp = 0;
	strncpy(stack[sp].path, outdir, sizeof(stack[sp].path) - 1);
	stack[sp].pc = pc;
	sp++;

	while (sp > 0) {
		sp--;
		struct pack_container *cur = stack[sp].pc;
		char                  *dir = stack[sp].path;

		for (uint32_t i = 0; i < cur->num_files; i++) {
			char fname[1024];
			if (cur->entries[i].ext[0])
				snprintf(fname, sizeof(fname), "%s/%s_%03u.%s", dir, prefix, i, cur->entries[i].ext);
			else
				snprintf(fname, sizeof(fname), "%s/%s_%03u", dir, prefix, i);

			if (cur->entries[i].sub && cur->entries[i].sub->num_files > 0) {
				if (sp < 256) {
					strncpy(stack[sp].path, dir, sizeof(stack[sp].path) - 1);
					stack[sp].pc = cur->entries[i].sub;
					sp++;
				}
			} else if (cur->entries[i].size > 0) {
				FILE *fo = fopen(fname, "wb");
				if (fo) {
					fwrite(cur->entries[i].data, 1, cur->entries[i].size, fo);
					fclose(fo);
					V("  extracted: %s (%u bytes)\n", fname, cur->entries[i].size);
				}
			}
		}
	}
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		usage(argv[0]);
		return 1;
	}

	int   mode     = 0; /* 0=auto, 1=extract, 2=repack */
	char *out_path = NULL;
	int   i        = 1;

	while (i < argc && argv[i][0] == '-') {
		if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "-?") == 0) {
			usage(argv[0]);
			return 0;
		}
		if (strcmp(argv[i], "-V") == 0) {
			printf("packcli v%s\n", PACKCLI_VERSION);
			return 0;
		}
		if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
			out_path = argv[++i];
		} else {
			for (int j = 1; argv[i][j]; j++) {
				if (argv[i][j] == 'v')
					verbose = 1;
				else if (argv[i][j] == 'x' || argv[i][j] == 'd')
					mode = 1;
				else if (argv[i][j] == 'c')
					mode = 2;
				else {
					fprintf(stderr, "Unknown option: -%c\n", argv[i][j]);
					return 1;
				}
			}
		}
		i++;
	}

	if (i >= argc) {
		usage(argv[0]);
		return 1;
	}

	int ret = 0;
	for (; i < argc; i++) {
		const char *path = argv[i];
		int         m    = mode;
		if (m == 0) m = is_dir(path) ? 2 : 1;

		if (m == 1) {
			/* Extract */
			const char            *base = strip_ext(path);
			struct pack_container *pc   = pack_open_file(path);
			if (!pc) {
				fprintf(stderr, "%s: invalid .pack or .lfs\n", path);
				ret = 1;
				continue;
			}

			pack_expand_all(pc);
			char outdir[1024];
			if (out_path) {
				strncpy(outdir, out_path, sizeof(outdir) - 1);
			} else {
				snprintf(outdir, sizeof(outdir), "%s", base);
			}
			HH_MKDIR(outdir, 0755);
			do_extract(pc, outdir, base);
			if (verbose) fprintf(stderr, "%s: %u files -> %s/\n", path, pc->num_files, outdir);
			pack_close(pc);
		} else {
			/* Repack */
			char        outpack[1024];
			const char *base = strip_ext(path);
			if (out_path) {
				struct stat st;
				if (stat(out_path, &st) == 0 && S_ISDIR(st.st_mode)) {
					snprintf(outpack, sizeof(outpack), "%s/%s.pack.yz2", out_path, base);
				} else {
					strncpy(outpack, out_path, sizeof(outpack) - 1);
					outpack[sizeof(outpack) - 1] = 0;
				}
			} else {
				snprintf(outpack, sizeof(outpack), "%s.pack.yz2", base);
			}
			ssize_t n = pack_create_from_dir(outpack, path, verbose ? PACK_FL_VERBOSE : 0);
			if (n < 0) {
				fprintf(stderr, "%s: repack failed\n", path);
				ret = 1;
				continue;
			}
			if (verbose) fprintf(stderr, "%s: %zd files -> %s\n", path, n, outpack);
		}
	}
	return ret;
}
