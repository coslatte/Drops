#pragma once
#include <stdint.h>

/* ABI shared with storage.blood. All byte counts are unsigned, including sparse files. */
struct capacity {
    uint64_t total, used, available, free_bytes, readonly, mount;
};
struct node {
    uint64_t depth, directory, link, boundary, allocated, logical, inode, links, changed, nanos,
        modified;
};
