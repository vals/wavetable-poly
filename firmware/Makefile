# Wavetable Poly firmware: the sound engine, its desktop harness, and the
# Daisy Seed programs.
#
# Desktop. Needs only a C++ compiler and make (tested with Apple clang 21,
# GNU Make 3.81):
#   make            build the desktop programs into build/
#   make test       build and run the unit tests
#   make demo       make demo/demo.mid, render it to demo/out/demo.wav + PNG frames
#   make bench      time the engine on this computer
#   make sanitize   run the unit tests under the address and undefined-behaviour sanitizers
#   make seed-demo-wav   render what the bare-Seed demo plays to demo/out/seed-demo.wav
#
# Daisy Seed. Needs the Arm GNU Toolchain and third_party/libDaisy, already
# built (see README.md). Not part of plain `make`:
#   make seed             the module's firmware       -> build/seed-module/wtp_module.bin
#   make seed-demo        demo for a bare Seed        -> build/seed-demo/wtp_demo.bin
#   make seed-breadboard  module without pots and CVs -> build/seed-breadboard/wtp_breadboard.bin
#
#   make clean      remove build/ and build-san/ (demo/out is kept)

ifeq ($(origin CXX),default)
CXX := clang++
endif

# macOS: use the SDK that belongs to the active toolchain. On the Mac this was
# written on, the default lookup lands on a newer Command Line Tools SDK
# (macOS 27) that Xcode's linker cannot read; asking xcrun for the "macosx"
# SDK gives the matching one. Set SDKROOT yourself to override.
ifeq ($(shell uname -s),Darwin)
ifndef SDKROOT
export SDKROOT := $(shell xcrun --sdk macosx --show-sdk-path 2>/dev/null)
endif
endif

BUILD ?= build
OPT ?= -O2
SAN ?=
WARN := -Wall -Wextra -Wpedantic -Wshadow

# The engine is built as C++14 without exceptions or run-time type
# information, the way an embedded toolchain is likely to build it, and with a
# warning for any float silently widened to double.
CORE_FLAGS := -std=c++14 $(OPT) $(WARN) -Wdouble-promotion -fno-exceptions -fno-rtti $(SAN) -MMD -MP
HOST_FLAGS := -std=c++17 $(OPT) $(WARN) $(SAN) -MMD -MP

CORE_SRC := $(wildcard core/*.cc)
CORE_OBJ := $(CORE_SRC:core/%.cc=$(BUILD)/core/%.o)

HARNESS_SRC := harness/wav_writer.cc harness/png_writer.cc harness/midi_file.cc \
               harness/control_script.cc
HARNESS_OBJ := $(HARNESS_SRC:harness/%.cc=$(BUILD)/harness/%.o)

TEST_SRC := $(wildcard tests/*.cc)
TEST_OBJ := $(TEST_SRC:tests/%.cc=$(BUILD)/tests/%.o)

PROGRAMS := $(BUILD)/wtp_render $(BUILD)/make_demo_midi $(BUILD)/wtp_tests $(BUILD)/wtp_bench \
            $(BUILD)/render_seed_demo

.PHONY: all test demo bench sanitize clean seed seed-demo seed-breadboard seed-demo-wav
all: $(PROGRAMS)

$(BUILD)/core/%.o: core/%.cc
	@mkdir -p $(dir $@)
	$(CXX) $(CORE_FLAGS) -c $< -o $@

$(BUILD)/harness/%.o: harness/%.cc
	@mkdir -p $(dir $@)
	$(CXX) $(HOST_FLAGS) -c $< -o $@

$(BUILD)/tests/%.o: tests/%.cc
	@mkdir -p $(dir $@)
	$(CXX) $(HOST_FLAGS) -c $< -o $@

$(BUILD)/bench/%.o: bench/%.cc
	@mkdir -p $(dir $@)
	$(CXX) $(HOST_FLAGS) -c $< -o $@

$(BUILD)/wtp_render: $(BUILD)/harness/render_main.o $(HARNESS_OBJ) $(CORE_OBJ)
	$(CXX) $(SAN) $^ -o $@

$(BUILD)/make_demo_midi: $(BUILD)/harness/make_demo_midi.o $(BUILD)/harness/midi_file.o
	$(CXX) $(SAN) $^ -o $@

$(BUILD)/wtp_tests: $(TEST_OBJ) $(HARNESS_OBJ) $(CORE_OBJ)
	$(CXX) $(SAN) $^ -o $@

$(BUILD)/wtp_bench: $(BUILD)/bench/bench_main.o $(CORE_OBJ)
	$(CXX) $(SAN) $^ -o $@

$(BUILD)/render_seed_demo: $(BUILD)/harness/seed_demo_main.o $(BUILD)/harness/wav_writer.o $(CORE_OBJ)
	$(CXX) $(SAN) $^ -o $@

test: $(BUILD)/wtp_tests
	$(BUILD)/wtp_tests

demo: $(BUILD)/wtp_render $(BUILD)/make_demo_midi
	$(BUILD)/make_demo_midi demo/demo.mid
	@mkdir -p demo/out
	$(BUILD)/wtp_render --midi demo/demo.mid --script demo/demo.script \
		--wav demo/out/demo.wav --frames-dir demo/out

bench: $(BUILD)/wtp_bench
	$(BUILD)/wtp_bench

sanitize:
	$(MAKE) BUILD=build-san OPT=-O1 SAN="-fsanitize=address,undefined -fno-omit-frame-pointer" build-san/wtp_tests
	build-san/wtp_tests

seed-demo-wav: $(BUILD)/render_seed_demo
	@mkdir -p demo/out
	$(BUILD)/render_seed_demo demo/out/seed-demo.wav

# ---- Daisy Seed (seed/Makefile, which uses libDaisy's own build rules) ----
# The compiler is found on PATH, or in GCC_PATH if given, or where it was
# unpacked on the Mac this was written on.
ARM_UNPACKED := $(HOME)/toolchains/arm-gnu-toolchain-13.3.rel1/bin
ifndef GCC_PATH
ifneq ($(wildcard $(ARM_UNPACKED)/arm-none-eabi-g++),)
GCC_PATH := $(ARM_UNPACKED)
endif
endif
SEED_MAKE = $(MAKE) -C seed $(if $(GCC_PATH),GCC_PATH=$(GCC_PATH))

seed:
	$(SEED_MAKE) APP=module

seed-demo:
	$(SEED_MAKE) APP=demo

seed-breadboard:
	$(SEED_MAKE) APP=breadboard

clean:
	rm -rf build build-san

-include $(CORE_OBJ:.o=.d) $(HARNESS_OBJ:.o=.d) $(TEST_OBJ:.o=.d)
-include $(BUILD)/harness/render_main.d $(BUILD)/harness/make_demo_midi.d $(BUILD)/bench/bench_main.d
-include $(BUILD)/harness/seed_demo_main.d
