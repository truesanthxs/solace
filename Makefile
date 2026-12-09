NASM ?= nasm
QEMU ?= qemu-system-i386
PYTHON ?= python3
BUILD_DIR := build
STAGE1_BIN := $(BUILD_DIR)/stage1.bin
STAGE2_BIN := $(BUILD_DIR)/stage2.bin
DISK_IMG := $(BUILD_DIR)/solace.img
STAGE1_SRC := boot/stage1/boot.asm
STAGE2_SRC := boot/stage2/stage2.asm
IMAGE_TOOL := scripts/boot_image.py
STAGE2_SECTORS := 2

.PHONY: all run clean verify debug

all: $(DISK_IMG)

$(BUILD_DIR):
	@mkdir -p $@

$(STAGE1_BIN): $(STAGE1_SRC) Makefile | $(BUILD_DIR)
	@command -v $(NASM) >/dev/null 2>&1 || { echo "Error: NASM ('$(NASM)') is required." >&2; exit 1; }
	@$(NASM) -f bin -D STAGE2_SECTORS=$(STAGE2_SECTORS) -o $@ $< || { echo "Error: failed to assemble Stage 1 ($<)." >&2; exit 1; }

$(STAGE2_BIN): $(STAGE2_SRC) | $(BUILD_DIR)
	@command -v $(NASM) >/dev/null 2>&1 || { echo "Error: NASM ('$(NASM)') is required." >&2; exit 1; }
	@$(NASM) -f bin -o $@ $< || { echo "Error: failed to assemble Stage 2 ($<)." >&2; exit 1; }

$(DISK_IMG): $(STAGE1_BIN) $(STAGE2_BIN) $(IMAGE_TOOL) Makefile
	@$(PYTHON) $(IMAGE_TOOL) build --stage1 $(STAGE1_BIN) --stage2 $(STAGE2_BIN) --image $@ --stage2-sectors $(STAGE2_SECTORS)

verify: $(DISK_IMG)
	@$(PYTHON) $(IMAGE_TOOL) verify --stage1 $(STAGE1_BIN) --stage2 $(STAGE2_BIN) --image $(DISK_IMG) --stage2-sectors $(STAGE2_SECTORS)

run: verify
	@command -v $(QEMU) >/dev/null 2>&1 || { echo "Error: QEMU ('$(QEMU)') is required to run Solace." >&2; exit 1; }
	$(QEMU) -drive format=raw,file=$(DISK_IMG),if=floppy -boot a -no-reboot

debug: verify
	@command -v $(QEMU) >/dev/null 2>&1 || { echo "Error: QEMU ('$(QEMU)') is required for debugging." >&2; exit 1; }
	$(QEMU) -drive format=raw,file=$(DISK_IMG),if=floppy -boot a -no-reboot -S -s -d int,cpu_reset -D $(BUILD_DIR)/qemu-debug.log

clean:
	rm -rf $(BUILD_DIR)
