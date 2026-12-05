FEATURES: AH

# Program 4 — TinyFS

TinyFS is a flat file system implemented in C. It uses a regular Unix file to emulate a disk with 256-byte blocks. The default disk has 40 blocks, and the formatter also supports other disk sizes.

## Contributions

### Ridhima Prashanth — File storage, defragmentation, and consistency checks

I implemented the linked lists for file data and free blocks, including allocating and reclaiming inode and data blocks, and wrote `tfs_writeFile`, `tfs_readByte`, and `tfs_deleteFile`. For feature A, I implemented `tfs_displayFragments` and `tfs_defrag` to show the block layout, compact occupied blocks, rebuild the free list, and update open-file entries when their inodes move. For feature H, I implemented `tfs_checkDisk` and connected it to `tfs_mount` to validate block headers, free-list and extent links, duplicate block claims, orphaned blocks, and whether extent counts match file sizes. I also added demo cases for storage, defrag, and consistency checks, along with a separate disk smoke test and a test runner.

### [Teammate 2 name] — Disk emulator and filesystem setup

### Elaina Lyons — Open-file management

I implemented `tfs_openFile`, `tfs_closeFile`, and `tfs_seek`. These functions in `tfs_storage.c` create or open files, manage entries in the open-file table, and move the current position within a file. In `tinyFSDemo.c` I also added tests for invalid filenames, opening the same file twice with independent positions, and valid and invalid seeks.

### Kalani Sterling - Disk Emulator and Filesystem setup

I implemented the disk emulator functions openDisk(), closeDisk(), readBlock(), and writeBlock() in libDisk.c. These functions handle disk creation, block-aligned reading, and writing, disk validation, and tracking open disk descriptors. I also implemented the file system setup functions `tfs_mkfs()`,`tfs_mount()`, and `tfs_unmount()` in `tfs_setup.c`. These functions handle formatting the disk, initilizing the superblock and linked list of free blocks, validating the file system, and managing the currently mounted disk. I also created `tinyFS_errno.h` to establish shared error codes across the implementation. And I developed and successfully ran independant tests for the disk emulator and file systems formatting. 

## On-disk layout
Every block stores its type at byte 0 and magic number `0x44` at byte 1. Bytes 2 and 3 are zero. Block 0 is the superblock and points to the head of the free list. Each inode stores a file name, file size, and the first extent block. Each extent links to the next extent and holds up to 248 bytes of file data. Block links and file sizes are stored as 32-bit little-endian values. A link of zero marks the end of a chain.

## Build and demo

Build the demo with:

```sh
make
```

Run the demo with:

```sh
./tinyFSDemo
```

Run the disk smoke test and full TinyFS demo checks with:

```sh
make test
```

The checks cover disk block I/O and persistence, file creation and reopening, reading and writing, seeking, closing files, an invalid
filename, and file contents after remounting. They also check that a failed out-of-space write leaves the existing contents intact.

- **Feature A:** The demo deletes a file to leave a gap, prints the block map before and after defrag, and verifies that the remaining free blocks are contiguous at the end. It reads the surviving file through the same open descriptor to check that the data and read position were preserved.
- **Feature H:** The demo verifies that mount rejects five corrupted images: a free-list cycle, orphaned free blocks, an out-of-range link, bad block magic, and a block of the wrong type on the free list.

The professor's `diskTest.c` and `tfsTest.c` are separate test programs with their own `main` functions.

## Tradeoffs and limitations

Linked lists let TinyFS reuse noncontiguous blocks, and finding a later extent requires walking the chain. Storage operations stage disk images in memory, so memory use grows with disk size. The implementation attempts to restore affected blocks after a write failure. Recovery after a crash is outside its scope.
Seeking to the end of a file is allowed but seeking beyond the end returns an error.
