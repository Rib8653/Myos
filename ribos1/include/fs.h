/* RibOS - the file system (RibFS 3): the list of files and folders is kept
 * in memory; their contents stay on the disk until a file is opened
 * (fs_find loads it). Changes are saved after every change, writing only
 * what changed. Without a RibFS disk, everything lives in memory.
 * Paths use "/" between folders: "Documents/Letter to Sam.txt". */
#pragma once
#include "kernel.h"

#define FS_MAX_FILES 512             /* the most one folder listing returns */
#define FS_MAX_ENTRIES 8192          /* files and folders on a volume */
#define FS_PATH_MAX  128             /* a whole path */
#define FS_NAME_MAX  63              /* one part of it */
#define FS_TRASH     "$Trash"        /* deleted items wait here */

typedef struct file {
    char     name[FS_PATH_MAX];      /* the full path */
    uint8_t *data;                   /* NULL until loaded: use fs_find or fs_load */
    uint32_t size;
    uint32_t mtime;                  /* last changed, seconds since 1970 */
    bool     dir;
    bool     loaded, dirty;          /* contents in memory; changed since saved */
    uint32_t lba;                    /* where the contents are on the disk (0: not there) */
} file_t;

void        fs_init(void);
int         fs_count(void);
file_t     *fs_get(int index);
file_t     *fs_find(const char *path);         /* loads the file's contents */
bool        fs_load(file_t *f);                 /* for entries from fs_get and fs_list */
bool        fs_is_dir(const char *path);       /* "" is the top folder */
file_t     *fs_write(const char *path, const void *data, uint32_t size);
file_t     *fs_write_nosync(const char *path, const void *data, uint32_t size);   /* fs_sync() later */
file_t     *fs_mkdir(const char *path);
bool        fs_delete(const char *path);       /* folders with everything in them */
bool        fs_rename(const char *from, const char *to);    /* also moves */
bool        fs_copy(const char *from, const char *to);
int         fs_list(const char *dir, file_t **out, int max, bool hidden);
uint32_t    fs_size(const char *path);         /* folders: everything in them */
bool        fs_valid_name(const char *name);   /* one part of a path */
void        fs_normalize(const char *in, char *out);
const char *fs_basename(const char *path);
void        fs_display_path(const char *path, char *out, size_t n);     /* C:\Documents\... */
void        fs_dirname(const char *path, char *out);
void        fs_join(const char *dir, const char *name, char *out);
bool        fs_trash(const char *path);        /* move to the Trash */
bool        fs_restore(const char *trashed);
void        fs_trash_origin(const char *trashed, char *out);
int         fs_trash_count(void);
void        fs_empty_trash(void);
uint64_t    fs_bytes_used(void);
uint64_t    fs_bytes_total(void);
bool        fs_sync(void);
bool        fs_format(void);              /* format the first disk for RibFS */
struct blockdev;
bool        fs_use_disk(struct blockdev *b);  /* Setup: move everything to this partition */
void        fs_release(struct blockdev *b);   /* Setup: stop writing to this disk */
const char *fs_disk_name(void);
bool        fs_disk_mounted(void);
const char *fs_disk_status(void);
