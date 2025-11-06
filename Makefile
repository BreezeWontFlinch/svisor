PREFIX :=

CC      := $(PREFIX)gcc
LD      := $(PREFIX)ld
AS      := nasm
OBJCOPY := $(PREFIX)objcopy

CFLAGS   := -ggdb3 -std=gnu23 -mcmodel=kernel -fno-pie -nostdinc -I./include -mno-red-zone -ffreestanding -fno-stack-protector -mno-mmx -mno-sse -mno-avx -Og -MMD -MP
LDFLAGS  := -nostdlib -T linker.ld
ASFLAGS  := -f elf64

C_SRCS   := $(shell find src -name '*.c')
ASM_SRCS := $(shell find src -name '*.S')

C_OBJS   := $(patsubst src/%.c, out/%.o, $(C_SRCS))
ASM_OBJS := $(patsubst src/%.S, out/%.asm.o, $(ASM_SRCS))
OBJS     := $(C_OBJS) $(ASM_OBJS)

DEPS     := $(C_OBJS:.o=.d)

TARGET_ELF := out/product.elf
TARGET_BIN := out/product.bin

all: $(TARGET_BIN)

$(TARGET_BIN): $(TARGET_ELF)
	@$(OBJCOPY) -O binary $< $@

$(TARGET_ELF): $(OBJS)
	@$(LD) $(LDFLAGS) -o $@ $^

-include $(DEPS)

out/%.o: src/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

out/%.asm.o: src/%.S
	@mkdir -p $(dir $@)
	@$(AS) $(ASFLAGS) $< -o $@

clean:
	@echo "  CLEAN"
	@rm -rf out

.PHONY: all clean