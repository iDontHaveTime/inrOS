#ifndef BOOT_PARAMS_MEMORY_MAP_H
#define BOOT_PARAMS_MEMORY_MAP_H

#include <stdint.h>

#define MEMORY_TYPE_USABLE 0x0
#define MEMORY_TYPE_KERNEL 0x1
#define MEMORY_TYPE_ACPI 0x2
#define MEMORY_TYPE_RESERVED 0x3

struct kernel_memory_map {
    struct memory_map_entry {
        uintptr_t paddr;
        uint32_t pageNum;
        uint32_t memoryType;
    }* entries;
    uintptr_t entryCount;
};

#endif // BOOT_PARAMS_MEMORY_MAP_H
