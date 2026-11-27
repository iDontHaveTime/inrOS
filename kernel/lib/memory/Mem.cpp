#include <Kernel.h>
#include <kgraphics/KText.h>
#include <memory/Mem.h>
#include <std/string.h>
#include <std/utils.h>

namespace mem {

KernelMemoryMap memory_map;

void KernelMemoryMap::init() {
    pageCount_ = 0;
    bitmap_ = nullptr;
    size_t pc = 0;

    for(size_t i = 0; i < mmap_.entryCount; i++) {
        const kernel_memory_map::memory_map_entry* e = mmap_.entries + i;
        pc += e->pageNum;
        if(e->memoryType == MEMORY_TYPE_USABLE) {
            pageCount_ += e->pageNum;
        }
    }

    size_t bitmapByteCount = (pc + 7) / 8;
    size_t bitmapPageCount = (bitmapByteCount + 4095) / 4096;

    for(size_t i = 0; i < mmap_.entryCount; i++) {
        kernel_memory_map::memory_map_entry* e = mmap_.entries + i;
        if(e->memoryType == MEMORY_TYPE_USABLE &&
           e->pageNum >= bitmapPageCount) {
            bitmap_ = (char*)paddr_to_vaddr(e->paddr);
            pageCount_ -= bitmapPageCount;

            e->paddr += bitmapPageCount * 0x1000;
            e->pageNum -= bitmapPageCount;
            break;
        }
    }

    if(!bitmap_) {
        kernel_panic("Couldn't allocate a bitmap for memory allocation");
    }

    memset(bitmap_, 0, bitmapByteCount);
}

void* palloc_page() {
    return palloc_pages(1);
}

void* palloc_pages(size_t n) {
    if(memory_map.pageCount_ < n) {
        return nullptr;
    }

    for(size_t i = 0; i < memory_map.mmap_.entryCount; i++) {
        const kernel_memory_map::memory_map_entry* e =
            memory_map.mmap_.entries + i;
        if(e->memoryType == MEMORY_TYPE_USABLE && e->pageNum >= n) {
            for(size_t j = 0; j < e->pageNum; j++) {
                if(e->pageNum - j < n) {
                    continue;
                }
                uintptr_t addr = e->paddr + (j * 0x1000);
                if(memory_map.are_zero(addr / 0x1000, n)) {
                    memory_map.fill_bits(addr / 0x1000, n, true);
                    memory_map.pageCount_ -= n;
                    return (void*)addr;
                }
            }
        }
    }

    return nullptr;
}

void pfree_page(void* addr) {
    pfree_pages(addr, 1);
}

void pfree_pages(void* addr, size_t n) {
    kassert(memory_map.are_one(uintptr_t(addr) / 0x1000, n),
            "Tried freeing unallocated pages");
    memory_map.fill_bits(uintptr_t(addr) / 0x1000, n, false);
    memory_map.pageCount_ += n;
}

void* valloc_page() {
    return valloc_pages(1);
}

void* valloc_pages(size_t n) {
    return paddr_to_vaddr(palloc_pages(n));
}

void vfree_page(void* addr) {
    vfree_pages(addr, 1);
}

void vfree_pages(void* addr, size_t n) {
    pfree_pages(vaddr_to_paddr(addr), n);
}

struct vmm_pages_t {
    vmm_pages_t* prev;
    vmm_pages_t* next;
    uintptr_t start;
    size_t pages;
};

static vmm_pages_t* vmm_head = nullptr;

void* valloc(size_t pages) {
    // TODO: Implement.
    kfunc_unimplemented();
    (void)pages;
}

void* vfree(void* addr, size_t pages) {
    // TODO: Implement.
    kfunc_unimplemented();
    (void)addr;
    (void)pages;
}

void mm_init() {
    mem::memory_map.init();
    vmm_head = (vmm_pages_t*)malloc(sizeof(*vmm_head));
    vmm_head->prev = vmm_head->next = nullptr;
    vmm_head->start = kheap_start;
    vmm_head->pages = (kheap_end - kheap_start) / 0x1000;
}

} // namespace mem

#define MIN_MALLOC_BLK_SIZE size_t(0x8000)
#define MALLOC_REASONABLE_ALLOC 32

struct alignas(max_align_t) malloc_block_t {
    malloc_block_t* prev;
    malloc_block_t* next;
    size_t size;
    size_t pad;
    __extension__ char data[];
};

struct alignas(max_align_t) malloc_metadata_t {
    malloc_metadata_t* prev;
    malloc_metadata_t* next;
    malloc_block_t* blk;
    size_t size : sizeof(size_t) * 8 - 1;
    size_t is_free : 1;
};

static malloc_block_t* ll_head;

static malloc_block_t* allocate_block(size_t size) {
    size_t pages = (size + sizeof(malloc_block_t) + 4095) / 0x1000;
    void* mem = mem::valloc_pages(pages);
    if(!mem) return nullptr;

    malloc_block_t* blk = (malloc_block_t*)mem;
    blk->prev = nullptr;
    blk->next = nullptr;
    blk->size = size + sizeof(malloc_block_t);

    return blk;
}

static void free_block(malloc_block_t* blk) {
    size_t pages = (blk->size + 4095) / 0x1000;
    if(blk == ll_head) {
        ll_head = blk->next;
        if(ll_head) ll_head->prev = nullptr;
    }
    else if(blk->prev) {
        blk->prev->next = blk->next;
    }

    if(blk->next) {
        blk->next->prev = blk->prev;
    }

    mem::vfree_pages(blk, pages);
}

static inline void maybe_split_block(malloc_metadata_t* from, size_t req) {
    if(from->size > req) {
        size_t diff = from->size - req;
        if(diff > sizeof(malloc_metadata_t) + MALLOC_REASONABLE_ALLOC +
                      alignof(malloc_metadata_t)) {
            size_t new_size =
                util::align_up(from->size - diff, alignof(malloc_metadata_t));
            malloc_metadata_t* mtd2 =
                (malloc_metadata_t*)((char*)from + new_size);
            mtd2->size = from->size - new_size;
            from->size = new_size;
            mtd2->prev = from;
            mtd2->next = from->next;
            if(from->next) {
                from->next->prev = mtd2;
            }
            from->next = mtd2;
            mtd2->blk = from->blk;
            mtd2->is_free = true;
        }
    }
}

static inline void put_as_list_head(malloc_block_t* blk) {
    if(ll_head) {
        ll_head->prev = blk;
        blk->next = ll_head;
    }
    ll_head = blk;
}

extern "C" void* malloc(size_t bytes) {
    if(!bytes) return nullptr;

    malloc_block_t* it = ll_head;
    while(it != nullptr) {
        malloc_metadata_t* mtdIt = (malloc_metadata_t*)it->data;
        while(mtdIt != nullptr) {
            if(mtdIt->is_free &&
               mtdIt->size >= bytes + sizeof(malloc_metadata_t)) {
                mtdIt->is_free = false;

                maybe_split_block(mtdIt, bytes + sizeof(malloc_metadata_t));
                return (void*)((char*)mtdIt + sizeof(malloc_metadata_t));
            }

            mtdIt = mtdIt->next;
        }
        it = it->next;
    }

    malloc_block_t* blk = allocate_block(
        util::max(MIN_MALLOC_BLK_SIZE, bytes + sizeof(malloc_metadata_t)));
    if(!blk) return nullptr;
    malloc_metadata_t* mtd = (malloc_metadata_t*)blk->data;
    mtd->prev = nullptr;
    mtd->next = nullptr;
    mtd->blk = blk;
    mtd->size = blk->size - sizeof(malloc_block_t);
    mtd->is_free = false;

    put_as_list_head(blk);
    maybe_split_block(mtd, bytes + sizeof(malloc_metadata_t));
    return (void*)((char*)mtd + sizeof(malloc_metadata_t));
}

extern "C" void free(void* addr) {
    if(!addr) return;
    malloc_metadata_t* mtd =
        (malloc_metadata_t*)((char*)addr - sizeof(malloc_metadata_t));
    kassert(mtd->is_free == false, "Trying to free an unallocated address");
    if(!mtd->prev && !mtd->next) {
        free_block(mtd->blk);
    }
    else {
        mtd->is_free = true;

        malloc_metadata_t* forwardIt = mtd->next;
        while(forwardIt != nullptr) {
            if(forwardIt->is_free) {
                mtd->next = forwardIt->next;
                if(forwardIt->next) {
                    forwardIt->next->prev = mtd;
                }
                mtd->size += forwardIt->size;
            }
            else break;

            forwardIt = forwardIt->next;
        }

        malloc_metadata_t* backIt = mtd->prev;
        while(backIt != nullptr) {
            if(backIt->is_free) {
                backIt->next = mtd->next;
                if(mtd->next) {
                    mtd->next->prev = backIt;
                }
                backIt->size += mtd->size;
                mtd = backIt;
            }
            else break;

            backIt = backIt->prev;
        }

        if(!mtd->prev && !mtd->next) {
            free_block(mtd->blk);
        }
    }
}
