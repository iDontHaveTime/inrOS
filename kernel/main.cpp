#include <Kernel.h>
#include <acpi/ACPI.h>
#include <kgraphics/KGraphics.h>
#include <kgraphics/KText.h>
#include <memory/Mem.h>
#include <std/utils.h>
#include <x86/MSR.h>
#include <x86/PTBuilder.h>

#ifndef NDEBUG
#define dbg_expr(x) (x)
#define dbg_print(x) (kout() << x)
#define dbg_println(x) (kout() << x << '\n')
#else
#define dbg_expr(x) ((void)0)
#define dbg_stdout_init() ((void)0)
#define dbg_print(x) ((void)0)
#define dbg_println(x) ((void)0)
#endif

acpi::XSDT* xsdt;

[[noreturn]] void kernel_main() {
    global_graphics.clear_screen(0, 0, 0);
    dbg_println("Kernel started");

    if(!acpi::acpi_rsdp_addr) {
        kernel_panic("No ACPI found");
    }

    if(acpi::acpi_rsdp_addr->revision < 2) {
        kernel_panic("ACPI revision < 2.0 is not supported");
    }
    xsdt = (acpi::XSDT*)acpi::acpi_rsdp_addr->xsdt_addr.ptr();

    dbg_println("CPU Info:");
    dbg_println("  EFER: " << (const void*)x86::msr::EFER.read());

    dbg_println("ACPI status:");
    dbg_println("  Address: " << acpi::acpi_rsdp_addr);
    dbg_println("  Revision: " << (unsigned)acpi::acpi_rsdp_addr->revision);
    dbg_println("  XSDT address: " << xsdt);
    dbg_println("ACPI tables:");
    dbg_expr(util::for_each(
        xsdt->entries,
        xsdt->entries + ((xsdt->hdr.length - sizeof(xsdt->hdr)) / 8),
        [](paddr64_t addr) {
            acpi::SDTHdr* hdr = (acpi::SDTHdr*)addr.ptr();
            kout() << "  Table signature: ";
            kout().write(hdr->signature, 4) << '\n';
            kout() << "    Length: " << hdr->length << '\n';
            kout() << "    Virtual address: " << addr.ptr()
                   << ", Physical: " << (const void*)addr.paddr << '\n';
        }));

    for(;;);
}
