# GD32E230F8 firmware build (arm-none-eabi-gcc, no vendor library, no libc).
CROSS   ?= arm-none-eabi-
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size

BOARD   := board/gd32e23x
BUILD   := build
TARGET  := $(BUILD)/zy-m100-fw

SRCS    := src/app.c src/radar.c src/tuya.c src/filter.c src/settings.c src/track.c src/ui.c \
           $(BOARD)/board.c $(BOARD)/startup.c
OBJS    := $(SRCS:%.c=$(BUILD)/%.o)

ARCH    := -mcpu=cortex-m23 -mthumb -mfloat-abi=soft
CFLAGS  := $(ARCH) -std=gnu11 -Os -g3 -Wall -Wextra -Werror -Wno-override-init \
           -ffreestanding -ffunction-sections -fdata-sections -fno-common \
           -Isrc -I$(BOARD) -MMD -MP
LDFLAGS := $(ARCH) -nostdlib -T $(BOARD)/gd32e230f8.ld -Wl,--gc-sections \
           -Wl,-Map=$(TARGET).map -Wl,--print-memory-usage
LDLIBS  := -lgcc

.PHONY: all clean
all: $(TARGET).elf $(TARGET).hex $(TARGET).bin

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS) $(BOARD)/gd32e230f8.ld
	$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) -o $@
	$(SIZE) $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
