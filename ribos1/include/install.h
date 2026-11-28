/* RibOS - installing on a hard disk (kernel/install.c). */
#pragma once
#include "drivers.h"

#define INSTALL_MIN_SECTORS (128u * 2048)   /* 128 MiB */

typedef struct {
    blockdev_t *src;                /* the RibOS CD */
    uint32_t img_lba, img_size;     /* its boot image (512-byte sectors, bytes) */
    blockdev_t *disk;               /* where RibOS goes */
    int stage;
    uint32_t copied, data_start;
    uint8_t *buf;
    char error[120];
} install_t;

bool install_find_source(install_t *st);
int  install_targets(blockdev_t **out, int max);    /* disks RibOS can go on */
bool install_has_ribos(blockdev_t *disk);
/* do the next part: the percentage done, 100 when finished, -1 on error */
int  install_step(install_t *st);
