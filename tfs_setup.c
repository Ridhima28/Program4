#include "libDisk.h"
#include "tinyFS.h"
#include "tinyFS_internal.h"
#include "tinyFS_errno.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>

int mountedDisk = -1;

static void setLink(unsigned char *block, uint32_t value){ //stores 32-bit value in little endian format
	block[TFS_LINK_OFFSET] = value & 0xFF;
        block[TFS_LINK_OFFSET + 1] = (value >> 8) & 0xFF;
	block[TFS_LINK_OFFSET + 2] = (value >> 16) & 0xFF;	
	block[TFS_LINK_OFFSET + 3] = (value >> 24) & 0xFF;
}

int tfs_mkfs(char *filename, int nBytes){
	if (filename == NULL || nBytes < BLOCKSIZE){ //check for individual params
		return TFS_ERR_INVALID_PARAM;
	}
	int numBlocks = nBytes / BLOCKSIZE; //calculate number of blocks 
	int disk = openDisk(filename, nBytes); //create the disk
	if (disk < 0){
		return disk;
	}
	unsigned char block[BLOCKSIZE] = {0};

	block[TFS_TYPE_OFFSET] = TFS_SUPERBLOCK; //superblock initilized
	block[TFS_MAGIC_OFFSET] = TFS_MAGIC;

	if (numBlocks > 1) { //point to the first free block
		setLink(block, 1);
	}

	if (writeBlock(disk, 0, block) < 0) { //write the superblock to block 0
		closeDisk(disk);
		return TFS_ERR_DISK_WRITE;
	}

	for (int i = 1; i < numBlocks; i++){ // initilize all remaining blocks as free
		memset(block, 0, BLOCKSIZE);
		block[TFS_TYPE_OFFSET] = TFS_FREE;
		block[TFS_MAGIC_OFFSET] = TFS_MAGIC;

		//link to next free block
		if (i < numBlocks - 1){
			setLink(block, i + 1);
		}
		if (writeBlock(disk, i, block) < 0) {
			closeDisk(disk);
			return TFS_ERR_DISK_WRITE;
		}
	}
	return closeDisk(disk);
}

int tfs_mount(char *diskname){
	if (diskname == NULL) { //check for invalid file name 
		return TFS_ERR_INVALID_PARAM;
	}

	if (mountedDisk >= 0){ //only one file system can be mounted at a time 
		return TFS_ERR_ALREADY_MOUNTED;
	}

	int disk = openDisk(diskname, 0); //open existing disk without overwriting it 
	if (disk < 0){
		return disk;
	}
	unsigned char block[BLOCKSIZE];

	if (readBlock(disk, 0, block) < 0){ //read superblock
		closeDisk(disk);
		return TFS_ERR_DISK_READ;
	}

	if (block[TFS_TYPE_OFFSET] != TFS_SUPERBLOCK || block[TFS_MAGIC_OFFSET] != TFS_MAGIC){
		closeDisk(disk);
		return TFS_ERR_INVALID_FS;
	}

	int result = tfs_checkDisk(disk);
	if (result < 0) {
		closeDisk(disk);
		return result;
	}
	
	mountedDisk = disk; //set currently mounted disk
	return 0;
}

int tfs_unmount(void)
{
    if (mountedDisk < 0)
        return TFS_ERR_NOT_MOUNTED;

    int result = closeDisk(mountedDisk);
    mountedDisk = -1;
    tfs_clearOpenFiles();
    return result;
}
