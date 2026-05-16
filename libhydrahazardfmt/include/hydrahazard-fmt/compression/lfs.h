#ifndef _HYDRAHAZARD_UTIL_LFS_H_
#define _HYDRAHAZARD_UTIL_LFS_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ssize_t lfs_extract_file(const char *pathname, char *buf, size_t capacity);
ssize_t lfs_extract_full_file(const char *pathname, char **buf);
ssize_t lfs_extract_file_to(const char *src, const char *dst);
ssize_t lfs_create_file(const char *pathname, char *buf, size_t capacity);

#ifdef __cplusplus
}
#endif

#endif
