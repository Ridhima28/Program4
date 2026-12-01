FEATURES: 

# Program4 — TinyFS baseline

The public headers declare the assignment APIs and the two add-on functions for
feature A and H. The private header proposes a shared block layout and declares the
feature H checker. This is the initial agreement on interfaces.

## Proposed shared design

- Each block is 256 bytes. Byte 0 is its type, byte 1 is magic 0x44, and bytes 2–3 are zero.
- Block 0 is the superblock. Its link points to the head of the free list. The root inode field is zero for the flat namespace.
- An inode stores the file name, file size, and the first data block number. Each data extent links to the next extent and holds up to 248 data bytes. Each free block links to the next free block.
- Links and file sizes are unsigned 32-bit little-endian values. A zero link ends a chain.
- Each open-file entry stores a descriptor, inode block number, and current byte offset. Agree on lookup, invalidation, and inode relocation interfaces before wiring up deletion and defrag.


NOTE : Will update the first line to `FEATURES: AH` once both features are implemented and
demonstrated. Add partner names, tradeoffs, and any limitations before submission.
