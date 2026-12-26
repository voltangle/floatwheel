ROOT := .
BUILD_DIR ?= build
PREFIX ?= arm-none-eabi-
CC := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
SIZE := $(PREFIX)size
PYTHON ?= python3

DEVICE := Library/Nationstech.N32L40x_Library.1.2.2/firmware
CMSIS := $(DEVICE)/CMSIS
PERIPH := $(DEVICE)/n32l40x_std_periph_driver
INCLUDES := \
	-I$(CMSIS)/core \
	-I$(CMSIS)/device \
	-I$(PERIPH)/inc \
	-ISource/App -ISource/Config -ISource/Drive \
	-ISource/DVC1124 -ISource/User -ISource/VESC

ARCH_FLAGS := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
COMMON_FLAGS := $(ARCH_FLAGS) -std=c99 -ffunction-sections -fdata-sections \
	-funsigned-char -fshort-enums -Wall -Wextra -Wno-unused-parameter \
	-DN32L40X -DUSE_STDPERIPH_DRIVER $(INCLUDES)
CFLAGS ?= -Os -g3
LDFLAGS := $(ARCH_FLAGS) -nostartfiles --specs=nano.specs --specs=nosys.specs \
	-Wl,--gc-sections -Wl,--build-id=none

STARTUP := $(CMSIS)/device/startup/startup_n32l40x_gcc.s
HEADERS := $(shell find Source $(CMSIS) $(PERIPH)/inc -type f -name '*.h')
LIB := $(addprefix $(PERIPH)/src/,misc.c n32l40x_can.c n32l40x_gpio.c \
	n32l40x_i2c.c n32l40x_iwdg.c n32l40x_pwr.c n32l40x_rcc.c \
	n32l40x_tim.c n32l40x_flash.c n32l40x_dbg.c n32l40x_exti.c \
	n32l40x_wwdg.c)
COMMON_SRC := $(LIB) $(CMSIS)/device/system_n32l40x.c \
	Source/Config/confparser.c Source/Config/conf_general.c \
	Source/App/flag.c Source/Drive/led.c Source/Drive/flash.c \
	Source/App/coulomb_counter.c \
	Source/VESC/buffer.c Source/VESC/crc.c
APP_SRC := $(COMMON_SRC) Source/App/cell_resistance.c \
	Source/User/main.c Source/User/n32l40x_it.c \
	Source/User/gcc_init.c \
	Source/App/led_app.c Source/App/vesc_can.c \
	Source/App/vesc_can_app.c Source/App/key_app.c Source/App/power_app.c \
	Source/App/BMS_Protection.c Source/DVC1124/DVC11XX.c \
	Source/DVC1124/DVC1124_init.c Source/DVC1124/DVC1124_app.c \
	Source/DVC1124/Voltage.c Source/DVC1124/Sleep.c \
	Source/DVC1124/Temperature.c Source/DVC1124/Current.c \
	Source/DVC1124/BalanceDemo.c Source/DVC1124/CellBalance.c \
	Source/Drive/User_Delay_Config.c Source/Drive/time6.c \
	Source/Drive/ldo.c Source/Drive/mos.c Source/Drive/charger.c \
	Source/Drive/can.c Source/Drive/key.c Source/Drive/i2c.c \
	Source/Drive/ppm.c Source/Drive/pwr.c Source/Drive/gp2.c \
	Source/Drive/iwdg.c Source/Drive/wwdg.c
BOOT_SRC := $(COMMON_SRC) Source/User/bootloader.c Source/User/gcc_init.c

APP_DIR := $(BUILD_DIR)/adv2
BOOT_DIR := $(BUILD_DIR)/bootloader
APP_ELF := $(APP_DIR)/bms_adv2.elf
BOOT_ELF := $(BOOT_DIR)/bms_bootloader.elf
CONFIG_BIN := $(BUILD_DIR)/config/bms_config.bin
CONFIG_OBJ := $(BUILD_DIR)/config/bms_config.o

.PHONY: all app bootloader clean
all: app bootloader

app: $(APP_DIR)/bms_adv2.bin $(APP_DIR)/bms_adv2.hex
bootloader: $(BOOT_DIR)/bms_bootloader.bin $(BOOT_DIR)/bms_bootloader.hex

$(APP_DIR) $(BOOT_DIR):
	mkdir -p $@

$(CONFIG_BIN): Source/Config/settings.xml tools/embed_config.py
	mkdir -p $(dir $@)
	$(PYTHON) tools/embed_config.py $< $@

$(CONFIG_OBJ): $(CONFIG_BIN)
	cd $(dir $<) && $(OBJCOPY) -I binary -O elf32-littlearm -B arm \
		--rename-section .data=.rodata,alloc,load,readonly,data,contents \
		bms_config.bin bms_config.o

$(APP_ELF): $(APP_SRC) $(HEADERS) $(STARTUP) $(CONFIG_OBJ) linker/adv2.ld | $(APP_DIR)
	$(CC) $(COMMON_FLAGS) $(CFLAGS) -DADV2 -DS50S \
		$(APP_SRC) $(CONFIG_OBJ) $(STARTUP) $(LDFLAGS) -Tlinker/adv2.ld \
		-Wl,-Map,$(APP_DIR)/bms_adv2.map -lm -o $@
	$(SIZE) $@

$(BOOT_ELF): $(BOOT_SRC) $(HEADERS) $(STARTUP) linker/bootloader.ld | $(BOOT_DIR)
	$(CC) $(COMMON_FLAGS) $(CFLAGS) -DBOOTLOADER \
		$(BOOT_SRC) $(STARTUP) $(LDFLAGS) -Tlinker/bootloader.ld \
		-Wl,-Map,$(BOOT_DIR)/bms_bootloader.map -lm -o $@
	$(SIZE) $@

$(APP_DIR)/bms_adv2.bin: $(APP_ELF)
	$(OBJCOPY) -O binary $< $@

$(APP_DIR)/bms_adv2.hex: $(APP_ELF)
	$(OBJCOPY) -O ihex $< $@

$(BOOT_DIR)/bms_bootloader.bin: $(BOOT_ELF)
	$(OBJCOPY) -O binary $< $@

$(BOOT_DIR)/bms_bootloader.hex: $(BOOT_ELF)
	$(OBJCOPY) -O ihex $< $@

clean:
	rm -rf $(BUILD_DIR)
