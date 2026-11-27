#include <efi.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include "../boot-params/boot-params.h"
#include "../boot-params/memory-map.h"

#undef __attribute__

// Just in case verify the platform.
#if !(defined(__x86_64__) && __SIZEOF_LONG__ == 4 && __SIZEOF_WCHAR_T__ == 2)
#error Platform is not correct
#endif

#define MAX_VAL_AB(a, b) (((a) > (b)) ? (a) : (b))

__attribute__((format(printf, 1, 2))) int printf(const char* s, ...);

void* memcpy(void* restrict dest, const void* restrict source, size_t n) {
    char* d = dest;
    const char* s = source;

    while(n--) {
        *d++ = *s++;
    }

    return dest;
}

int memcmp(const void* p1, const void* p2, size_t n) {
    const unsigned char* l = p1;
    const unsigned char* r = p2;

    while(n--) {
        if(*l != *r) {
            return *l - *r;
        }
        l++;
        r++;
    }
    return 0;
}

void* memset(void* a, int c, size_t n) {
    char* d = a;

    while(n--) {
        *d++ = (unsigned char)c;
    }

    return a;
}

static inline uint64_t rdmsr(uint32_t msr) {
    uint32_t lo;
    uint32_t hi;

    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));

    return ((uint64_t)hi << 32) | lo;
}

static inline void wrmsr(uint32_t msr, uint64_t value) {
    uint32_t lo = (uint32_t)value;
    uint32_t hi = (uint32_t)(value >> 32);

    __asm__ volatile("wrmsr" : : "c"(msr), "a"(lo), "d"(hi) : "memory");
}

EFI_HANDLE ImageHandle;
EFI_SYSTEM_TABLE* SystemTable;
EFI_FILE_HANDLE ImageVolume;

#define clearscreen() SystemTable->ConOut->ClearScreen(SystemTable->ConOut)
#define newline() \
    SystemTable->ConOut->OutputString(SystemTable->ConOut, L"\r\n")

#ifndef NDEBUG
#define dbg(x, ...)                                                          \
    do {                                                                     \
        SystemTable->ConOut->OutputString(SystemTable->ConOut, L"[DEBUG] "); \
        printf(x, ##__VA_ARGS__);                                            \
        newline();                                                           \
    } while(0)

static const char* dbg_guid_ct(const EFI_GUID* guid) {
    struct dbg_guid_check {
        EFI_GUID guid;
        const char* str;
    };

    static struct dbg_guid_check ct_guids[] = {
        {ACPI_20_TABLE_GUID, "ACPI_20_TABLE_GUID"},
        {ACPI_TABLE_GUID, "ACPI_TABLE_GUID"},
        {SAL_SYSTEM_TABLE_GUID, "SAL_SYSTEM_TABLE_GUID"},
        {SMBIOS_TABLE_GUID, "SMBIOS_TABLE_GUID"},
        {SMBIOS3_TABLE_GUID, "SMBIOS3_TABLE_GUID"},
        {MPS_TABLE_GUID, "MPS_TABLE_GUID"},
        {EFI_DTB_TABLE_GUID, "EFI_DTB_TABLE_GUID"},
    };

    for(size_t i = 0; i < sizeof(ct_guids) / sizeof(*ct_guids); i++) {
        if(memcmp(guid, &ct_guids[i].guid, sizeof(*guid)) == 0) {
            return ct_guids[i].str;
        }
    }

    return "Unknown";
}

void dbg_enumerate_ct() {
    dbg("Enumerating over %zu configuration table entries:",
        SystemTable->NumberOfTableEntries);
    for(size_t i = 0; i < SystemTable->NumberOfTableEntries; i++) {
        EFI_CONFIGURATION_TABLE* entry = SystemTable->ConfigurationTable + i;

        printf("  Entry %zu:\n    GUID: 0x%x%x%x%llx (Aka %s), Address: 0x%p\n",
               i, entry->VendorGuid.Data1, entry->VendorGuid.Data2,
               entry->VendorGuid.Data3,
               __builtin_bswap64(*(uint64_t*)entry->VendorGuid.Data4),
               dbg_guid_ct(&entry->VendorGuid), entry->VendorTable);
    }
}

#else
#define dbg(x, ...) ((void)0)
#define dbg_enumerate_ct() ((void)0)
#endif

void fclose(EFI_FILE_HANDLE file) {
    file->Close(file);
}

EFI_FILE_HANDLE fopenro(EFI_FILE_HANDLE volume, CHAR16* filename) {
    EFI_FILE_HANDLE f = NULL;
    volume->Open(volume, &f, filename, EFI_FILE_MODE_READ,
                 EFI_FILE_READ_ONLY | EFI_FILE_HIDDEN | EFI_FILE_SYSTEM);
    return f;
}

EFI_FILE_HANDLE fopenrorel(CHAR16* filename) {
    return fopenro(ImageVolume, filename);
}

void* malloc(size_t n) {
    void* ptr = NULL;
    SystemTable->BootServices->AllocatePool(EfiLoaderData, n, &ptr);
    return ptr;
}

void free(void* ptr) {
    SystemTable->BootServices->FreePool(ptr);
}

size_t strlen(const char* str) {
    size_t i = 0;
    while(str[i]) {
        i++;
    }
    return i;
}

#define STREAM_BUFSIZ 0x103

struct stream_buf {
    CHAR16 buffer[STREAM_BUFSIZ + 1];
    size_t index;
};

static inline void flush_stream_buf(struct stream_buf* sb) {
    sb->buffer[sb->index] = '\0';
    SystemTable->ConOut->OutputString(SystemTable->ConOut, sb->buffer);
    sb->index = 0;
}

static inline void append_stream_buf(struct stream_buf* sb, CHAR16 c) {
    if(sb->index == STREAM_BUFSIZ) {
        flush_stream_buf(sb);
    }
    sb->buffer[sb->index++] = c;
}

/// @brief Very simple printf.
///
/// Available formats are:
/// - %s
/// - %p
/// - %c
/// - %{hh/h/l/ll/j/z/t}{d/i/u/x/X}
__attribute__((format(printf, 1, 2))) int printf(const char* s, ...) {
    size_t slen = strlen(s);

    struct stream_buf sb;
    sb.index = 0;

    int fmt = 0;

    enum length_specifier {
        l_none,
        l_hh,
        l_h,
        l_l,
        l_ll,
        l_j,
        l_z,
        l_t,
    } lens = l_none;

    enum format_specifier {
        f_integer,
        f_unsigned,
        f_hex_small,
        f_hex_big,
    } fmt_spec;

    va_list ap;
    va_start(ap, s);

    for(size_t i = 0; i < slen; i++) {
        char c = s[i];

        if(fmt) {
            if(c == '%') {
                fmt = 0;
                append_stream_buf(&sb, L'%');
                continue;
            }
            else if(c == 'h') {
                if(lens == l_h) {
                    lens = l_hh;
                }
                else if(lens == l_none) {
                    lens = l_h;
                }
                else {
                    dbg("Invalid length specifier '%c'", c);
                    va_end(ap);
                    return -1;
                }
            }
            else if(c == 'l') {
                if(lens == l_l) {
                    lens = l_ll;
                }
                else if(lens == l_none) {
                    lens = l_l;
                }
                else {
                    dbg("Invalid length specifier '%c'", c);
                    va_end(ap);
                    return -1;
                }
            }
            else if(c == 'j') {
                if(lens == l_none) {
                    lens = l_j;
                }
                else {
                    dbg("Invalid length specifier '%c'", c);
                    va_end(ap);
                    return -1;
                }
            }
            else if(c == 'z') {
                if(lens == l_none) {
                    lens = l_z;
                }
                else {
                    dbg("Invalid length specifier '%c'", c);
                    va_end(ap);
                    return -1;
                }
            }
            else if(c == 't') {
                if(lens == l_none) {
                    lens = l_t;
                }
                else {
                    dbg("Invalid length specifier '%c'", c);
                    va_end(ap);
                    return -1;
                }
            }
            else {
                fmt = 0;
                switch(c) {
                    case 'd':
                    case 'i':
                        fmt_spec = f_integer;
                        break;
                    case 'u':
                        fmt_spec = f_unsigned;
                        break;
                    case 'x':
                        fmt_spec = f_hex_small;
                        break;
                    case 'X':
                        fmt_spec = f_hex_big;
                        break;
                    case 's': {
                        const char* v_str = va_arg(ap, const char*);
                        size_t v_len = strlen(v_str);
                        for(size_t j = 0; j < v_len; j++) {
                            CHAR16 v_c = 0;
                            v_c |= (unsigned char)v_str[j];
                            append_stream_buf(&sb, v_c);
                        }
                        continue;
                    }
                    case 'c': {
                        CHAR16 c16 = 0;
                        c16 |= (char)va_arg(ap, int);
                        append_stream_buf(&sb, c16);
                        continue;
                    }
                    case 'p':
                        fmt_spec = f_hex_small;
                        lens = l_t;
                        break;
                    default:
                        dbg("Invalid format specifier '%c'", c);
                        va_end(ap);
                        return -1;
                }

                uintmax_t val = 0;
                if(fmt_spec == f_integer) {
                    switch(lens) {
                        case l_none:
                            val = (intmax_t)va_arg(ap, int);
                            break;
                        case l_hh:
                            val = (intmax_t)(char)va_arg(ap, int);
                            break;
                        case l_h:
                            val = (intmax_t)(short)va_arg(ap, int);
                            break;
                        case l_l:
                            val = (intmax_t)va_arg(ap, long);
                            break;
                        case l_ll:
                            val = (intmax_t)va_arg(ap, long long);
                            break;
                        case l_j:
                            val = (intmax_t)va_arg(ap, intmax_t);
                            break;
                        case l_z:
                            val = (intmax_t)va_arg(
                                ap, ptrdiff_t /* Close enough */);
                            break;
                        case l_t:
                            val = (intmax_t)va_arg(ap, ptrdiff_t);
                            break;
                    }
                    if((intmax_t)val < 0) {
                        val = -((intmax_t)val);
                        append_stream_buf(&sb, L'-');
                    }
                }
                else {
                    switch(lens) {
                        case l_none:
                            val = va_arg(ap, unsigned);
                            break;
                        case l_hh:
                            val = (unsigned char)va_arg(ap, unsigned);
                            break;
                        case l_h:
                            val = (unsigned short)va_arg(ap, unsigned);
                            break;
                        case l_l:
                            val = va_arg(ap, unsigned long);
                            break;
                        case l_ll:
                            val = va_arg(ap, unsigned long long);
                            break;
                        case l_j:
                            val = va_arg(ap, uintmax_t);
                            break;
                        case l_z:
                            val = va_arg(ap, size_t);
                            break;
                        case l_t:
                            val = va_arg(ap, uintptr_t);
                            break;
                    }
                }

                if(!val) {
                    append_stream_buf(&sb, L'0');
                    continue;
                }

                static CHAR16* digits_uppercase = L"0123456789ABCDEF";
                static CHAR16* digits_lowercase = L"0123456789abcdef";

                CHAR16* digits = digits_lowercase;

                switch(fmt_spec) {
                    case f_integer:
                    case f_unsigned: {
                        CHAR16 buffer[32];
                        size_t bufIdx = 0;

                        while(val) {
                            buffer[bufIdx++] = digits[val % 10];
                            val /= 10;
                        }

                        while(bufIdx--) {
                            append_stream_buf(&sb, buffer[bufIdx]);
                        }
                    } break;
                    case f_hex_big:
                        digits = digits_uppercase;
                    case f_hex_small: {
                        unsigned i = 0;
                        for(; i < sizeof(uintmax_t) * 2; i++) {
                            if(val &
                               ((uintmax_t)0xF
                                << ((sizeof(uintmax_t) * 8 - 4) - i * 4))) {
                                break;
                            }
                        }
                        for(; i < sizeof(uintmax_t) * 2; i++) {
                            append_stream_buf(
                                &sb,
                                digits[(val >>
                                        ((sizeof(uintmax_t) * 8 - 4) - i * 4)) &
                                       0xF]);
                        }
                    } break;
                    default:
                        __builtin_unreachable();
                }
            }
        }
        else if(c == '\n') {
            append_stream_buf(&sb, L'\r');
            append_stream_buf(&sb, L'\n');
        }
        else if(c == '%') {
            fmt = 1;
            lens = l_none;
        }
        else {
            CHAR16 c16 = 0;
            c16 |= (unsigned char)c;
            append_stream_buf(&sb, c16);
        }
    }

    va_end(ap);
    flush_stream_buf(&sb);

    return 0;
}

struct efi_gop_info {
    char* framebuffer;
    size_t fbSize;
    uint32_t width, height, ppsl;
    EFI_GRAPHICS_PIXEL_FORMAT fmt;
} global_gop_info;

static inline uint32_t get_pixel(uint8_t r, uint8_t g, uint8_t b,
                                 EFI_GRAPHICS_PIXEL_FORMAT format) {
    switch(format) {
        case PixelRedGreenBlueReserved8BitPerColor:
            return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16);
            break;
        case PixelBlueGreenRedReserved8BitPerColor:
            return (uint32_t)b | ((uint32_t)g << 8) | ((uint32_t)r << 16);
            break;
        default:
            return 0;
    }
}

void fill_pixels(unsigned x, unsigned y, unsigned w, unsigned h, uint8_t r,
                 uint8_t g, uint8_t b) {
    uint32_t p = get_pixel(r, g, b, global_gop_info.fmt);
    for(unsigned i = 0; i < w; i++) {
        for(unsigned j = 0; j < h; j++) {
            *((uint32_t*)(global_gop_info.framebuffer +
                          4 * global_gop_info.ppsl * (y + j) + 4 * (x + i))) =
                p;
        }
    }
}

int init_globals(EFI_HANDLE _imgHandleArg, EFI_SYSTEM_TABLE* _sysTableArg) {
    ImageHandle = _imgHandleArg;
    SystemTable = _sysTableArg;
    clearscreen();

    dbg("Getting image volume");

    EFI_GUID lipGuid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_GUID fsGuid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;

    EFI_LOADED_IMAGE* loadedImage = NULL;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL* ioVol = NULL;

    SystemTable->BootServices->HandleProtocol(ImageHandle, &lipGuid,
                                              (void**)&loadedImage);
    SystemTable->BootServices->HandleProtocol(loadedImage->DeviceHandle,
                                              &fsGuid, (void**)&ioVol);
    ioVol->OpenVolume(ioVol, &ImageVolume);

    if(!ImageVolume) {
        dbg("No image volume found");
        return 1;
    }
    dbg("Got image volume, address 0x%p", ImageVolume);

    dbg("Getting graphics output protocol");
    EFI_GUID gopGuid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
    EFI_GRAPHICS_OUTPUT_PROTOCOL* gop;
    EFI_STATUS gopStatus =
        SystemTable->BootServices->LocateProtocol(&gopGuid, NULL, (void**)&gop);
    if(gopStatus != EFI_SUCCESS) {
        global_gop_info.framebuffer = NULL;
    }
    else {
        global_gop_info.framebuffer = (char*)gop->Mode->FrameBufferBase;
        global_gop_info.fbSize = gop->Mode->FrameBufferSize;
        global_gop_info.width = gop->Mode->Info->HorizontalResolution;
        global_gop_info.height = gop->Mode->Info->VerticalResolution;
        global_gop_info.ppsl = gop->Mode->Info->PixelsPerScanLine;
        global_gop_info.fmt = gop->Mode->Info->PixelFormat;
    }
    dbg("Got GOP info:\n  Framebuffer Address: %p",
        global_gop_info.framebuffer);

    return 0;
}

void deinit_globals(void) {
    fclose(ImageVolume);
}

uint64_t fsize(EFI_FILE_HANDLE file) {
    EFI_GUID finfoGuid = EFI_FILE_INFO_ID;
    uint64_t size = 0;

    EFI_STATUS status = file->GetInfo(file, &finfoGuid, &size, NULL);
    if(status != EFI_BUFFER_TOO_SMALL) {
        dbg("Error getting file size");
        return -1;
    }

    EFI_FILE_INFO* buffer = malloc(size);
    if(!buffer) {
        dbg("Failed allocating file info");
        return -1;
    }

    status = file->GetInfo(file, &finfoGuid, &size, buffer);
    if(status != EFI_SUCCESS) {
        dbg("Failed getting info for file");
        free(buffer);
        return -1;
    }

    uint64_t fsize = buffer->FileSize;
    free(buffer);

    return fsize;
}

size_t fread(void* to, size_t size, size_t n, EFI_FILE_HANDLE file) {
    size_t bytesRead = size * n;
    file->Read(file, &bytesRead, to);
    return bytesRead / size;
}

void* get_acpi_address() {
    EFI_GUID acpi2_0g = ACPI_20_TABLE_GUID;
    EFI_GUID acpi1g = ACPI_TABLE_GUID;

    void* acpi1_addr = NULL;
    for(size_t i = 0; i < SystemTable->NumberOfTableEntries; i++) {
        EFI_GUID* g = &SystemTable->ConfigurationTable[i].VendorGuid;
        if(memcmp(g, &acpi2_0g, sizeof(*g)) == 0) {
            return SystemTable->ConfigurationTable[i].VendorTable;
        }
        else if(memcmp(g, &acpi1g, sizeof(*g)) == 0) {
            acpi1_addr = SystemTable->ConfigurationTable[i].VendorTable;
        }
    }

    return acpi1_addr;
}

CHAR16* kernel_name = L"inr-kernel";

struct efi_memory_map {
    UINTN memoryMapSize;
    EFI_MEMORY_DESCRIPTOR* memoryMap;
    UINTN mapKey;
    UINTN descriptorSize;
    uint32_t descriptorVersion;
};

enum elf_values {
    ei_class_32 = 1,
    ei_class_64 = 2,

    ei_data_le = 1,
    ei_data_be = 2,

    e_type_none = 0,
    e_type_rel = 1,
    e_type_exec = 2,
    e_type_dyn = 3,
    e_type_core = 4,

    e_machine_amd64 = 0x3E,

    p_type_load = 1,

    p_flags_x = 1,
    p_flags_w = 2,
    p_flags_r = 4,
};

struct __attribute__((packed)) elf64_hdr {
    struct __attribute__((packed)) elf64_ident {
        char ei_mag[4];
        uint8_t ei_class;
        uint8_t ei_data;
        uint8_t ei_version;
        uint8_t ei_osabi;
        uint8_t ei_abiversion;
        uint8_t ei_pad[7];
    } e_ident;
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
};

struct __attribute__((packed)) elf64_phdr {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
};

int obtain_memory_map(struct efi_memory_map* mmap) {
    mmap->memoryMapSize = 0;
    mmap->memoryMap = NULL;

    EFI_STATUS status = SystemTable->BootServices->GetMemoryMap(
        &mmap->memoryMapSize, mmap->memoryMap, &mmap->mapKey,
        &mmap->descriptorSize, &mmap->descriptorVersion);
    if(status != EFI_BUFFER_TOO_SMALL) {
        dbg("Memory map didn't return EFI_BUFFER_TOO_SMALL but rather %tx",
            status);
        return 1;
    }

    mmap->memoryMap = malloc(mmap->memoryMapSize + (mmap->descriptorSize * 2));
    if(!mmap->memoryMap) {
        dbg("Failed to allocate the memory map");
        return 1;
    }

    status = SystemTable->BootServices->GetMemoryMap(
        &mmap->memoryMapSize, mmap->memoryMap, &mmap->mapKey,
        &mmap->descriptorSize, &mmap->descriptorVersion);
    if(status != EFI_SUCCESS) {
        free(mmap->memoryMap);
        dbg("Failed to fetch the memory map");
        return 1;
    }

    return 0;
}

int exit_bs(struct efi_memory_map* mmap) {
    EFI_STATUS s =
        SystemTable->BootServices->ExitBootServices(ImageHandle, mmap->mapKey);
    return s == EFI_SUCCESS ? 0 : 1;
}

int verify_elf64(const char* elf) {
    const struct elf64_hdr* hdr = (const struct elf64_hdr*)elf;
    const struct elf64_ident* ident = &hdr->e_ident;

    if(memcmp(ident,
              "\x7F"
              "ELF",
              4) != 0) {
        dbg("ELF magic did not match, instead got 0x%x 0x%x 0x%x 0x%x",
            ident->ei_mag[0], ident->ei_mag[1], ident->ei_mag[2],
            ident->ei_mag[3]);
        return 1;
    }

    if(ident->ei_class != ei_class_64) {
        dbg("ELF is not 64-bit");
        return 1;
    }

    if(ident->ei_data != ei_data_le) {
        dbg("ELF is not little endian");
        return 1;
    }

    if(hdr->e_type != e_type_exec) {
        dbg("ELF is not of executable type");
        return 1;
    }

    if(hdr->e_machine != e_machine_amd64) {
        dbg("ELF is not x86-64");
        return 1;
    }

    if(!hdr->e_entry) {
        dbg("ELF has no entry point");
        return 1;
    }

    if(hdr->e_ehsize != sizeof(*hdr)) {
        dbg("ELF header size is not 64 bytes");
        return 1;
    }

    uint64_t minAddr2gb = 0xFFFFFFFF80000000;
    const struct elf64_phdr* phdr =
        (const struct elf64_phdr*)(elf + hdr->e_phoff);

    if(hdr->e_entry < minAddr2gb) {
        dbg("ELF's entry point is outside the -2GB range");
        return 1;
    }

    for(size_t i = 0; i < hdr->e_phnum; i++) {
        if(phdr[i].p_type == p_type_load) {
            if(phdr[i].p_vaddr < minAddr2gb) {
                dbg("ELF's program header's virtual address is outside -2GB "
                    "range");
                return 1;
            }
        }
    }

    return 0;
}

__attribute__((noreturn, naked)) void halt() {
    __asm__ volatile(
        "cli\n"
        ".Lhlt_triggered:\n"
        "hlt\n"
        "jmp .Lhlt_triggered\n");
}

__attribute__((noreturn)) void die_prebs_exit(const char* reason) {
    printf("Bootloader panic: %s\n", reason);
    halt();
}

__attribute__((noreturn)) void die_afterbs_exit() {
    if(global_gop_info.framebuffer) {
        fill_pixels(0, 0, global_gop_info.width, global_gop_info.height, 0, 0,
                    255);
    }
    halt();
}

char* request_page(char** start, char* end) {
    if(*start == end) {
        die_afterbs_exit();
    }

    char* p = *start;
    *start += 0x1000;
    return p;
}

char* request_pages(char** start, char* end, unsigned n) {
    char* pg = request_page(start, end);
    while(--n) {
        request_page(start, end);
    }
    return pg;
}

__attribute__((aligned(0x1000), naked)) void jump_and_switch_cr3(void* cr3_addr,
                                                                 void* entry,
                                                                 void* stack,
                                                                 void* bp) {
    __asm__ volatile(
        "movq %rcx, %cr3\n"
        "movq %r8, %rsp\n"
        "movq %r9, %rdi\n"
        "jmp *%rdx\n");
}

EFI_STATUS _start(EFI_HANDLE _imgHandleArg, EFI_SYSTEM_TABLE* _sysTableArg) {
    if(init_globals(_imgHandleArg, _sysTableArg))
        die_prebs_exit("Couldn't initiate globals");
    dbg_enumerate_ct();

    void* acpi_addr = get_acpi_address();
    if(!acpi_addr) {
        die_prebs_exit("No ACPI address found");
    }
    dbg("ACPI Address: 0x%p", acpi_addr);

    EFI_FILE_HANDLE kernel = fopenrorel(kernel_name);
    if(!kernel) {
        die_prebs_exit("Kernel wasn't found");
    }
    dbg("Opened kernel file, address 0x%p", kernel);

    uint64_t kernelSize = fsize(kernel);
    if(kernelSize == (uint64_t)-1) {
        fclose(kernel);
        deinit_globals();
        die_prebs_exit("Failed to get kernel binary size");
    }
    else if(kernelSize < sizeof(struct elf64_hdr) + sizeof(struct elf64_phdr)) {
        fclose(kernel);
        deinit_globals();
        die_prebs_exit("ELF too small to be real");
    }
    dbg("Got kernel size: %zu", kernelSize);

    char* kernelBuffer = malloc(kernelSize);
    if(!kernelBuffer) {
        fclose(kernel);
        deinit_globals();
        die_prebs_exit("Failed to allocate a buffer for the kernel");
    }
    dbg("Allocated a buffer for the kernel, address 0x%p", kernelBuffer);

    if(fread(kernelBuffer, 1, kernelSize, kernel) != kernelSize) {
        free(kernelBuffer);
        fclose(kernel);
        deinit_globals();
        die_prebs_exit("Failed to read the kernel into memory");
    }
    dbg("Read the kernel binary into memory");

    if(verify_elf64(kernelBuffer)) {
        free(kernelBuffer);
        fclose(kernel);
        deinit_globals();
        die_prebs_exit("Kernel verification failed");
    }
    dbg("Kernel was verified");

    fclose(kernel);
    deinit_globals();

    struct efi_memory_map efi_mmap;
    if(obtain_memory_map(&efi_mmap)) {
        free(kernelBuffer);
        die_prebs_exit("Couldn't get the memory map");
    }

#define KSPACE_ADDR 0xFFFF800000000000
#define KERNEL_STACK_SIZE 4

#define PAGE_TABLE_MASK 0x1FF000
#define PAGE_TABLE_SHIFT 12
#define PAGE_DIRECTORY_MASK 0x3FE00000
#define PAGE_DIRECTORY_SHIFT 21
#define PAGE_DIRECTORY_PTR_MASK 0x7FC0000000
#define PAGE_DIRECTORY_PTR_SHIFT 30
#define PAGE_PML4_MASK 0xFF8000000000
#define PAGE_PML4_SHIFT 39

    size_t pageCount = 0;
    size_t efiMapCount = 0;
    for(const EFI_MEMORY_DESCRIPTOR* desc = efi_mmap.memoryMap;
        (const char*)desc !=
        ((const char*)efi_mmap.memoryMap + efi_mmap.memoryMapSize);
        desc = (EFI_MEMORY_DESCRIPTOR*)((const char*)desc +
                                        efi_mmap.descriptorSize)) {
        pageCount += desc->NumberOfPages;
        efiMapCount++;
    }

    if(pageCount >
       (512 * 512 *
        (((KSPACE_ADDR & PAGE_PML4_MASK) >> PAGE_PML4_SHIFT) - 1))) {
        free(kernelBuffer);
        free(efi_mmap.memoryMap);
        die_prebs_exit(
            "Available memory exceeds bootloader's supported memory range");
    }

    size_t pagesNeededInTotal = 1 + 1 + KERNEL_STACK_SIZE + 3 +
                                1; /* PML4s + PDPTs + 4 page stack + 3 to map
                                      the trampoline + boot params */

    size_t gibs = ((pageCount + ((512 * 512) - 1)) / (512 * 512));
    if(gibs > 512) {
        die_prebs_exit("This machine has above the supported amount of memory");
    }

    size_t pagesNeededForMMap =
        ((efiMapCount + 1 /* One more entry for kernel */) *
             sizeof(struct memory_map_entry) +
         4095) /
        4096;

    pagesNeededInTotal += pagesNeededForMMap;

    const struct elf64_phdr* phdrIt =
        (const struct elf64_phdr*)(kernelBuffer +
                                   ((const struct elf64_hdr*)kernelBuffer)
                                       ->e_phoff);
    size_t phdrLen = ((const struct elf64_hdr*)kernelBuffer)->e_phnum;

    uint8_t pageTableAlloc[512];
    memset(pageTableAlloc, 0, sizeof(pageTableAlloc));

    for(size_t i = 0; i < phdrLen; i++) {
        const struct elf64_phdr* phdr = phdrIt + i;
        if(phdr->p_type != p_type_load) continue;
        size_t pages =
            (MAX_VAL_AB(phdr->p_memsz, phdr->p_filesz) + 4095) / 4096;
        pagesNeededInTotal += pages;

        for(size_t i = 0; i < pages; i++) {
            uintptr_t vaddr = phdr->p_vaddr + (i * 4096);
            unsigned dirptrOff =
                (vaddr & PAGE_DIRECTORY_PTR_MASK) >> PAGE_DIRECTORY_PTR_SHIFT;
            unsigned dirOff =
                (vaddr & PAGE_DIRECTORY_MASK) >> PAGE_DIRECTORY_SHIFT;
            unsigned ptOff = (vaddr & PAGE_TABLE_MASK) >> PAGE_TABLE_SHIFT;

            if(!(pageTableAlloc[dirptrOff] & 1)) {
                pageTableAlloc[dirptrOff] |= 1;
                pagesNeededInTotal++;
            }

            if(!(pageTableAlloc[dirOff] & 2)) {
                pageTableAlloc[dirOff] |= 2;
                pagesNeededInTotal++;
            }

            if(!(pageTableAlloc[ptOff] & 4)) {
                pageTableAlloc[ptOff] |= 4;
                pagesNeededInTotal++;
            }
        }
    }

    char* allocatedPagesStart = NULL;

    for(const EFI_MEMORY_DESCRIPTOR* desc = efi_mmap.memoryMap;
        (const char*)desc !=
        ((const char*)efi_mmap.memoryMap + efi_mmap.memoryMapSize);
        desc = (EFI_MEMORY_DESCRIPTOR*)((const char*)desc +
                                        efi_mmap.descriptorSize)) {
        if(desc->Type == EfiConventionalMemory) {
            if(desc->NumberOfPages >= pagesNeededInTotal) {
                allocatedPagesStart = (char*)desc->PhysicalStart;
            }
        }
    }

    if(!allocatedPagesStart) {
        free(kernelBuffer);
        free(efi_mmap.memoryMap);
        die_prebs_exit("Couldn't allocate required amount of pages");
    }

    char* kernel_mmap_base = allocatedPagesStart;
    char* allocatedPagesEnd =
        allocatedPagesStart + (pagesNeededInTotal * 0x1000);

    if(exit_bs(&efi_mmap)) {
        free(kernelBuffer);
        free(efi_mmap.memoryMap);
        die_prebs_exit("Failed to exit boot services");
    }

#define EFER_REG 0xC0000080
    int nx_bit = 0;
    uint64_t v = rdmsr(EFER_REG);
    v |= 1 << 11;
    wrmsr(EFER_REG, v);
    nx_bit = 1;
#undef EFER_REG

    void (*trampoline_addr)(void*, void*, void*, void*) = jump_and_switch_cr3;

#define request_page() request_page(&allocatedPagesStart, allocatedPagesEnd)
#define request_pages(n) \
    request_pages(&allocatedPagesStart, allocatedPagesEnd, n)

    uint64_t* pml4 = (uint64_t*)request_page();
    uint64_t* gib_dirs = (uint64_t*)request_page();

    memset(pml4, 0, 0x1000);
    memset(gib_dirs, 0, 0x1000);
    pml4[(KSPACE_ADDR & PAGE_PML4_MASK) >> PAGE_PML4_SHIFT] =
        (uintptr_t)gib_dirs | 0b11;

    uintptr_t ident_map_end = 0;

    for(unsigned i = 0; i < gibs; i++) {
        uintptr_t addr = (uintptr_t)(1 << 30) * (uintptr_t)i;
        gib_dirs[i] = addr | 0b10000011;
        if(nx_bit) {
            gib_dirs[i] |= 1ULL << 63;
        }
        ident_map_end = addr + (uintptr_t)(1 << 30);
    }
    ident_map_end += KSPACE_ADDR;

    void* kernel_stack = request_pages(KERNEL_STACK_SIZE);
    struct memory_map_entry* mmap_entries =
        (struct memory_map_entry*)request_pages(pagesNeededForMMap);

    struct boot_params* bp = (struct boot_params*)request_page();
    bp->identity_map_start = (void*)KSPACE_ADDR;
    bp->identity_map_end = (void*)ident_map_end;
    bp->vaddr_cr3 = (char*)pml4 + KSPACE_ADDR;
    bp->acpi_address = (char*)acpi_addr + KSPACE_ADDR;
    bp->memory_map.entries =
        (struct memory_map_entry*)((char*)mmap_entries + KSPACE_ADDR);
    bp->memory_map.entryCount = 0;
    struct graphics_info* screen = &bp->monitor_info;
    screen->fb_addr = global_gop_info.framebuffer + KSPACE_ADDR;
    screen->fb_size = global_gop_info.fbSize;
    screen->width = global_gop_info.width;
    screen->height = global_gop_info.height;
    screen->ppsl = global_gop_info.ppsl;
    screen->fb_vendor = BOOT_PARAMS_FB_VENDOR_UEFI_GOP;
    if(global_gop_info.framebuffer) {
        switch(global_gop_info.fmt) {
            case PixelRedGreenBlueReserved8BitPerColor:
                screen->red_off = 0;
                screen->green_off = 8;
                screen->blue_off = 16;
                break;
            case PixelBlueGreenRedReserved8BitPerColor:
                screen->red_off = 16;
                screen->green_off = 8;
                screen->blue_off = 0;
                break;
            default:
                screen->fb_addr = NULL;
                break;
        }
    }

    for(const EFI_MEMORY_DESCRIPTOR* desc = efi_mmap.memoryMap;
        (const char*)desc !=
        ((const char*)efi_mmap.memoryMap + efi_mmap.memoryMapSize);
        desc = (EFI_MEMORY_DESCRIPTOR*)((const char*)desc +
                                        efi_mmap.descriptorSize)) {
        uintptr_t paddr = desc->PhysicalStart;
        uint32_t pc = desc->NumberOfPages;
        if(paddr == (uintptr_t)kernel_mmap_base) {
            mmap_entries->memoryType = MEMORY_TYPE_KERNEL;
            mmap_entries->paddr = paddr;
            mmap_entries->pageNum = pagesNeededInTotal;
            mmap_entries++;
            bp->memory_map.entryCount++;
            if(pc - pagesNeededInTotal == 0) {
                continue;
            }

            paddr += 0x1000 * pagesNeededInTotal;
            pc -= pagesNeededInTotal;
        }

        mmap_entries->paddr = paddr;
        mmap_entries->pageNum = pc;
        switch(desc->Type) {
            case EfiLoaderCode:
            case EfiLoaderData:
            case EfiBootServicesCode:
            case EfiBootServicesData:
            case EfiConventionalMemory:
                mmap_entries->memoryType = MEMORY_TYPE_USABLE;
                break;
            case EfiACPIReclaimMemory:
                mmap_entries->memoryType = MEMORY_TYPE_ACPI;
                break;
            default:
                mmap_entries->memoryType = MEMORY_TYPE_RESERVED;
                break;
        }
        mmap_entries++;
        bp->memory_map.entryCount++;
    }

    if(!(pml4[((uintptr_t)trampoline_addr & PAGE_PML4_MASK) >>
              PAGE_PML4_SHIFT] &
         1)) {
        uint64_t* pdpt = (uint64_t*)request_page();
        uint64_t* pd = (uint64_t*)request_page();
        uint64_t* pt = (uint64_t*)request_page();
        memset(pdpt, 0, 0x1000);
        memset(pd, 0, 0x1000);
        memset(pt, 0, 0x1000);
        pml4[((uintptr_t)trampoline_addr & PAGE_PML4_MASK) >> PAGE_PML4_SHIFT] =
            (uintptr_t)pdpt | 0b11;
        pdpt[((uintptr_t)trampoline_addr & PAGE_DIRECTORY_PTR_MASK) >>
             PAGE_DIRECTORY_PTR_SHIFT] = (uintptr_t)pd | 0b11;
        pd[((uintptr_t)trampoline_addr & PAGE_DIRECTORY_MASK) >>
           PAGE_DIRECTORY_SHIFT] = (uintptr_t)pt | 0b11;
        pt[((uintptr_t)trampoline_addr & PAGE_TABLE_MASK) >> PAGE_TABLE_SHIFT] =
            (uintptr_t)trampoline_addr | 0b1;
    }
    else {
        die_afterbs_exit();
    }

    uintptr_t kminaddr = -1;
    for(size_t i = 0; i < phdrLen; i++) {
        const struct elf64_phdr* phdr = phdrIt + i;
        if(phdr->p_type != p_type_load) continue;
        size_t pages =
            (MAX_VAL_AB(phdr->p_memsz, phdr->p_filesz) + 4095) / 4096;
        char* page = request_pages(pages);

        char* it = page;
        memcpy(it, kernelBuffer + phdr->p_offset, phdr->p_filesz);
        it += phdr->p_filesz;
        memset(it, 0, (page + (pages * 0x1000)) - it);

        if(phdr->p_vaddr < kminaddr) {
            kminaddr = phdr->p_vaddr;
        }

        for(size_t j = 0; j < pages; j++) {
            uintptr_t paddr = (uintptr_t)(page + (j * 0x1000));
            uintptr_t vaddr = phdr->p_vaddr + (j * 0x1000);

            uint64_t* pdpt = NULL;

            if(!(pml4[(vaddr & PAGE_PML4_MASK) >> PAGE_PML4_SHIFT] & 1)) {
                pdpt = (uint64_t*)request_page();
                memset(pdpt, 0, 0x1000);
                pml4[(vaddr & PAGE_PML4_MASK) >> PAGE_PML4_SHIFT] =
                    (uintptr_t)pdpt | 0b11;
            }
            else {
                pdpt = (uint64_t*)((pml4[(vaddr & PAGE_PML4_MASK) >>
                                         PAGE_PML4_SHIFT]) &
                                   ~0x8000000000000FFFULL);
            }

            uint64_t* pd = NULL;

            if(!(pdpt[(vaddr & PAGE_DIRECTORY_PTR_MASK) >>
                      PAGE_DIRECTORY_PTR_SHIFT] &
                 1)) {
                pd = (uint64_t*)request_page();
                memset(pd, 0, 0x1000);
                pdpt[(vaddr & PAGE_DIRECTORY_PTR_MASK) >>
                     PAGE_DIRECTORY_PTR_SHIFT] = (uintptr_t)pd | 0b11;
            }
            else {
                pd = (uint64_t*)((pdpt[(vaddr & PAGE_DIRECTORY_PTR_MASK) >>
                                       PAGE_DIRECTORY_PTR_SHIFT]) &
                                 ~0x8000000000000FFFULL);
            }

            uint64_t* pt = NULL;

            if(!(pd[(vaddr & PAGE_DIRECTORY_MASK) >> PAGE_DIRECTORY_SHIFT] &
                 1)) {
                pt = (uint64_t*)request_page();
                memset(pt, 0, 0x1000);
                pd[(vaddr & PAGE_DIRECTORY_MASK) >> PAGE_DIRECTORY_SHIFT] =
                    (uintptr_t)pt | 0b11;
            }
            else {
                pt = (uint64_t*)((pd[(vaddr & PAGE_DIRECTORY_MASK) >>
                                     PAGE_DIRECTORY_SHIFT]) &
                                 ~0x8000000000000FFFULL);
            }

            uint64_t* entry =
                pt + ((vaddr & PAGE_TABLE_MASK) >> PAGE_TABLE_SHIFT);

            *entry |= paddr | 1;

            if(phdr->p_flags & p_flags_w) {
                *entry |= 0b10;
            }
            if(nx_bit && !(phdr->p_flags & p_flags_x)) {
                *entry |= 1ULL << 63;
            }
        }
    }
    bp->kernel_addr_start = (void*)kminaddr;

    trampoline_addr(pml4,
                    (void*)((const struct elf64_hdr*)kernelBuffer)->e_entry,
                    (void*)((uintptr_t)kernel_stack + KSPACE_ADDR),
                    (void*)((uintptr_t)bp + KSPACE_ADDR));
    __builtin_unreachable();
}
