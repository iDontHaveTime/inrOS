#ifndef MEMORY_MEM_H
#define MEMORY_MEM_H

#include <stddef.h>

#include "../../boot-params/memory-map.h"

/// @brief Allocates general purpose memory.
extern "C" void* malloc(size_t bytes);
/// @brief Deallocates memory allocated by malloc.
extern "C" void free(void* addr);

namespace mem {

void mm_init();

using ::free;
using ::malloc;

struct KernelMemoryMap {
    kernel_memory_map mmap_;
    size_t pageCount_;
    char* bitmap_;

    bool get_bit(size_t bit) const {
        size_t byte = bit / 8;
        unsigned bitI = bit % 8;
        return bitmap_[byte] & (1U << bitI);
    }

    void bit_on(size_t bit) {
        size_t byte = bit / 8;
        unsigned bitI = bit % 8;
        bitmap_[byte] |= 1U << bitI;
    }

    void bit_off(size_t bit) {
        size_t byte = bit / 8;
        unsigned bitI = bit % 8;
        bitmap_[byte] &= ~(1U << bitI);
    }

    void set_bit(size_t bit, bool b) {
        if(b) bit_on(bit);
        else bit_off(bit);
    }

    void fill_bits(size_t start, size_t n, bool b) {
        if(b)
            while(n--) bit_on(start++);
        else
            while(n--) bit_off(start++);
    }

    bool are_zero(size_t start, size_t n) {
        while(n--)
            if(get_bit(start++)) return false;
        return true;
    }

    bool are_one(size_t start, size_t n) {
        while(n--)
            if(!get_bit(start++)) return false;
        return true;
    }

    void init();
};

/// @brief Allocates a single physical page.
void* palloc_page();
/// @brief Allocates contiguous physical pages.
void* palloc_pages(size_t n);

/// @brief Frees a physical page.
void pfree_page(void* addr);
/// @brief Frees multiple physical pages.
void pfree_pages(void* addr, size_t n);

/// @brief Allocates one virtual page.
void* valloc_page();
/// @brief Allocates multiple contiguous virtually and physically pages.
void* valloc_pages(size_t n);

/// @brief Frees a virtual page.
void vfree_page(void* addr);
/// @brief Frees multiple virtual pages.
void vfree_pages(void* addr, size_t n);

/// @brief Allocates virtual pages that can change protections.
void* valloc(size_t pages);
/// @brief Frees pages allocated by valloc.
void* vfree(void* addr, size_t pages);

extern KernelMemoryMap memory_map;

} // namespace mem

#endif // MEMORY_MEM_H
