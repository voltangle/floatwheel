ROOT := $(abspath .)
BUILD_DIR ?= build-gcc/$(TARGET)
TARGET ?= ADV2
CC = arm-none-eabi-gcc
OBJCOPY ?= arm-none-eabi-objcopy
SIZE ?= arm-none-eabi-size

LIB := Library/HK32F030Mxx_Library_V1.1.6/HK32F030M
CMSIS_CORE := $(LIB)/CMSIS/CM0/Core
CMSIS_DEVICE := $(LIB)/CMSIS/HK32F030M
PERIPH := $(LIB)/HK32F030M_Lib

APP_SOURCES := \
	Code/User/main.c \
	Code/User/hk32f030m_it.c \
	$(CMSIS_DEVICE)/Source/system_hk32f030m.c \
	Code/App/ws2812.c Code/App/crc.c Code/App/vesc_uasrt.c \
	Code/App/test.c Code/App/task.c Code/App/flag_bit.c \
	Code/Drive/led.c Code/Drive/time.c Code/Drive/spi.c \
	Code/Drive/power.c Code/Drive/led_pwm.c Code/Drive/key.c \
	Code/Drive/buzzer.c Code/Drive/usart.c Code/Drive/adc.c \
	Code/Drive/io_ws2812.c Code/Drive/eeprom.c Code/Drive/iwdg.c

LIB_SOURCES := \
	$(PERIPH)/src/hk32f030m_adc.c $(PERIPH)/src/hk32f030m_gpio.c \
	$(PERIPH)/src/hk32f030m_iwdg.c $(PERIPH)/src/hk32f030m_misc.c \
	$(PERIPH)/src/hk32f030m_rcc.c $(PERIPH)/src/hk32f030m_spi.c \
	$(PERIPH)/src/hk32f030m_syscfg.c $(PERIPH)/src/hk32f030m_tim.c \
	$(PERIPH)/src/hk32f030m_usart.c $(PERIPH)/src/hk32f030m_flash.c

COMMON_DEFINES := HK32F030M HK32F030MF4P6

ifeq ($(TARGET),ADV2)
TARGET_DEFINES := ADV2 S50S IWDG_DEBUG BATTERY_STRING=20 FULL_VOLTAGE=83 CHARGING_VOLTAGE=3.0f VESC_SHUTDOWN_TIME=4000 FIRMWARE_ID_PREFIX='"ADV2"'
OUTPUT := adv2
else ifeq ($(TARGET),ADV-P42A)
TARGET_DEFINES := ADV P42A BATTERY_STRING=20 FULL_VOLTAGE=82 CHARGING_VOLTAGE=40 FIRMWARE_ID_PREFIX='"ADV"'
OUTPUT := adv_p42a
else ifeq ($(TARGET),ADV-DG40)
TARGET_DEFINES := ADV DG40 BATTERY_STRING=20 FULL_VOLTAGE=82 CHARGING_VOLTAGE=40 FIRMWARE_ID_PREFIX='"ADV"'
OUTPUT := adv_dg40
else ifeq ($(TARGET),GTV)
TARGET_DEFINES := GTV P42A BATTERY_STRING=18 FIRMWARE_ID_PREFIX='"GTV"'
OUTPUT := gtv
else ifeq ($(TARGET),PintV)
TARGET_DEFINES := PINTV VTC6 BATTERY_STRING=15 FIRMWARE_ID_PREFIX='"PintV"'
OUTPUT := pintv
else ifeq ($(TARGET),XRV)
TARGET_DEFINES := XRV VTC6 BATTERY_STRING=15 FIRMWARE_ID_PREFIX='"XRV"'
OUTPUT := xrv
else
$(error Unsupported TARGET '$(TARGET)'. Choose ADV2, ADV-P42A, ADV-DG40, GTV, PintV, or XRV)
endif

DEFINES := $(COMMON_DEFINES) $(TARGET_DEFINES)
INCLUDES := Code/App Code/Drive Code/User $(PERIPH)/inc $(CMSIS_CORE) $(CMSIS_DEVICE)/Include
CPPFLAGS += $(foreach d,$(DEFINES),-D$(d)) $(foreach i,$(INCLUDES),-I$(i))
CFLAGS ?= -std=c99 -Oz -g -Wall -Wextra
# WS2812 pulse timing is isolated in a fixed assembly routine in RAM.
LTO ?= -flto
CFLAGS += -mcpu=cortex-m0 -mthumb -mfloat-abi=soft -ffunction-sections \
	-fdata-sections -fno-common -funsigned-char -fshort-enums $(LTO)
LDFLAGS += -mcpu=cortex-m0 -mthumb -mfloat-abi=soft -nostartfiles \
	--specs=nano.specs \
	$(LTO) -Wl,--gc-sections -Wl,-Map,$(BUILD_DIR)/$(OUTPUT).map \
	-TProject/GCC/hk32f030mf4p6.ld
LDLIBS += -lm -lc -lnosys

SOURCES := Code/User/startup_hk32f030m_gcc.c $(APP_SOURCES) $(LIB_SOURCES)
OBJECTS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(SOURCES))
ELF := $(BUILD_DIR)/$(OUTPUT).elf
HEX := $(BUILD_DIR)/$(OUTPUT).hex
BIN := $(BUILD_DIR)/$(OUTPUT).bin

.PHONY: all clean help
all: $(ELF) $(HEX) $(BIN)

help:
	@echo "GCC build targets: ADV2 (default), ADV-P42A, ADV-DG40, GTV, PintV, XRV"
	@echo "Usage: make -C LCM TARGET=ADV2"

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(ELF): $(OBJECTS) Project/GCC/hk32f030mf4p6.ld
	$(CC) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@
	$(SIZE) $@

$(HEX): $(ELF)
	$(OBJCOPY) -O ihex $< $@

$(BIN): $(ELF)
	$(OBJCOPY) -O binary $< $@

clean:
	rm -rf $(BUILD_DIR)
