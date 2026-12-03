#define _POSIX_C_SOURCE 200809L

#include "tinyFS.h"
#include "tinyFS_errno.h"
#include "tinyFS_internal.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static char disk_path[] = "/tmp/tinyfs-demo-XXXXXX";

static void remove_image(void)
{
    unlink(disk_path);
}

#ifdef TFS_DEMO_STORAGE_ONLY
/* Temporary adapter until the public open/close/seek module lands. */
static fileDescriptor open_demo_file(char *name)
{
    int inode = tfs_createInode(name);
    require(inode > 0, "allocate test inode");

    struct tfs_open_entry *entry = malloc(sizeof *entry);
    require(entry != NULL, "allocate test descriptor");
    *entry = (struct tfs_open_entry){inode, (uint32_t)inode, 0, tfs_open_files};
    tfs_open_files = entry;
    return entry->fd;
}
#else
static fileDescriptor open_demo_file(char *name)
{
    fileDescriptor fd = tfs_openFile(name);
    require(fd >= 0, "open or create demo file");
    return fd;
}
#endif

static void read_expected(fileDescriptor fd, const char *expected, size_t size)
{
    for (size_t i = 0; i < size; i++) {
        char actual;
        require(tfs_readByte(fd, &actual) == TFS_SUCCESS, "read expected byte");
        require(actual == expected[i], "file byte matches expected value");
    }

    char byte;
    require(tfs_readByte(fd, &byte) == TFS_ERR_EOF, "report EOF");
}

static int has_free_gap(void)
{
    int saw_free = 0;
    int gap = 0;
    unsigned char block[BLOCKSIZE];
    int image = open(disk_path, O_RDONLY);
    require(image >= 0, "open image to verify block order");

    for (int i = 1; i < DEFAULT_DISK_SIZE / BLOCKSIZE; i++) {
        require(pread(image, block, sizeof block, (off_t)i * BLOCKSIZE) == BLOCKSIZE,
                "read block map");
        if (block[TFS_TYPE_OFFSET] == TFS_FREE) {
            saw_free = 1;
        } else if (saw_free) {
            gap = 1;
            break;
        }
    }

    require(close(image) == 0, "close block map image");
    return gap;
}

static void demo_core_and_defrag(void)
{
    require(tfs_mkfs(disk_path, DEFAULT_DISK_SIZE) == TFS_SUCCESS, "format image");
    require(tfs_mount(disk_path) == TFS_SUCCESS, "mount formatted image");
    require(tfs_mount(disk_path) == TFS_ERR_ALREADY_MOUNTED, "reject second mount");

    fileDescriptor gap = open_demo_file("gap");
    fileDescriptor kept = open_demo_file("keep");
    char payload[2 * TFS_EXTENT_CAPACITY + 17];

    for (size_t i = 0; i < sizeof payload; i++)
        payload[i] = (char)(i % 127);

    require(tfs_writeFile(gap, payload, 1) == TFS_SUCCESS, "write disposable file");
    require(tfs_writeFile(kept, payload, sizeof payload) == TFS_SUCCESS,
            "write across three extents");

    static char oversized[DEFAULT_DISK_SIZE];
    require(tfs_writeFile(kept, oversized, sizeof oversized) == TFS_ERR_NO_SPACE,
            "reject write that exceeds disk capacity");

#ifndef TFS_DEMO_STORAGE_ONLY
    require(tfs_seek(kept, TFS_EXTENT_CAPACITY) == TFS_SUCCESS, "seek to next extent");
    char byte;
    require(tfs_readByte(kept, &byte) == TFS_SUCCESS &&
            byte == payload[TFS_EXTENT_CAPACITY], "read from seek position");
    require(tfs_seek(kept, 0) == TFS_SUCCESS, "rewind file");
#endif

    require(tfs_deleteFile(gap) == TFS_SUCCESS, "delete disposable file");
    require(has_free_gap(), "deletion leaves a gap before occupied blocks");
    puts("Before defrag:");
    require(tfs_displayFragments() == TFS_SUCCESS, "display fragmented image");

    /* Leave the descriptor open at a nonzero offset during relocation. */
    char first;
    require(tfs_readByte(kept, &first) == TFS_SUCCESS && first == payload[0],
            "read first byte before relocation");
    require(tfs_defrag() == TFS_SUCCESS, "compact image");
    puts("After defrag:");
    require(tfs_displayFragments() == TFS_SUCCESS, "display compacted image");
    require(!has_free_gap(), "all free blocks follow the occupied blocks");
    read_expected(kept, payload + 1, sizeof payload - 1);

#ifndef TFS_DEMO_STORAGE_ONLY
    require(tfs_closeFile(kept) == TFS_SUCCESS, "close file");
    require(tfs_readByte(kept, &first) == TFS_ERR_INVALID_FD,
            "closed descriptor cannot read");
#endif

    require(tfs_unmount() == TFS_SUCCESS, "unmount after defrag");
    require(tfs_mount(disk_path) == TFS_SUCCESS, "remount compacted image");

#ifndef TFS_DEMO_STORAGE_ONLY
    kept = open_demo_file("keep");
    read_expected(kept, payload, sizeof payload);
    require(tfs_closeFile(kept) == TFS_SUCCESS, "close reopened file");
#endif

    require(tfs_unmount() == TFS_SUCCESS, "unmount compacted image");
    puts("PASS: storage and feature A");
}

static void demo_small_and_large_files(void)
{
    const char *phrases[] = {"hello world from (a) file ", "(b) file content "};
    const size_t sizes[] = {200, 1000};
    char names[][6] = {"afile", "bfile"};
    char contents[2][1000];
    fileDescriptor files[2];
    char byte;

    require(tfs_mkfs(disk_path, 50 * BLOCKSIZE + 17) == TFS_SUCCESS,
            "format a non-default disk with a partial trailing block");
    require(tfs_mount(disk_path) == TFS_SUCCESS, "mount non-default disk");

    for (size_t i = 0; i < 2; i++) {
        files[i] = open_demo_file(names[i]);
        require(tfs_readByte(files[i], &byte) == TFS_ERR_EOF, "new file is empty");

        for (size_t j = 0; j < sizes[i]; j++)
            contents[i][j] = phrases[i][j % strlen(phrases[i])];

        contents[i][sizes[i] - 1] = '\0';
        require(tfs_writeFile(files[i], contents[i], (int)sizes[i]) == TFS_SUCCESS,
                "write professor's fixture");
        read_expected(files[i], contents[i], sizes[i]);
    }

#ifndef TFS_DEMO_STORAGE_ONLY
    require(tfs_closeFile(files[0]) == TFS_SUCCESS, "close afile");
    require(tfs_deleteFile(files[0]) == TFS_ERR_INVALID_FD,
            "delete using a closed descriptor fails");
    files[0] = open_demo_file(names[0]);
    read_expected(files[0], contents[0], sizes[0]);

    require(tfs_unmount() == TFS_SUCCESS, "unmount professor's fixtures");
    require(tfs_mount(disk_path) == TFS_SUCCESS, "remount professor's fixtures");

    for (size_t i = 0; i < 2; i++) {
        files[i] = open_demo_file(names[i]);
        read_expected(files[i], contents[i], sizes[i]);
    }
#endif

    require(tfs_deleteFile(files[0]) == TFS_SUCCESS, "delete afile");
    require(tfs_writeFile(files[1], contents[1], 5) == TFS_SUCCESS, "shrink bfile");
    read_expected(files[1], contents[1], 5);
    require(tfs_writeFile(files[1], NULL, 0) == TFS_SUCCESS, "truncate bfile to zero");
    require(tfs_readByte(files[1], &byte) == TFS_ERR_EOF, "truncated file is empty");
    require(tfs_deleteFile(files[1]) == TFS_SUCCESS, "delete bfile");
    require(tfs_unmount() == TFS_SUCCESS, "unmount fixture disk");
    require(tfs_mount(disk_path) == TFS_SUCCESS, "deleted extents returned to free list");
    require(tfs_unmount() == TFS_SUCCESS, "unmount empty fixture disk");
    puts("PASS: 200-byte and 1000-byte file fixtures");
}

static void demo_consistency(void)
{
    require(tfs_mkfs(disk_path, DEFAULT_DISK_SIZE) == TFS_SUCCESS,
            "format corruption fixture");
    require(tfs_mount(disk_path) == TFS_SUCCESS, "accept intact fixture");
    require(tfs_unmount() == TFS_SUCCESS, "unmount intact fixture");

    const struct {
        off_t offset;
        unsigned char value;
        const char *description;
    } cases[] = {
        {BLOCKSIZE + TFS_LINK_OFFSET, 1, "free-list cycle"},
        {TFS_LINK_OFFSET, 0, "orphaned free blocks"},
        {TFS_LINK_OFFSET, 255, "out-of-range free-list head"},
        {BLOCKSIZE + TFS_MAGIC_OFFSET, 0, "bad free-block magic"},
        {BLOCKSIZE + TFS_TYPE_OFFSET, TFS_EXTENT, "wrong block type on free list"},
    };

    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        require(tfs_mkfs(disk_path, DEFAULT_DISK_SIZE) == TFS_SUCCESS,
                "reset corruption fixture");

        int image = open(disk_path, O_RDWR);
        require(image >= 0, "open disposable corruption fixture");
        require(pwrite(image, &cases[i].value, 1, cases[i].offset) == 1,
                "modify fixture");
        require(close(image) == 0, "close corrupted image");

        require(tfs_mount(disk_path) == TFS_ERR_CORUPT_FS, cases[i].description);
        require(tfs_unmount() == TFS_ERR_NOT_MOUNTED,
                "failed mount leaves no mounted disk");
        printf("  Rejected %s\n", cases[i].description);
    }

    require(tfs_mkfs(disk_path, DEFAULT_DISK_SIZE) == TFS_SUCCESS,
            "reformat discarded fixture");
    require(tfs_mount(disk_path) == TFS_SUCCESS, "mount works after failed mount");
    require(tfs_unmount() == TFS_SUCCESS, "unmount reformatted image");
    puts("PASS: feature H (mount rejects inconsistent images)");
}

#ifndef TFS_DEMO_STORAGE_ONLY
    static void demo_open_close_seek(void)
    {
        require(tfs_openFile("notes") == TFS_ERR_NOT_MOUNTED,
            "open without a mounted disk");
        require(tfs_closeFile(1) == TFS_ERR_NOT_MOUNTED,
                "close without a mounted disk");
        require(tfs_seek(1, 0) == TFS_ERR_NOT_MOUNTED,
                "seek without a mounted disk");

        require(tfs_mkfs(disk_path, DEFAULT_DISK_SIZE) == TFS_SUCCESS,
            "format open-file test disk");

        require(tfs_mount(disk_path) == TFS_SUCCESS,
                "mount open-file test disk");
        
        // Test invalid filenames
        require(tfs_openFile("12345678901") == TFS_ERR_INVALID_NAME,
            "reject a filename longer than 10 characters");

        // Opening same file twice
        fileDescriptor first = tfs_openFile("notes");
        require(first >= 0, "create notes");

        require(tfs_writeFile(first, "Hello", 5) == TFS_SUCCESS,
                "write notes");

        fileDescriptor second = tfs_openFile("notes");
        require(second >= 0, "open notes a second time");
        require(second != first, "each opening has a different descriptor");

        char byte;

        require(tfs_readByte(first, &byte) == TFS_SUCCESS && byte == 'H',
                "first opening reads H");

        require(tfs_readByte(first, &byte) == TFS_SUCCESS && byte == 'e',
                "first opening advances to e");

        require(tfs_readByte(second, &byte) == TFS_SUCCESS && byte == 'H',
                "second opening has its own position");

        // Test seek and its boundaries
        require(tfs_seek(first, 1) == TFS_SUCCESS,
        "seek to position 1");

        require(tfs_readByte(first, &byte) == TFS_SUCCESS && byte == 'e',
                "read e after seeking");
        
        // The previous read left first at position 2. 
        require(tfs_seek(first, -1) == TFS_ERR_INVALID_OFFSET,
                "reject a negative seek");

        require(tfs_readByte(first, &byte) == TFS_SUCCESS && byte == 'l',
                "negative seek leaves position unchanged");

        // That read left first at position 3.
        require(tfs_seek(first, 6) == TFS_ERR_INVALID_OFFSET,
                "reject a seek beyond the end");

        require(tfs_readByte(first, &byte) == TFS_SUCCESS && byte == 'l',
                "out-of-range seek leaves position unchanged");
        
        require(tfs_closeFile(first) == TFS_SUCCESS,
                "close first descriptor");

        require(tfs_closeFile(second) == TFS_SUCCESS,
                "close second descriptor");

        require(tfs_unmount() == TFS_SUCCESS,
                "unmount open-file test disk");

        puts("PASS: open, close, and seek checks");
    }
#endif

int main(void)
{
    int temp_fd = mkstemp(disk_path);
    require(temp_fd >= 0, "create temporary disk image");
    require(atexit(remove_image) == 0, "register cleanup");
    require(close(temp_fd) == 0, "close temporary descriptor");

#ifdef TFS_DEMO_STORAGE_ONLY
    puts("Storage-only mode. Public open, close, and seek cases are skipped.");
#endif

    demo_small_and_large_files();
    demo_core_and_defrag();
    #ifndef TFS_DEMO_STORAGE_ONLY
        demo_open_close_seek();
    #endif
    demo_consistency();
    puts("All enabled TinyFS demo checks passed.");
    return EXIT_SUCCESS;
}
