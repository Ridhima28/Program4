#ifndef TINYFS_INTERNAL_H
#define TINYFS_INTERNAL_H

#include "tinyFS.h"
#include <stdint.h>

enum tfs_block_type {
    TFS_SUPERBLOCK = 1,
    TFS_INODE = 2,
    TFS_EXTENT = 3,
    TFS_FREE = 4
};

/* All multibyte fields are unsigned 32-bit little-endian values. */
enum {
    TFS_TYPE_OFFSET = 0,
    TFS_MAGIC_OFFSET = 1,
    TFS_MAGIC = 0x44,
    TFS_LINK_OFFSET = 4,
    TFS_ROOT_OFFSET = 8,
    TFS_INODE_SIZE_OFFSET = 8,
    TFS_INODE_NAME_OFFSET = 12,
    TFS_MAX_NAME = 10,
    TFS_EXTENT_DATA_OFFSET = 8,
    TFS_EXTENT_CAPACITY = BLOCKSIZE - TFS_EXTENT_DATA_OFFSET
};

/* Feature H. */
int tfs_checkDisk(int disk);

extern int mountedDisk;

struct tfs_open_entry {
    fileDescriptor fd;
    uint32_t inode;
    uint32_t offset;
    struct tfs_open_entry *next;
};

extern struct tfs_open_entry *tfs_open_files;
void tfs_clearOpenFiles(void);

int tfs_createInode(const char *name);

#endif
