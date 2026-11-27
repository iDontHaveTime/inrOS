#ifndef INCLUDE_KERNEL_H
#define INCLUDE_KERNEL_H

#include <stdint.h>

[[noreturn]]
void kernel_main();

[[noreturn]]
void kernel_panic(const char* reason);

[[noreturn]]
void _kassert_impl(const char* file, const char* func, unsigned long line,
                   const char* expr, const char* msg);

#ifndef NDEBUG
#define kassert(expr, msg)                                                \
    do {                                                                  \
        if(!(expr)) [[unlikely]] {                                        \
            _kassert_impl(__FILE__, __PRETTY_FUNCTION__, __LINE__, #expr, \
                          msg);                                           \
        }                                                                 \
    } while(0)

#define kfunc_unimplemented() kassert(false, "Not yet implemented")
#else
#define kassert(expr, msg) ((void)0)
#define kfunc_unimplemented() ((void)0)
#endif

extern uintptr_t vaddr_ident_base;
extern uint64_t* page_table;
extern uintptr_t kheap_start;
extern uintptr_t kheap_end;

inline uintptr_t paddr_to_vaddr(uintptr_t paddr) {
    return paddr + vaddr_ident_base;
}

static uintptr_t vaddr_to_paddr(uintptr_t vaddr) {
    kassert(vaddr >= vaddr_ident_base && vaddr <= kheap_start,
            "This function expects a virtual address inside the higher half "
            "identity map");
    return vaddr - vaddr_ident_base;
}

inline void* paddr_to_vaddr(void* paddr) {
    return (void*)paddr_to_vaddr(uintptr_t(paddr));
}

inline void* vaddr_to_paddr(void* vaddr) {
    return (void*)vaddr_to_paddr(uintptr_t(vaddr));
}

/// @brief Represents a physical address, is auto translated to virtual.
template<typename Integer>
struct PhysicalAddress {
    Integer paddr;

    void* ptr() {
        return (void*)paddr_to_vaddr(uintptr_t(paddr));
    }

    const void* ptr() const {
        return (const void*)paddr_to_vaddr(uintptr_t(paddr));
    }
};

using paddr32_t = PhysicalAddress<uint32_t>;
using paddr64_t = PhysicalAddress<uint64_t>;

#endif // INCLUDE_KERNEL_H
