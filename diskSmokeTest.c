#define _POSIX_C_SOURCE 200809L

#include "libDisk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { DISKS = 4, BLOCKS = 50 };
static char paths[DISKS][32];
static const int sample[] = {25, 39, 8, 9, 15, 21, 25, 33, 35, 42};

static void cleanup(void)
{
    for (int i = 0; i < DISKS; i++) {
        if (paths[i][0] != '\0')
            unlink(paths[i]);
    }
}

static void require(int condition, const char *message, int disk, int block)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s (disk %d, block %d)\n", message, disk, block);
        exit(EXIT_FAILURE);
    }
}

int main(void)
{
    int disks[DISKS];
    require(atexit(cleanup) == 0, "register fixture cleanup", -1, -1);

    for (int i = 0; i < DISKS; i++) {
        strcpy(paths[i], "/tmp/tinyfs-disk-XXXXXX");
        int temp = mkstemp(paths[i]);
        require(temp >= 0 && close(temp) == 0, "create temporary image", i, -1);
        disks[i] = openDisk(paths[i], BLOCKS * BLOCKSIZE + 17);
        require(disks[i] >= 0, "open rounded-size disk", i, -1);
    }

    for (int i = 0; i < DISKS; i++) {
        unsigned char buffer[BLOCKSIZE];
        memset(buffer, '$' + i, sizeof buffer);

        for (size_t j = 0; j < sizeof sample / sizeof sample[0]; j++)
            require(writeBlock(disks[i], sample[j], buffer) == 0,
                    "write full block", i, sample[j]);

        require(writeBlock(disks[i], BLOCKS, buffer) < 0,
                "reject one-past-end write", i, BLOCKS);
        require(readBlock(disks[i], -1, buffer) < 0, "reject negative block", i, -1);
    }

    for (int i = 0; i < DISKS; i++) {
        unsigned char actual[BLOCKSIZE];
        unsigned char expected[BLOCKSIZE];
        memset(expected, '$' + i, sizeof expected);

        require(closeDisk(disks[i]) == 0, "close writer", i, -1);
        require(readBlock(disks[i], 0, actual) < 0, "reject closed descriptor", i, 0);

        int disk = openDisk(paths[i], 0);
        require(disk >= 0, "reopen existing image", i, -1);

        for (size_t j = 0; j < sizeof sample / sizeof sample[0]; j++) {
            require(readBlock(disk, sample[j], actual) == 0,
                    "read full block", i, sample[j]);
            require(memcmp(actual, expected, sizeof actual) == 0,
                    "all bytes persisted on the correct disk", i, sample[j]);
        }

        require(readBlock(disk, BLOCKS, actual) < 0, "reject one-past-end read", i, BLOCKS);
        require(closeDisk(disk) == 0, "close reader", i, -1);
    }

    puts("PASS: four-disk block I/O and reopen persistence");
    return EXIT_SUCCESS;
}
