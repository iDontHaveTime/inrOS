#ifndef ACPI_ACPI_H
#define ACPI_ACPI_H

#include <Kernel.h>
#include <stdint.h>

namespace acpi {

struct RSDP {
    char signature[8];
    uint8_t checksum;
    char oemid[6];
    uint8_t revision;
    paddr32_t rsdt_addr;
    uint32_t length;
    paddr64_t xsdt_addr;
    uint8_t ext_checksum;
    uint8_t reserved[3];
} __attribute__((packed));

extern RSDP* acpi_rsdp_addr;

struct SDTHdr {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oemid[6];
    char oemtableid[8];
    uint32_t oemrevision;
    uint32_t creatorid;
    uint32_t creatorrevision;
} __attribute__((packed));

struct XSDT {
    SDTHdr hdr;
    paddr64_t entries[];
} __attribute__((packed));

} // namespace acpi

#endif // ACPI_ACPI_H
