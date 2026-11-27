#ifndef X86_PTBUILDER_H
#define X86_PTBUILDER_H

#include <Kernel.h>
#include <stdint.h>

namespace x86 {

namespace paging {
constexpr uint64_t pt_mask = 0x1FF000ULL;
constexpr unsigned pt_shift = 12;
constexpr uint64_t dir_mask = 0x3FE00000ULL;
constexpr unsigned dir_shift = 21;
constexpr uint64_t dir_ptr_mask = 0x7FC0000000ULL;
constexpr unsigned dir_ptr_shift = 30;
constexpr uint64_t pml4_mask = 0xFF8000000000ULL;
constexpr unsigned pml4_shift = 39;
constexpr uint64_t addr_mask = ((1ULL << 52) - 1) & ~0xFFFULL;
} // namespace paging

class Lvl4Paging {
    uint64_t* pml4_;

public:
    Lvl4Paging(uint64_t* pml) : pml4_(pml) {}

    bool is_present(uint64_t t) {
        return t & 1;
    }

    uint64_t* get_table_addr(uint64_t tb) {
        return (uint64_t*)(tb & paging::addr_mask);
    }

    uintptr_t get_phys_addr(uintptr_t vaddr) {
        uint64_t pml = pml4_[(vaddr & paging::pml4_mask) >> paging::pml4_shift];
        if(!is_present(pml)) return 0;

        uint64_t dir_ptr = ((uint64_t*)paddr_to_vaddr(get_table_addr(
            pml)))[(vaddr & paging::dir_ptr_mask) >> paging::dir_ptr_shift];
        if(!is_present(dir_ptr)) return 0;

        if(dir_ptr & (1 << 7)) {
            uintptr_t a = dir_ptr & paging::addr_mask;
            return a + (vaddr & ((4096 * 512 * 512) - 1));
        }

        uint64_t dir = ((uint64_t*)paddr_to_vaddr(get_table_addr(
            dir_ptr)))[(vaddr & paging::dir_mask) >> paging::dir_shift];
        if(!is_present(dir)) return 0;

        if(dir & (1 << 7)) {
            uintptr_t a = dir & paging::addr_mask;
            return a + (vaddr & ((4096 * 512) - 1));
        }

        uint64_t pt = ((uint64_t*)paddr_to_vaddr(get_table_addr(
            dir)))[(vaddr & paging::pt_mask) >> paging::pt_shift];
        if(!is_present(pt)) return 0;

        return (pt & paging::addr_mask) + (vaddr & 0xFFF);
    }
};

} // namespace x86

#endif // X86_PTBUILDER_H
