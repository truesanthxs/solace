NASM ?= nasm
QEMU ?= qemu-system-i386
BUILD_DIR := build
BOOT_BIN := $(BUILD_DIR)/boot.bin
DISK_IMG := $(BUILD_DIR)/solace.img
ASM_SRC := boot/stage1/boot.asm

.PHONY: all run clean verify

all: $(DISK_IMG)

$(BUILD_DIR):
	@mkdir -p $@

$(BOOT_BIN): $(ASM_SRC) | $(BUILD_DIR)
	@command -v $(NASM) >/dev/null 2>&1 || { echo "Error: NASM ('$(NASM)') is required." >&2; exit 1; }
	@$(NASM) -f bin -o $@ $< || { echo "Error: failed to assemble $<." >&2; exit 1; }

$(DISK_IMG): $(BOOT_BIN)
	@cp $< $@
	@$(MAKE) --no-print-directory verify

verify: $(BOOT_BIN)
	@python3 -c 'import pathlib,sys; p=pathlib.Path("$(BOOT_BIN)"); b=p.read_bytes(); ok=len(b)==512 and b[510:512]==b"\x55\xaa"; signature=b[510:512].hex() if len(b)>=512 else "missing"; print("Verified %s: %d bytes, signature %s." % (p,len(b),signature)); sys.exit(0 if ok else 1)' || { echo "Error: boot sector must be 512 bytes with signature 55 AA at offsets 510-511." >&2; exit 1; }

run: all
	@command -v $(QEMU) >/dev/null 2>&1 || { echo "Error: QEMU ('$(QEMU)') is required to run Solace." >&2; exit 1; }
	$(QEMU) -drive format=raw,file=$(DISK_IMG),if=floppy -boot a

clean:
	rm -rf $(BUILD_DIR)
