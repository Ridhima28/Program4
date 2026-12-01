#ifndef TINYFS_H
#define TINYFS_H

#ifndef BLOCKSIZE
#define BLOCKSIZE 256
#endif
#define DEFAULT_DISK_SIZE 10240
#define DEFAULT_DISK_NAME "tinyFSDisk"

typedef int fileDescriptor;

int tfs_mkfs(char *filename, int nBytes);
int tfs_mount(char *diskname);
int tfs_unmount(void);
fileDescriptor tfs_openFile(char *name);
int tfs_closeFile(fileDescriptor fd);
int tfs_writeFile(fileDescriptor fd, char *buffer, int size);
int tfs_deleteFile(fileDescriptor fd);
int tfs_readByte(fileDescriptor fd, char *buffer);
int tfs_seek(fileDescriptor fd, int offset);

/* Feature A: print the block map and compact the mounted disk. */
int tfs_displayFragments(void);
int tfs_defrag(void);

#endif
