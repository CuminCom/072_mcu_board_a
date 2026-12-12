# Keep application sources and custom targets out of CubeMX's generated Makefile.
.DEFAULT_GOAL := all
include Makefile

HOST_CC ?= gcc
OPENOCD ?= E:/Tools/xpack-openocd-0.12.0-7/bin/openocd.exe
OPENOCD_SCRIPTS ?= E:/Tools/xpack-openocd-0.12.0-7/openocd/scripts

APP_OBJECTS := $(addprefix $(BUILD_DIR)/,board_a.o board_link.o board_hw.o board_data.o board_input.o board_led.o oled_status.o)
OBJECTS += $(APP_OBJECTS)
C_INCLUDES += -IApp
vpath %.c App
$(BUILD_DIR)/$(TARGET).elf: $(APP_OBJECTS)
$(APP_OBJECTS): GNUmakefile

.PHONY: test flash flash-stlink
test: $(BUILD_DIR)/board_a_test.exe
	./$(BUILD_DIR)/board_a_test.exe

$(BUILD_DIR)/board_a_test.exe: Tests/board_a_test.c App/board_a.c App/board_link.c App/board_data.c App/board_a.h App/board_link.h App/board_data.h GNUmakefile | $(BUILD_DIR)
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror -IApp $(filter %.c,$^) -o $@

flash: $(BUILD_DIR)/$(TARGET).elf
	"$(OPENOCD)" -s "$(OPENOCD_SCRIPTS)" -f interface/cmsis-dap.cfg -c "transport select swd" -f target/stm32f1x.cfg -c "adapter speed 1000" -c "program $< verify reset exit"

flash-stlink: $(BUILD_DIR)/$(TARGET).elf
	"$(OPENOCD)" -s "$(OPENOCD_SCRIPTS)" -f interface/stlink.cfg -c "transport select dapdirect_swd" -f target/stm32f1x.cfg -c "adapter speed 1000" -c "program $< verify reset exit"
