# Wavetable Poly firmware for the Daisy Seed (STM32H750), built on libDaisy.
# Normally run from the folder above:  make seed   and   make seed-demo
#
#   make -C seed APP=module       the module: pots, CVs, MIDI in, encoder, button, display
#   make -C seed APP=breadboard   the module's program without pots and CVs (fixed
#                                 values instead), for a Seed with only MIDI in and
#                                 the display wired up
#   make -C seed APP=demo         a bare Seed with nothing attached, playing by itself
#
# Output: ../build/seed-$(APP)/wtp_$(APP).elf, .bin, .hex and .map.
#
# Needs the Arm GNU Toolchain (arm-none-eabi-g++). If it is not on PATH, pass
# its bin folder:  make ... GCC_PATH=/path/to/arm-gnu-toolchain/bin
# Needs libDaisy already built in ../third_party/libDaisy (build/libdaisy.a).

APP ?= module
ifeq ($(filter $(APP),module breadboard demo),)
$(error APP must be "module", "breadboard" or "demo", not "$(APP)")
endif

TARGET = wtp_$(APP)

LIBDAISY_DIR = ../third_party/libDaisy
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core

# Where the program lives on the Seed: the processor's internal flash, started
# directly at reset, with no bootloader. See ../README.md for why.
APP_TYPE = BOOT_NONE

# libDaisy's Makefile sets BUILD_DIR to "build"; ours go beside the desktop
# build, one folder per program (or wherever BUILD_DIR=... on the command
# line says).
ifneq ($(origin BUILD_DIR),command line)
override BUILD_DIR := ../build/seed-$(APP)
endif
$(shell mkdir -p $(dir $(BUILD_DIR)))

ifeq ($(filter clean,$(MAKECMDGOALS)),)
ifeq ($(wildcard $(LIBDAISY_DIR)/build/libdaisy.a),)
$(error libDaisy is not built. Run:  make -C $(LIBDAISY_DIR) GCC_PATH=<toolchain bin folder>)
endif
endif

# The hardware layer (this folder), compiled by libDaisy's rules. The
# breadboard program is the module's with the analog inputs switched off.
ifeq ($(APP),breadboard)
CPP_SOURCES = module_main.cpp engine.cpp
C_DEFS += -DWTP_NO_ANALOG_INPUTS
else
CPP_SOURCES = $(APP)_main.cpp engine.cpp
endif

# libDaisy's compiler and linker settings, its start-up code and link script.
include $(SYSTEM_FILES_DIR)/Makefile

# More warnings for our own files (libDaisy's rules give -Wall). libDaisy's
# header folders are named a second time as system folders, which keeps the
# extra warnings to our code: its headers are not ours to fix.
CPPFLAGS += -Wextra -Wshadow -Wdouble-promotion
CPPFLAGS += $(patsubst -I%,-isystem%,$(filter -I%,$(C_INCLUDES)))

# The engine (../core, *.cc). libDaisy's rules only know *.cpp, so it gets a
# rule of its own: the same compiler settings, so the two halves fit together,
# but with every libDaisy and STM32 header folder taken away. The engine
# cannot include a hardware header even by accident.
CORE_SOURCES := $(wildcard ../core/*.cc)
CORE_OBJECTS := $(patsubst ../core/%.cc,$(BUILD_DIR)/core_%.o,$(CORE_SOURCES))
CORE_CPPFLAGS = $(filter-out $(C_INCLUDES),$(CPPFLAGS)) -Wpedantic

$(BUILD_DIR)/core_%.o: ../core/%.cc Makefile | $(BUILD_DIR)
	$(CXX) -c $(CORE_CPPFLAGS) $(CPP_STANDARD) $< -o $@

OBJECTS += $(CORE_OBJECTS)
$(BUILD_DIR)/$(TARGET).elf: $(CORE_OBJECTS)
