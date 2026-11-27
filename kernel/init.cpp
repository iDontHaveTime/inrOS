#include <Kernel.h>
#include <acpi/ACPI.h>
#include <kgraphics/KGraphics.h>
#include <kgraphics/KText.h>
#include <memory/Mem.h>
#include <std/raw_storage.h>
#include <std/utils.h>

#include "../boot-params/boot-params.h"
#include "../boot-params/memory-map.h"

inline void* operator new(size_t, void* p) noexcept {
    return p;
}

util::raw_storage<KText> global_kout;

KGraphics global_graphics;
KText& kout() {
    return *global_kout.as_ptr();
}

namespace acpi {
RSDP* acpi_rsdp_addr;
}

uintptr_t vaddr_ident_base;
uint64_t* page_table;
uintptr_t kheap_start;
uintptr_t kheap_end;

extern "C" [[noreturn]] void _start(boot_params* params) {
    vaddr_ident_base = (uintptr_t)params->identity_map_start;
    kheap_start = (uintptr_t)params->identity_map_end;
    kheap_end = (uintptr_t)params->kernel_addr_start;
    page_table = (uint64_t*)params->vaddr_cr3;
    mem::memory_map = mem::KernelMemoryMap(params->memory_map);

    if(params->monitor_info.fb_addr) {
        global_graphics = KGraphics(
            params->monitor_info.fb_addr, params->monitor_info.fb_size,
            params->monitor_info.width, params->monitor_info.height,
            params->monitor_info.ppsl, params->monitor_info.red_off,
            params->monitor_info.green_off, params->monitor_info.blue_off);
    }
    global_kout.init(global_graphics);
    mem::mm_init();

    acpi::acpi_rsdp_addr = (acpi::RSDP*)params->acpi_address;

    kernel_main();
}

static inline void panic_bluescreen() {
    if(global_graphics.has_graphics()) {
        global_graphics.clear_screen(0, 0, 255);
    }
}

[[noreturn, gnu::naked]]
static inline void panic_halt() {
    __asm__ volatile("cli\nhlt\n");
}

[[noreturn]]
void kernel_panic(const char* reason) {
    panic_bluescreen();
    KText panic_text(global_graphics);
    panic_text << reason;
    panic_halt();
}

[[noreturn]]
void _kassert_impl(const char* file, const char* func, unsigned long line,
                   const char* expr, const char* msg) {
    panic_bluescreen();
    KText assert_text(global_graphics);
    assert_text << "Kernel assert triggered!\n";
    assert_text << "File: " << file << '\n';
    assert_text << "Function: " << func << '\n';
    assert_text << "Line: " << line << '\n';
    assert_text << "Failed expression: " << expr << '\n';
    assert_text << "Explanation: " << msg;
    panic_halt();
}
