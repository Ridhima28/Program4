FEATURES: AH

# Program 4 — TinyFS

TinyFS is a flat file system implemented in C. It uses a regular Unix file to emulate a disk with 256-byte blocks. The default disk has 40 blocks, and the formatter also supports other disk sizes.

## Contributions

### Ridhima Prashanth — File storage, defragmentation, and consistency checks

I implemented the linked lists for file data and free blocks, including allocating and reclaiming inode and data blocks, and wrote `tfs_writeFile`, `tfs_readByte`, and `tfs_deleteFile`. For feature A, I implemented `tfs_displayFragments` and `tfs_defrag` to show the block layout, compact occupied blocks, rebuild the free list, and update open-file entries when their inodes move. For feature H, I implemented `tfs_checkDisk` and connected it to `tfs_mount` to validate block headers, free-list and extent links, duplicate block claims, orphaned blocks, and whether extent counts match file sizes. I also added demo cases for storage, defrag, and consistency checks, along with a separate disk smoke test and a test runner.

### [Teammate 2 name] — Disk emulator and filesystem setup



### [Teammate 3 name] — Open-file management


## On-disk layout

Every block stores its type at byte 0 and magic number `0x44` at byte 1. Bytes 2 and 3 are zero. Block 0 is the superblock and points to the head of the free list. Each inode stores a file name, file size, and the first extent block. Each extent links to the next extent and holds up to 248 bytes of file data. Block links and file sizes are stored as 32-bit little-endian values. A link of zero marks the end of a chain.

## Build and demo

Run the current disk, storage, and feature checks with:

```sh
make test
```

The storage-only run passed the four-disk I/O and reopen checks, the 200-byte and 1000-byte file cases, and the out-of-space write check. The out-of-space test verifies that the existing file contents survive a failed replacement.

- **Feature A:** The demo deletes a file to leave a gap, prints the block map before and after defrag, and verifies that the remaining free blocks are contiguous at the end. It reads the surviving file through the same open descriptor to check that the data and read position were preserved.
- **Feature H:** The demo verifies that mount rejects five corrupted images: a free-list cycle, orphaned free blocks, an out-of-range link, bad block magic, and a block of the wrong type on the free list.

Once the open-file module is integrated, set `OPEN_FILE_SRC` in the Makefile to its filename and run:

```sh
make clean
make
make test
./tinyFSDemo
```

The full API run will also check seek, closed descriptors, and file contents after remount. The professor's `diskTest.c` and `tfsTest.c` are separate test programs with their own `main` functions.

## Tradeoffs and limitations

Linked lists let TinyFS reuse noncontiguous blocks, and finding a later extent requires walking the chain. Storage operations stage disk images in memory, so memory use grows with disk size. The implementation attempts to restore affected blocks after a write failure. Recovery after a crash is outside its scope.