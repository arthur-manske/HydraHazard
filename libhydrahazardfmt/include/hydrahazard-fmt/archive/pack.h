#ifndef HYDRAHAZARD_UTIL_PACK_H
#define HYDRAHAZARD_UTIL_PACK_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PACK_FL_VERBOSE (1 << 0)

struct pack_container;

struct pack_entry {
	char                   ext[5];
	uint32_t               offset;
	uint32_t               size;
	uint8_t               *data;
	uint8_t               *allocated_ptr; /* Pointer to be freed, if any */
	struct pack_container *sub;           /* sub-container (nested), NULL if none */
};

struct pack_container {
	uint32_t           num_files;
	struct pack_entry *entries;
	uint8_t           *raw_data;
	uint32_t           raw_size;
};

struct udas_entry {
	uint32_t type;
	uint32_t length;
	uint32_t unused;
	uint32_t offset;
};

struct udas_container {
	struct udas_entry entries[2];
	uint8_t          *raw_data;
	size_t            raw_size;
	uint8_t          *dat_decompressed;
	size_t            dat_decompressed_size;
};

struct pack_container *pack_open(const uint8_t *data, size_t size);
struct pack_container *pack_open_file(const char *pathname);
void                   pack_close(struct pack_container *pc);
int                    pack_expand_all(struct pack_container *pc);
ssize_t                pack_create_from_dir(const char *pack_path, const char *in_dir, uint32_t flags);
ssize_t                pack_extract_to_dir(const char *pack_path, const char *out_dir, uint32_t flags);

struct udas_container *udas_open(const uint8_t *data, size_t size);
struct udas_container *udas_open_file(const char *pathname);
void                   udas_close(struct udas_container *uc);

#ifdef __cplusplus
}
#endif

#endif
