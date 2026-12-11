NASM ?= nasm
QEMU ?= qemu-system-i386
PYTHON ?= python3
HOST_CC ?= cc
CROSS_GCC ?= i686-elf-gcc
CROSS_LD ?= i686-elf-ld
CROSS_OBJCOPY ?= i686-elf-objcopy
CROSS_READELF ?= i686-elf-readelf

BUILD_DIR ?= build
EXCEPTION_TEST ?= none
VGA_TEST ?= none
KEYBOARD_TEST ?= none
MEMORY_TEST ?= none
SHELL_TEST ?= none
STAGE1_BIN := $(BUILD_DIR)/stage1.bin
STAGE2_BIN := $(BUILD_DIR)/stage2.bin
KERNEL_DIR := $(BUILD_DIR)/kernel
KERNEL_ENTRY_OBJ := $(KERNEL_DIR)/arch/i386/entry.o
KERNEL_INTERRUPTS_OBJ := $(KERNEL_DIR)/arch/i386/interrupts/interrupts.o
KERNEL_PAGING_OBJ := $(KERNEL_DIR)/arch/i386/memory/paging-asm.o
KERNEL_C_OBJS := $(KERNEL_DIR)/kernel.o $(KERNEL_DIR)/drivers/vga/vga.o \
	$(KERNEL_DIR)/arch/i386/io/io.o \
	$(KERNEL_DIR)/arch/i386/memory/paging.o \
	$(KERNEL_DIR)/drivers/serial/serial.o \
	$(KERNEL_DIR)/drivers/keyboard/keyboard.o \
	$(KERNEL_DIR)/mm/pmm.o $(KERNEL_DIR)/mm/vmm.o $(KERNEL_DIR)/mm/heap.o \
	$(KERNEL_DIR)/mm/memory_test.o \
	$(KERNEL_DIR)/shell/shell.o $(KERNEL_DIR)/shell/parser.o $(KERNEL_DIR)/shell/commands.o \
	$(KERNEL_DIR)/arch/i386/interrupts/idt.o \
	$(KERNEL_DIR)/arch/i386/interrupts/isr.o \
	$(KERNEL_DIR)/arch/i386/interrupts/pic.o \
	$(KERNEL_DIR)/arch/i386/interrupts/pit.o
KERNEL_OBJECTS := $(KERNEL_ENTRY_OBJ) $(KERNEL_INTERRUPTS_OBJ) $(KERNEL_PAGING_OBJ) $(KERNEL_C_OBJS)
KERNEL_ELF := $(KERNEL_DIR)/kernel.elf
KERNEL_BIN := $(KERNEL_DIR)/kernel.bin
DISK_IMG := $(BUILD_DIR)/solace.img
STAGE1_SRC := boot/stage1/boot.asm
STAGE2_SRC := boot/stage2/stage2.asm
IMAGE_TOOL := scripts/boot_image.py

# These values are passed to Stage 2, the linker script, and the image builder.
STAGE2_SECTORS := 2
KERNEL_START_LBA := 3
KERNEL_SECTORS := 32
KERNEL_LOAD_ADDRESS := 0x10000
KERNEL_MEMORY_LIMIT := 0x80000

KERNEL_CFLAGS := -m32 -std=gnu11 -Os -g -Wall -Wextra \
	-ffreestanding -fno-builtin -fno-stack-protector \
	-fno-pie -fno-pic -fno-unwind-tables \
	-fno-asynchronous-unwind-tables -nostdlib -MMD -MP \
	-Ikernel/include -Ikernel/drivers/vga -Ikernel/drivers/keyboard \
	-Ikernel/drivers/serial -Ikernel/arch/i386/io -Ikernel/arch/i386/interrupts \
	-Ikernel/arch/i386/memory -Ikernel/mm -Ikernel/shell

ifeq ($(EXCEPTION_TEST),ud2)
KERNEL_CFLAGS += -DSOLACE_TEST_EXCEPTION_UD2
else ifeq ($(EXCEPTION_TEST),gp)
KERNEL_CFLAGS += -DSOLACE_TEST_EXCEPTION_GP
else ifneq ($(EXCEPTION_TEST),none)
$(error EXCEPTION_TEST must be none, ud2, or gp)
endif

ifeq ($(VGA_TEST),1)
KERNEL_CFLAGS += -DSOLACE_VGA_TEST
else ifneq ($(VGA_TEST),none)
$(error VGA_TEST must be none or 1)
endif

ifeq ($(KEYBOARD_TEST),1)
KERNEL_CFLAGS += -DSOLACE_KEYBOARD_TEST
else ifneq ($(KEYBOARD_TEST),none)
$(error KEYBOARD_TEST must be none or 1)
endif

ifeq ($(MEMORY_TEST),1)
KERNEL_CFLAGS += -DSOLACE_MEMORY_TEST
else ifneq ($(MEMORY_TEST),none)
$(error MEMORY_TEST must be none or 1)
endif

ifeq ($(SHELL_TEST),1)
KERNEL_CFLAGS += -DSOLACE_SHELL_TEST
else ifneq ($(SHELL_TEST),none)
$(error SHELL_TEST must be none or 1)
endif

.PHONY: all bootloader kernel image run verify clean debug check-toolchain shell-parser-test shell-test \
	exception-test-no-error exception-test-error vga-test keyboard-test memory-test

all: image

bootloader: $(STAGE1_BIN) $(STAGE2_BIN)

kernel: $(KERNEL_ELF) $(KERNEL_BIN)

image: $(DISK_IMG)

$(BUILD_DIR):
	@mkdir -p $@

$(STAGE1_BIN): $(STAGE1_SRC) Makefile | $(BUILD_DIR)
	@command -v $(NASM) >/dev/null 2>&1 || { echo "Error: NASM ('$(NASM)') is required." >&2; exit 1; }
	@$(NASM) -f bin -D STAGE2_SECTORS=$(STAGE2_SECTORS) -o $@ $< || { echo "Error: failed to assemble Stage 1 ($<)." >&2; exit 1; }

$(STAGE2_BIN): $(STAGE2_SRC) Makefile | $(BUILD_DIR)
	@command -v $(NASM) >/dev/null 2>&1 || { echo "Error: NASM ('$(NASM)') is required." >&2; exit 1; }
	@$(NASM) -f bin \
		-D STAGE2_SECTORS=$(STAGE2_SECTORS) \
		-D KERNEL_START_LBA=$(KERNEL_START_LBA) \
		-D KERNEL_SECTORS=$(KERNEL_SECTORS) \
		-D KERNEL_LOAD_ADDRESS=$(KERNEL_LOAD_ADDRESS) \
		-o $@ $< || { echo "Error: failed to assemble Stage 2 ($<)." >&2; exit 1; }

check-toolchain:
	@missing=0; for tool in $(CROSS_GCC) $(CROSS_LD) $(CROSS_OBJCOPY) $(CROSS_READELF); do \
		if ! command -v "$$tool" >/dev/null 2>&1; then echo "Error: required i686-elf tool '$$tool' is missing." >&2; missing=1; fi; \
	done; if [ "$$missing" -ne 0 ]; then \
		echo "Install an i686-elf GCC/binutils cross-toolchain; Arch guidance is in README.md." >&2; exit 1; \
	fi

$(KERNEL_ENTRY_OBJ): kernel/arch/i386/entry.asm Makefile | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@command -v $(NASM) >/dev/null 2>&1 || { echo "Error: NASM ('$(NASM)') is required." >&2; exit 1; }
	@$(NASM) -f elf32 -g -F dwarf -o $@ $< || { echo "Error: failed to assemble the kernel entry point." >&2; exit 1; }

$(KERNEL_INTERRUPTS_OBJ): kernel/arch/i386/interrupts/interrupts.asm Makefile | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@command -v $(NASM) >/dev/null 2>&1 || { echo "Error: NASM ('$(NASM)') is required." >&2; exit 1; }
	@$(NASM) -f elf32 -g -F dwarf -o $@ $< || { echo "Error: failed to assemble the interrupt stubs." >&2; exit 1; }

$(KERNEL_PAGING_OBJ): kernel/arch/i386/memory/paging.asm Makefile | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@command -v $(NASM) >/dev/null 2>&1 || { echo "Error: NASM ('$(NASM)') is required." >&2; exit 1; }
	@$(NASM) -f elf32 -g -F dwarf -o $@ $< || { echo "Error: failed to assemble paging operations." >&2; exit 1; }

$(KERNEL_DIR)/%.o: kernel/%.c kernel/include/types.h kernel/drivers/vga/vga.h Makefile | check-toolchain
	@mkdir -p $(dir $@)
	@$(CROSS_GCC) $(KERNEL_CFLAGS) -c -o $@ $< || { echo "Error: cross-compilation failed for $<." >&2; exit 1; }

-include $(KERNEL_C_OBJS:.o=.d)

$(KERNEL_ELF): $(KERNEL_OBJECTS) kernel/linker.ld Makefile | check-toolchain
	@$(CROSS_LD) -m elf_i386 --build-id=none -z noexecstack \
		--defsym KERNEL_LOAD_ADDRESS=$(KERNEL_LOAD_ADDRESS) \
		-T kernel/linker.ld -o $@ $(KERNEL_OBJECTS) || { echo "Error: kernel ELF link failed." >&2; exit 1; }

$(KERNEL_BIN): $(KERNEL_ELF) | check-toolchain
	@$(CROSS_OBJCOPY) -O binary $< $@ || { echo "Error: failed to create the flat kernel binary." >&2; exit 1; }

$(DISK_IMG): $(STAGE1_BIN) $(STAGE2_BIN) $(KERNEL_BIN) $(IMAGE_TOOL) Makefile
	@$(PYTHON) $(IMAGE_TOOL) build \
		--stage1 $(STAGE1_BIN) --stage2 $(STAGE2_BIN) \
		--kernel $(KERNEL_BIN) --image $@ \
		--stage2-sectors $(STAGE2_SECTORS) \
		--kernel-start-lba $(KERNEL_START_LBA) \
		--kernel-sectors $(KERNEL_SECTORS) \
		--kernel-load-address $(KERNEL_LOAD_ADDRESS) \
		--kernel-memory-limit $(KERNEL_MEMORY_LIMIT)

verify: $(DISK_IMG) | check-toolchain
	@$(PYTHON) $(IMAGE_TOOL) verify \
		--stage1 $(STAGE1_BIN) --stage2 $(STAGE2_BIN) \
		--kernel $(KERNEL_BIN) --image $(DISK_IMG) \
		--stage2-sectors $(STAGE2_SECTORS) \
		--kernel-start-lba $(KERNEL_START_LBA) \
		--kernel-sectors $(KERNEL_SECTORS) \
		--kernel-load-address $(KERNEL_LOAD_ADDRESS) \
		--kernel-memory-limit $(KERNEL_MEMORY_LIMIT)
	@$(CROSS_READELF) -h $(KERNEL_ELF) | tee $(BUILD_DIR)/kernel-elf-header.txt
	@grep -Eq 'Class:[[:space:]]+ELF32' $(BUILD_DIR)/kernel-elf-header.txt || { echo "Error: kernel ELF is not ELF32." >&2; exit 1; }
	@grep -Eq 'Machine:[[:space:]]+Intel 80386' $(BUILD_DIR)/kernel-elf-header.txt || { echo "Error: kernel ELF target is not i386." >&2; exit 1; }
	@grep -Eiq "Entry point address:.*$(KERNEL_LOAD_ADDRESS)" $(BUILD_DIR)/kernel-elf-header.txt || { echo "Error: kernel ELF entry does not match the configured load address." >&2; exit 1; }

run: verify
	@command -v $(QEMU) >/dev/null 2>&1 || { echo "Error: QEMU ('$(QEMU)') is required to run Solace." >&2; exit 1; }
	$(QEMU) -drive format=raw,file=$(DISK_IMG),if=floppy -boot a -no-reboot

debug: verify
	@command -v $(QEMU) >/dev/null 2>&1 || { echo "Error: QEMU ('$(QEMU)') is required for debugging." >&2; exit 1; }
	$(QEMU) -drive format=raw,file=$(DISK_IMG),if=floppy -boot a -no-reboot -S -s -d int,cpu_reset -D $(BUILD_DIR)/qemu-debug.log

# These separate images deliberately stop in the fatal exception handler.
exception-test-no-error:
	$(MAKE) BUILD_DIR=build/exception-test-no-error EXCEPTION_TEST=ud2 verify

exception-test-error:
	$(MAKE) BUILD_DIR=build/exception-test-error EXCEPTION_TEST=gp verify

vga-test:
	$(MAKE) BUILD_DIR=build/vga-test VGA_TEST=1 verify

keyboard-test:
	$(MAKE) BUILD_DIR=build/keyboard-test KEYBOARD_TEST=1 verify

memory-test:
	$(MAKE) BUILD_DIR=build/memory-test MEMORY_TEST=1 verify

shell-test:
	$(MAKE) BUILD_DIR=build/shell-test SHELL_TEST=1 verify

shell-parser-test: kernel/shell/parser_test.c kernel/shell/parser.c kernel/shell/parser.h | $(BUILD_DIR)
	@$(HOST_CC) -std=c11 -Wall -Wextra -Werror -Ikernel/include -Ikernel/shell \
		kernel/shell/parser_test.c kernel/shell/parser.c -o $(BUILD_DIR)/shell-parser-test || { echo "Error: shell parser tests failed to compile." >&2; exit 1; }
	@$(BUILD_DIR)/shell-parser-test

clean:
	rm -rf $(BUILD_DIR)
