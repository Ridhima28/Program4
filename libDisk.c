#define _POSIX_C_SOURCE 200809L
#define MAX_DISKS 1024
#include "libDisk.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "tinyFS_errno.h"

static int openDisks[MAX_DISKS] = {0}; //tracks which disk descriptors are currently open
// 0 = disk not open, 1 = disk is open 

int openDisk(char *filename, int nBytes) {
	// filename = name of file representing the disk
	// nBytes = requested disk size in Bytes 
	// returns the disk descriptor or a negative error code
	int disk;
	if (filename == NULL || nBytes < 0){
		return TFS_ERR_INVALID_PARAM;
	}
	if (nBytes == 0){ //open existing disk
		disk = open(filename, O_RDWR);
		if (disk < 0){
			return TFS_ERR_DISK_OPEN;
		}
		if (disk >= MAX_DISKS){
			close(disk);
			return TFS_ERR_DISK_OPEN;
		}
		openDisks[disk] = 1;
		return disk;
	}
	if (nBytes < BLOCKSIZE){ //check minimum disk size
		return TFS_ERR_INVALID_PARAM;
	}

	nBytes = (nBytes / BLOCKSIZE) * BLOCKSIZE; //multiple of a blocksize
	disk = open(filename, O_RDWR | O_CREAT | O_TRUNC, 0666); //create or overwrite the disk
	
	if (disk < 0){
		return TFS_ERR_DISK_OPEN;
	}
	if (ftruncate(disk, nBytes) < 0){ //set disk size
		close(disk);
		return TFS_ERR_DISK_OPEN;
	}

	if (disk >= MAX_DISKS){
                close(disk);
		return TFS_ERR_DISK_OPEN;
        }
	
	openDisks[disk] = 1;
	return disk;
}

int closeDisk(int disk){
	// disk = descriptor of disk to close 
	// returns 0 on success or a negative error code
	if (disk < 0 || disk >= MAX_DISKS || openDisks[disk] == 0){
		return TFS_ERR_INVALID_PARAM;
	}
	if (close(disk) < 0){
		return TFS_ERR_DISK_CLOSE;
	}
	openDisks[disk] = 0;
	return 0;
} 

int readBlock(int disk, int bNum, void *block){
	//disk = descriptor of the open disk
	//bNum = block number to read 
	//block = buffer where the block of data is stored after being read from the disk
	//returns 0 on sucess or a negative error code 

	if (disk < 0 || disk >= MAX_DISKS || openDisks[disk] == 0 || bNum < 0 || block == NULL){
		return TFS_ERR_INVALID_PARAM;
	}
	off_t diskSize = lseek(disk, 0, SEEK_END); //find total size of the disk
	if (diskSize < 0){
		return TFS_ERR_DISK_READ;
	}
	if (bNum >= diskSize / BLOCKSIZE){ //checks block number is valid
		return TFS_ERR_INVALID_BLOCK;
	}
	if (lseek(disk, (off_t)bNum * BLOCKSIZE, SEEK_SET) < 0){ // moves to the requested block
		return TFS_ERR_DISK_READ;
	}
	if (read(disk, block, BLOCKSIZE) != BLOCKSIZE){ // read 256 bytes into the buffer
		return TFS_ERR_DISK_READ;
	}
	return 0;
}

int writeBlock(int disk, int bNum, void *block){
	//disk = descriptor of the open disk
	//bNum = block number to write to
	//block = buffer containing the data to write to the disk

	if (disk < 0 || disk >= MAX_DISKS || openDisks[disk] == 0 ||
		bNum < 0 || block == NULL) {
		return TFS_ERR_INVALID_PARAM;
	}

	off_t diskSize = lseek(disk, 0, SEEK_END); //find total size of the disk
	if (diskSize < 0){
		return TFS_ERR_DISK_WRITE;
	}
	if (bNum >= diskSize / BLOCKSIZE){ //checks block number is valid
		return TFS_ERR_INVALID_BLOCK;
	}
	if (lseek(disk, (off_t)bNum * BLOCKSIZE, SEEK_SET) < 0){ //moves to the requested block 
		return TFS_ERR_DISK_WRITE;
	}
	if (write(disk, block, BLOCKSIZE) != BLOCKSIZE){ // write 256 bytes to the disk
		return TFS_ERR_DISK_WRITE;
	}
	return 0;
}


