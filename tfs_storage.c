#include "libDisk.h"
#include "tinyFS_errno.h"
#include "tinyFS_internal.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef unsigned char Block[BLOCKSIZE];

struct image {
    uint32_t count;
    Block *blocks;
};

struct tfs_open_entry *tfs_open_files;

static uint32_t get32(const unsigned char *block, unsigned int offset)
{
    uint32_t value = 0;
    for (unsigned int i = 0; i < 4; i++)
        value |= (uint32_t)block[offset + i] << (8 * i);
    return value;
}

static void put32(unsigned char *block, unsigned int offset, uint32_t value)
{
    for (unsigned int i = 0; i < 4; i++)
        block[offset + i] = (unsigned char)(value >> (8 * i));
}

static uint32_t link_of(const unsigned char *block)
{
    return get32(block, TFS_LINK_OFFSET);
}

static void set_link(unsigned char *block, uint32_t link)
{
    put32(block, TFS_LINK_OFFSET, link);
}

static void init_block(unsigned char *block, enum tfs_block_type type)
{
    memset(block, 0, BLOCKSIZE);
    block[TFS_TYPE_OFFSET] = type;
    block[TFS_MAGIC_OFFSET] = TFS_MAGIC;
}

static int valid_name(const unsigned char *name)
{
    for (unsigned int i = 0; i <= TFS_MAX_NAME; i++) {
        unsigned char c = name[i];
        if (c == 0)
            return i > 0;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9')))
            return 0;
    }
    return 0;
}

static uint32_t extent_count(uint32_t size)
{
    return size / TFS_EXTENT_CAPACITY + (size % TFS_EXTENT_CAPACITY != 0);
}

static int load_image(int disk, struct image *image)
{
    struct stat info;
    if (fstat(disk, &info) < 0)
        return TFS_ERR_DISK_READ;
    if (!S_ISREG(info.st_mode) || info.st_size < BLOCKSIZE ||
        info.st_size % BLOCKSIZE != 0 || info.st_size / BLOCKSIZE > INT_MAX ||
        (uintmax_t)info.st_size > SIZE_MAX)
        return TFS_ERR_CORUPT_FS;

    image->count = (uint32_t)(info.st_size / BLOCKSIZE);
    image->blocks = malloc((size_t)info.st_size);
    if (!image->blocks)
        return TFS_ERR_NO_MEMORY;

    for (uint32_t i = 0; i < image->count; i++) {
        int result = readBlock(disk, (int)i, image->blocks[i]);
        if (result < 0) {
            free(image->blocks);
            return result;
        }
    }
    return TFS_SUCCESS;
}

static int mark_chain(const struct image *image, unsigned char *seen,
                      uint32_t next, enum tfs_block_type type, uint32_t *length)
{
    *length = 0;
    while (next != 0) {
        if (next >= image->count || seen[next] ||
            image->blocks[next][TFS_TYPE_OFFSET] != type)
            return TFS_ERR_CORUPT_FS;

        seen[next] = 1;
        (*length)++;
        next = link_of(image->blocks[next]);
    }
    return TFS_SUCCESS;
}

static int check_image(const struct image *image)
{
    if (image->blocks[0][TFS_TYPE_OFFSET] != TFS_SUPERBLOCK ||
        get32(image->blocks[0], TFS_ROOT_OFFSET) != 0)
        return TFS_ERR_CORUPT_FS;

    unsigned char *seen = calloc(image->count, 1);
    if (!seen)
        return TFS_ERR_NO_MEMORY;
    seen[0] = 1;

    uint32_t length;
    int result = mark_chain(image, seen, link_of(image->blocks[0]),
                            TFS_FREE, &length);

    for (uint32_t i = 0; i < image->count && result == 0; i++) {
        const unsigned char *block = image->blocks[i];

        if (block[TFS_MAGIC_OFFSET] != TFS_MAGIC || block[2] || block[3]) {
            result = TFS_ERR_CORUPT_FS;
        } else if (block[TFS_TYPE_OFFSET] == TFS_INODE) {
            if (!valid_name(block + TFS_INODE_NAME_OFFSET)) {
                result = TFS_ERR_CORUPT_FS;
                break;
            }

            seen[i] = 1;
            result = mark_chain(image, seen, link_of(block), TFS_EXTENT, &length);
            if (result == 0 &&
                length != extent_count(get32(block, TFS_INODE_SIZE_OFFSET)))
                result = TFS_ERR_CORUPT_FS;
        }
    }

    for (uint32_t i = 0; i < image->count && result == 0; i++) {
        if (!seen[i])
            result = TFS_ERR_CORUPT_FS;
    }

    free(seen);
    return result;
}

int tfs_checkDisk(int disk)
{
    struct image image;
    int result = load_image(disk, &image);
    if (result < 0)
        return result;

    result = check_image(&image);
    free(image.blocks);
    return result;
}

static int load_mounted(struct image *image)
{
    if (mountedDisk < 0)
        return TFS_ERR_NOT_MOUNTED;
    return load_image(mountedDisk, image);
}

static int copy_image(const struct image *source, struct image *copy)
{
    copy->count = source->count;
    size_t bytes = (size_t)source->count * BLOCKSIZE;
    copy->blocks = malloc(bytes);
    if (!copy->blocks)
        return TFS_ERR_NO_MEMORY;

    memcpy(copy->blocks, source->blocks, bytes);
    return TFS_SUCCESS;
}

/* Write changed blocks only. Try to restore touched blocks on failure. */
static int save_image(const struct image *original, const struct image *updated)
{
    for (uint32_t i = 0; i < updated->count; i++) {
        if (memcmp(original->blocks[i], updated->blocks[i], BLOCKSIZE) == 0)
            continue;

        int result = writeBlock(mountedDisk, (int)i, updated->blocks[i]);
        if (result < 0) {
            int rollback_failed = 0;
            for (uint32_t j = 0; j <= i; j++) {
                if (memcmp(original->blocks[j], updated->blocks[j], BLOCKSIZE) != 0 &&
                    writeBlock(mountedDisk, (int)j, original->blocks[j]) < 0)
                    rollback_failed = 1;
            }
            return rollback_failed ? TFS_ERR_CORUPT_FS : result;
        }
    }
    return TFS_SUCCESS;
}

static uint32_t allocate_block(struct image *image, enum tfs_block_type type)
{
    uint32_t head = link_of(image->blocks[0]);
    if (head != 0) {
        set_link(image->blocks[0], link_of(image->blocks[head]));
        init_block(image->blocks[head], type);
    }
    return head;
}

static void release_block(struct image *image, uint32_t number)
{
    uint32_t head = link_of(image->blocks[0]);
    init_block(image->blocks[number], TFS_FREE);
    set_link(image->blocks[number], head);
    set_link(image->blocks[0], number);
}

static void release_extents(struct image *image, uint32_t inode)
{
    uint32_t next = link_of(image->blocks[inode]);
    set_link(image->blocks[inode], 0);

    while (next != 0) {
        uint32_t current = next;
        next = link_of(image->blocks[current]);
        release_block(image, current);
    }
}

static struct tfs_open_entry *find_open(fileDescriptor fd)
{
    for (struct tfs_open_entry *entry = tfs_open_files; entry; entry = entry->next) {
        if (entry->fd == fd)
            return entry;
    }
    return NULL;
}

static void remove_entries(uint32_t inode)
{
    struct tfs_open_entry **slot = &tfs_open_files;

    while (*slot) {
        struct tfs_open_entry *entry = *slot;
        if (entry->inode == inode) {
            *slot = entry->next;
            free(entry);
        } else {
            slot = &entry->next;
        }
    }
}

void tfs_clearOpenFiles(void)
{
    while (tfs_open_files) {
        struct tfs_open_entry *entry = tfs_open_files;
        tfs_open_files = entry->next;
        free(entry);
    }
}

int tfs_createInode(const char *name)
{
    if (!name || !valid_name((const unsigned char *)name))
        return TFS_ERR_INVALID_NAME;

    struct image original, updated;
    int result = load_mounted(&original);
    if (result < 0)
        return result;

    result = check_image(&original);
    if (result == 0)
        result = copy_image(&original, &updated);

    if (result == 0) {
        uint32_t inode = allocate_block(&updated, TFS_INODE);
        if (inode == 0) {
            result = TFS_ERR_NO_SPACE;
        } else {
            memcpy(updated.blocks[inode] + TFS_INODE_NAME_OFFSET,
                   name, strlen(name) + 1);
            result = save_image(&original, &updated);
            if (result == 0)
                result = (int)inode;
        }
        free(updated.blocks);
    }

    free(original.blocks);
    return result;
}

static int load_file(fileDescriptor fd, struct image *image,
                     struct tfs_open_entry **entry)
{
    if (mountedDisk < 0)
        return TFS_ERR_NOT_MOUNTED;

    *entry = find_open(fd);
    if (!*entry)
        return TFS_ERR_INVALID_FD;

    int result = load_mounted(image);
    if (result < 0)
        return result;

    uint32_t inode = (*entry)->inode;
    result = check_image(image);
    if (result == 0 && (inode == 0 || inode >= image->count ||
                        image->blocks[inode][TFS_TYPE_OFFSET] != TFS_INODE))
        result = TFS_ERR_INVALID_FD;

    if (result < 0)
        free(image->blocks);
    return result;
}

static int write_extents(struct image *image, uint32_t inode,
                         const char *buffer, uint32_t size)
{
    release_extents(image, inode);
    uint32_t previous = inode;
    uint32_t remaining = size;

    while (remaining > 0) {
        uint32_t extent = allocate_block(image, TFS_EXTENT);
        if (extent == 0)
            return TFS_ERR_NO_SPACE;

        uint32_t chunk = remaining > TFS_EXTENT_CAPACITY
                         ? TFS_EXTENT_CAPACITY : remaining;
        memcpy(image->blocks[extent] + TFS_EXTENT_DATA_OFFSET, buffer, chunk);
        set_link(image->blocks[previous], extent);

        previous = extent;
        buffer += chunk;
        remaining -= chunk;
    }

    put32(image->blocks[inode], TFS_INODE_SIZE_OFFSET, size);
    return TFS_SUCCESS;
}

int tfs_writeFile(fileDescriptor fd, char *buffer, int size)
{
    if (size < 0 || (size > 0 && !buffer))
        return TFS_ERR_INVALID_PARAM;

    struct image original, updated;
    struct tfs_open_entry *entry;
    int result = load_file(fd, &original, &entry);
    if (result < 0)
        return result;

    result = copy_image(&original, &updated);
    if (result == 0) {
        result = write_extents(&updated, entry->inode, buffer, (uint32_t)size);
        if (result == 0)
            result = save_image(&original, &updated);
        if (result == 0)
            entry->offset = 0;
        free(updated.blocks);
    }

    free(original.blocks);
    return result;
}

int tfs_deleteFile(fileDescriptor fd)
{
    struct image original, updated;
    struct tfs_open_entry *entry;
    int result = load_file(fd, &original, &entry);
    if (result < 0)
        return result;

    result = copy_image(&original, &updated);
    if (result == 0) {
        uint32_t inode = entry->inode;
        release_extents(&updated, inode);
        release_block(&updated, inode);
        result = save_image(&original, &updated);
        if (result == 0)
            remove_entries(inode);
        free(updated.blocks);
    }

    free(original.blocks);
    return result;
}

int tfs_readByte(fileDescriptor fd, char *buffer)
{
    if (!buffer)
        return TFS_ERR_INVALID_PARAM;

    struct image image;
    struct tfs_open_entry *entry;
    int result = load_file(fd, &image, &entry);
    if (result < 0)
        return result;

    const unsigned char *inode = image.blocks[entry->inode];
    if (entry->offset >= get32(inode, TFS_INODE_SIZE_OFFSET)) {
        result = TFS_ERR_EOF;
    } else {
        uint32_t extent = link_of(inode);
        for (uint32_t skip = entry->offset / TFS_EXTENT_CAPACITY; skip > 0; skip--)
            extent = link_of(image.blocks[extent]);

        memcpy(buffer, image.blocks[extent] + TFS_EXTENT_DATA_OFFSET +
                       entry->offset % TFS_EXTENT_CAPACITY, 1);
        entry->offset++;
    }

    free(image.blocks);
    return result;
}

int tfs_displayFragments(void)
{
    struct image image;
    int result = load_mounted(&image);
    if (result < 0)
        return result;

    const char symbols[] = "?SIEF";
    puts("Blocks (S=superblock I=inode E=extent F=free ?=unknown):");

    for (uint32_t i = 0; i < image.count; i++) {
        unsigned char type = image.blocks[i][TFS_TYPE_OFFSET];

        if (i % 32 == 0)
            printf("%8u  ", (unsigned int)i);
        putchar(type < sizeof symbols - 1 ? symbols[type] : '?');
        if (i % 32 == 31 || i + 1 == image.count)
            putchar('\n');
    }

    free(image.blocks);
    return TFS_SUCCESS;
}

static void compact_image(const struct image *original, struct image *updated,
                          uint32_t *new_block)
{
    uint32_t next_used = 1;
    for (uint32_t i = 1; i < original->count; i++) {
        if (original->blocks[i][TFS_TYPE_OFFSET] != TFS_FREE)
            new_block[i] = next_used++;
    }

    set_link(updated->blocks[0], next_used < updated->count ? next_used : 0);

    for (uint32_t i = 1; i < original->count; i++) {
        if (new_block[i] != 0) {
            unsigned char *dest = updated->blocks[new_block[i]];
            memcpy(dest, original->blocks[i], BLOCKSIZE);
            set_link(dest, new_block[link_of(dest)]);
        }
    }

    for (uint32_t i = next_used; i < updated->count; i++) {
        init_block(updated->blocks[i], TFS_FREE);
        set_link(updated->blocks[i], i + 1 < updated->count ? i + 1 : 0);
    }
}

int tfs_defrag(void)
{
    struct image original, updated;
    int result = load_mounted(&original);
    if (result < 0)
        return result;

    result = check_image(&original);
    if (result == 0)
        result = copy_image(&original, &updated);

    if (result == 0) {
        uint32_t *new_block = calloc(original.count, sizeof *new_block);
        if (!new_block) {
            result = TFS_ERR_NO_MEMORY;
        } else {
            compact_image(&original, &updated, new_block);
            result = save_image(&original, &updated);

            if (result == 0) {
                for (struct tfs_open_entry *entry = tfs_open_files;
                     entry; entry = entry->next)
                    entry->inode = new_block[entry->inode];
            }

            free(new_block);
        }
        free(updated.blocks);
    }

    free(original.blocks);
    return result;
}

fileDescriptor tfs_openFile(char *name)
{
    if (mountedDisk < 0)
        return TFS_ERR_NOT_MOUNTED;
    if (!name || !valid_name((const unsigned char *)name))
        return TFS_ERR_INVALID_NAME;

    // Choose an unused file descriptor
    int fd = 1;
    while (find_open(fd)) {
        if (fd == INT_MAX)
            return TFS_ERR_NO_SPACE;

        fd++;
    }

    // Make space for the open-file entry
    struct tfs_open_entry *entry = malloc(sizeof *entry);
    if (!entry)
        return TFS_ERR_NO_MEMORY;

    // Load and check the disk
    struct image image;
    int result = load_mounted(&image); // reads the blocks
    if (result < 0) {
        free(entry);
        return result;
    }

    result = check_image(&image); // checks that the disk structure is consistent

    if (result < 0) {
        free(image.blocks);
        free(entry);
        return result;
    }

    // Look for an existing file
    int inode = 0;

    // check one block at a time, starting with block 1 (block 0 is the superblock)
    for (uint32_t i = 1; i < image.count; i++) {
        // if inode block then compare the name in the inode with the name passed to the function
        if (image.blocks[i][TFS_TYPE_OFFSET] == TFS_INODE && 
            strcmp((char *)image.blocks[i] + TFS_INODE_NAME_OFFSET,
                name) == 0) {
            // If the names match, save the block number in inode and stop searching
            inode = (int)i;
            break;
        }
    }

    // Create the file if it wasn’t found
    if (inode == 0) {
        inode = tfs_createInode(name);
        if (inode < 0) {
            free(entry);
            free(image.blocks);
            return inode;
        }
    }

    free(image.blocks); 

    // Fill in the entry and return the descriptor
    entry->fd = fd;
    entry->inode = (uint32_t)inode;
    entry->offset = 0;

    entry->next = tfs_open_files;
    tfs_open_files = entry;

    return fd;
}

int tfs_closeFile(fileDescriptor fd)
{
    // removes one entry from the open-file table. It frees the memory used to track that opening, 
    // but the file and its contents stay on the disk
    if (mountedDisk < 0)
        return TFS_ERR_NOT_MOUNTED;

    // Start at the beginning of the list
    // tfs_open_files → entry A → entry B → entry C → NULL
    struct tfs_open_entry **slot = &tfs_open_files;

    // Visit each entry
    while (*slot) {
        struct tfs_open_entry *entry = *slot;

        // Check whether this is the entry we want.
        if (entry->fd == fd) {
            *slot = entry->next; // changes the preceding link to skip over this entry.
            free(entry);
            return TFS_SUCCESS;
        }

        slot = &entry->next;
    }

    // Handle a descriptor that wasn’t found
    return TFS_ERR_INVALID_FD;

}

// Moves the current position for an open file
int tfs_seek(fileDescriptor fd, int offset)
{
    if (offset < 0)
        return TFS_ERR_INVALID_OFFSET;

    // Find the open file and load its information
    struct image image;
    struct tfs_open_entry *entry;

    int result = load_file(fd, &image, &entry);

    if (result < 0)
        return result;
    
    // Read the file’s size from its inode
    uint32_t size = get32(image.blocks[entry->inode],
                      TFS_INODE_SIZE_OFFSET);
    
    // Check that the new offset is valid
    if ((uint32_t)offset > size) {
        // allows an offset equal to the file size, but rejects one beyond it. seeking to end of file succeeds, but 
        // subsequent read returns TFS_ERR_EOF
        free(image.blocks);
        return TFS_ERR_INVALID_OFFSET;
    }

    // move the position
    entry->offset = (uint32_t)offset;

    free(image.blocks); // load_file allocated that memory when it loaded the disk
    return TFS_SUCCESS;
}
