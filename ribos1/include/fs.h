/* RibOS 1.0 - the file system: files live in RAM and, when a RibFS
 * formatted disk is attached, are saved to it after every change. */
#pragma once
#include "kernel.h"

#define FS_MAX_FILES 64
#define FS_NAME_MAX  32

typedef struct file {
    char     name[FS_NAME_MAX];
    uint8_t *data;
    uint32_t size;
} file_t;

void        fs_init(void);
int         fs_count(void);
file_t     *fs_get(int index);
file_t     *fs_find(const char *name);
file_t     *fs_write(const char *name, const void *data, uint32_t size);
bool        fs_delete(const char *name);
bool        fs_rename(const char *from, const char *to);
bool        fs_valid_name(const char *name);
void        fs_normalize(const char *in, char *out);     /* upper-case, trimmed */
uint32_t    fs_bytes_used(void);
bool        fs_sync(void);
bool        fs_format(void);              /* format the first disk for RibFS */
const char *fs_disk_name(void);
bool        fs_disk_mounted(void);
const char *fs_disk_status(void);
