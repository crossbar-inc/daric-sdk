# Makefile for BIO micro-programs.
#
# The generated *_code.h headers are checked into git, so this Makefile only
# needs to run when a .S file changes. Pure assembly programs need nothing
# more than RISC-V binutils (as/ld/objcopy) - no gcc:
#   - macOS:  brew install riscv64-elf-binutils   (CROSS=riscv64-elf-)
#   - Ubuntu: apt install binutils-riscv64-unknown-elf
#
# Usage:
#   make CROSS=riscv64-elf-      # build all programs and generate C headers
#   make clean

CROSS   ?= riscv64-unknown-elf-
AS       = $(CROSS)as
LD       = $(CROSS)ld
OBJCOPY  = $(CROSS)objcopy
OBJDUMP  = $(CROSS)objdump

# RV32I only - no compressed instructions (BIO phantom-rs2 erratum)
ASFLAGS  = -march=rv32i -mabi=ilp32
LDFLAGS  = -m elf32lriscv -T bio_link.ld

# -----------------------------------------------------------------------
# Programs: add a new entry for each BIO program source file
# -----------------------------------------------------------------------
ASM_SRCS = bio_i2c.S

ASM_BINS = $(ASM_SRCS:.S=.bin)
ALL_HDRS = $(ASM_BINS:.bin=_code.h)

.PHONY: all clean disasm

all: $(ALL_HDRS)
	@echo ""
	@echo "BIO programs built. Generated headers:"
	@for h in $(ALL_HDRS); do echo "  $$h"; done

%.o: %.S
	$(AS) $(ASFLAGS) -o $@ $<

%.elf: %.o bio_link.ld
	$(LD) $(LDFLAGS) -o $@ $<

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@
	@SIZE=$$(wc -c < $@); \
	echo "  $@ : $$SIZE bytes ($$(( $$SIZE / 4 )) words, $$(( (4096 - $$SIZE) * 100 / 4096 ))% IMEM free)"
	python3 erratum_check.py $@

%_code.h: %.bin
	python3 bin2c.py --name $(subst .bin,_code,$<) $< $@

# Optional: dump disassembly for inspection
disasm: $(ASM_SRCS:.S=.dis)

%.dis: %.elf
	$(OBJDUMP) -d $< > $@

clean:
	rm -f *.o *.elf *.bin *_code.h *.dis *.map
