#ifndef BOOT_PARAMS_BOOT_PARAMS_H
#define BOOT_PARAMS_BOOT_PARAMS_H

#include <stdint.h>

#include "memory-map.h"

#ifndef __cplusplus
#define static_assert _Static_assert
#endif

#define BOOT_PARAMS_FB_VENDOR_UEFI_GOP 0x1

struct boot_params {
    void* identity_map_start;
    void* identity_map_end;
    void* kernel_addr_start;
    void* vaddr_cr3;
    void* acpi_address;
    struct kernel_memory_map memory_map;
    struct graphics_info {
        char* fb_addr;
        uint64_t fb_size;
        uint32_t width, height, ppsl;
        uint8_t fb_vendor, red_off, green_off, blue_off;
    } monitor_info;
} __attribute__((packed));

static_assert(sizeof(struct boot_params) <= 0x1000,
              "Boot params must be equals or less to page size");

#endif // BOOT_PARAMS_BOOT_PARAMS_H
