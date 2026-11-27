.POSIX:

# Tools.
CC ::= clang
CXX ::= $(CC)++

CFLAGS ::= -Wall -Wextra -ffreestanding -nostdlib -std=c11
CXXFLAGS ::= -Wall -Wextra -ffreestanding -nostdlib -std=c++20 -fno-exceptions -fno-rtti

BUILD_FOLDER ::= build

BOOT_ROOT ::= $(BUILD_FOLDER)/boot
BOOT_FOLDER ::= $(BOOT_ROOT)/EFI/BOOT
BOOT_TARGET ::= $(BOOT_FOLDER)/BOOTX64.EFI

BOOT_SOURCES ::= bootloader/efi.c

BOOT_CFLAGS ::= -target x86_64-pc-windows-msvc -fuse-ld=lld-link -mno-stack-arg-probe\
				-mgeneral-regs-only -Wl,-entry:_start,-subsystem:efi_application -isystem /usr/include/efi

KERNEL_TARGET ::= $(BOOT_ROOT)/inr-kernel
KERNEL_SOURCES ::= kernel/init.cpp kernel/main.cpp kernel/lib/std/string.cpp kernel/lib/memory/Mem.cpp kernel/lib/kgraphics/KText.cpp

KERNEL_CXXFLAGS ::= -target x86_64-unknown-none-elf -mno-red-zone -Wl,-T,kernel/kernel_script.ld -mcmodel=kernel -Ikernel/include

all: $(BOOT_TARGET) $(KERNEL_TARGET)

$(BOOT_TARGET): $(BOOT_FOLDER) $(BOOT_SOURCES)
	$(CC) $(CFLAGS) $(BOOT_CFLAGS) $(BOOT_SOURCES) -o $(BOOT_TARGET)

$(BOOT_FOLDER): $(BOOT_ROOT)
	mkdir -p $(BOOT_FOLDER)

$(BOOT_ROOT): $(BUILD_FOLDER)
	mkdir -p $(BOOT_ROOT)

$(BUILD_FOLDER):
	mkdir -p $(BUILD_FOLDER)

$(KERNEL_TARGET): $(BOOT_ROOT) $(KERNEL_SOURCES)
	$(CXX) $(CXXFLAGS) $(KERNEL_CXXFLAGS) $(KERNEL_SOURCES) -o $(KERNEL_TARGET)

clean:
	rm -rf $(BUILD_FOLDER)