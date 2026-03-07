# macOS helper build for the C ports, using a native RISC OS-targeting compiler.
#
# Default target is `pdf` (the current focus). Use:
#   make -f Makefile.macos pdf
#   make -f Makefile.macos ps
#   make -f Makefile.macos dp
#   make -f Makefile.macos all
#
# This intentionally does compile-only builds (objects), not final module linking.

SHELL := /bin/bash

CPP = n++-riscos
BUILD_DIR ?= build/macos

INCLUDE_PATH = \
 -I$(BUILD_DIR)/include \
 -I. \
 -INorcroft \

# Keep flags minimal/overridable because ncc-riscos options may differ from Clang/GCC.
CPPFLAGS_COMMON ?= $(INCLUDE_PATH)
CFLAGS_COMMON ?=
COMPILE_ONLY_FLAG ?= -c
DEPFLAG ?= -M

CPPFLAGS_PDF ?= -IPDriverPDF
CPPFLAGS_PS ?= -IPDriverPS
CPPFLAGS_DP ?= -IPDriverDP
CPPFLAGS_CAPTURE ?= -IPDriverCapture
CFLAGS_PDF ?=
CFLAGS_PS ?=
CFLAGS_DP ?=
CFLAGS_CAPTURE ?=

CORE_SRCS := $(sort $(wildcard Core/*.cpp)) $(sort $(wildcard Common/*.cpp))
PDF_SRCS  := $(CORE_SRCS) $(sort $(wildcard PDriverPDF/*.cpp))
PS_SRCS   := $(CORE_SRCS) $(sort $(wildcard PDriverPS/*.cpp))
DP_SRCS   := $(CORE_SRCS) $(sort $(wildcard PDriverDP/*.cpp))
CAPTURE_SRCS := $(CORE_SRCS) $(sort $(wildcard PDriverCapture/*.cpp))

PDF_OBJS := $(addprefix $(BUILD_DIR)/pdf/,$(PDF_SRCS:.cpp=.o))
PS_OBJS  := $(addprefix $(BUILD_DIR)/ps/,$(PS_SRCS:.cpp=.o))
DP_OBJS  := $(addprefix $(BUILD_DIR)/dp/,$(DP_SRCS:.cpp=.o))
CAPTURE_OBJS := $(addprefix $(BUILD_DIR)/capture/,$(CAPTURE_SRCS:.cpp=.o))
PDF_DEPS := $(PDF_OBJS:.o=.d)
PS_DEPS  := $(PS_OBJS:.o=.d)
DP_DEPS  := $(DP_OBJS:.o=.d)
CAPTURE_DEPS := $(CAPTURE_OBJS:.o=.d)

.DEFAULT_GOAL := pdf

.PHONY: help pdf ps dp capture all clean check-cc gxx-check check-gxx replay-capture

help:
	@echo "Targets:"
	@echo "  pdf   Compile Core + PDriverPDF C++ sources (default focus)"
	@echo "  ps    Compile Core + PDriverPS C++ sources"
	@echo "  dp    Compile Core + PDriverDP C++ sources"
	@echo "  capture Compile Core + PDriverCapture C++ sources"
	@echo "  all   Compile all four variants"
	@echo "  gxx-check  Host g++ syntax/warning check (non-shipping)"
	@echo "  replay-capture Build host replay tool linked to PDriverCapture"
	@echo "  clean Remove $(BUILD_DIR)"
	@echo
	@echo "Variables (override as needed):"
	@echo "  CPP=n++-riscos"
	@echo "  BUILD_DIR=build/macos"
	@echo "  CPPFLAGS_COMMON=..."
	@echo "  CFLAGS_COMMON=..."
	@echo "  COMPILE_ONLY_FLAG=-c"
	@echo "  GXX=g++"
	@echo "  GXX_SRCS=\"Core/PDriverEntry.cpp ...\""

pdf: check-cc $(PDF_OBJS)
	@echo "Built PDriverPDF objects: $(words $(PDF_OBJS))"

ps: check-cc $(PS_OBJS)
	@echo "Built PDriverPS objects: $(words $(PS_OBJS))"

dp: check-cc $(DP_OBJS)
	@echo "Built PDriverDP objects: $(words $(DP_OBJS))"

capture: check-cc $(CAPTURE_OBJS)
	@echo "Built PDriverCapture objects: $(words $(CAPTURE_OBJS))"

all: pdf ps dp capture

GXX ?= g++
GXX_BUILD_DIR ?= $(BUILD_DIR)/gxx
GXX_COMPAT_INCLUDE ?= HostCompat/include
GXX_SRCS ?= Core/PDriverEntry.cpp
GXX_WARNINGS ?= -Wall -Wextra -Wpedantic -fdiagnostics-color=always
GXX_STD ?= -std=c++17
GXX_CPPFLAGS ?= -I$(GXX_COMPAT_INCLUDE) -I. -IPDriverPDF -DPrinterNumber=0 -DVersionNumber=400
GXXFLAGS_COMMON ?= $(GXX_STD) $(GXX_WARNINGS) $(GXX_CPPFLAGS)

GXX_OBJS := $(addprefix $(GXX_BUILD_DIR)/,$(GXX_SRCS:.cpp=.o))

REPLAY_BUILD_DIR ?= $(BUILD_DIR)/host
REPLAY_CAPTURE_BIN ?= $(REPLAY_BUILD_DIR)/device-replay-capture
REPLAY_CAPTURE_SRCS ?= HostCompat/DeviceReplay.cpp HostCompat/ReplayShims.cpp PDriverCapture/Capture.cpp
REPLAY_CAPTURE_CPPFLAGS ?= -I. -I$(GXX_COMPAT_INCLUDE) -IPDriverCapture
REPLAY_CAPTURE_CXXFLAGS ?= $(GXX_STD) $(GXX_WARNINGS)

gxx-check: check-gxx $(GXX_OBJS)
	@echo "Built host g++ check objects: $(words $(GXX_OBJS))"

replay-capture: check-gxx $(REPLAY_CAPTURE_BIN)
	@echo "Built host replay binary: $(REPLAY_CAPTURE_BIN)"

check-gxx:
	@command -v "$(GXX)" >/dev/null 2>&1 || { \
		echo "error: compiler '$(GXX)' not found in PATH"; \
		exit 1; \
	}

$(GXX_BUILD_DIR)/%.o: %.cpp
	@mkdir -p "$(@D)"
	$(GXX) $(GXXFLAGS_COMMON) -fsyntax-only "$<"
	@touch "$@"

$(REPLAY_CAPTURE_BIN): $(REPLAY_CAPTURE_SRCS)
	@mkdir -p "$(@D)"
	$(GXX) $(REPLAY_CAPTURE_CXXFLAGS) $(REPLAY_CAPTURE_CPPFLAGS) $(REPLAY_CAPTURE_SRCS) -o "$@"

check-cc:
	@command -v "$(CPP)" >/dev/null 2>&1 || { \
		echo "error: compiler '$(CPP)' not found in PATH"; \
		exit 1; \
	}

$(BUILD_DIR)/pdf/%.o: %.cpp
	@mkdir -p "$(@D)"
	$(CPP) $(CPPFLAGS_COMMON) $(CPPFLAGS_PDF) $(CFLAGS_COMMON) $(CFLAGS_PDF) $(DEPFLAG) "$<" | sed "s|^[^:]*:|$@:|" > "$(@:.o=.d)"
	$(CPP) $(CPPFLAGS_COMMON) $(CPPFLAGS_PDF) $(CFLAGS_COMMON) $(CFLAGS_PDF) $(COMPILE_ONLY_FLAG) "$<" -o "$@"

$(BUILD_DIR)/ps/%.o: %.cpp
	@mkdir -p "$(@D)"
	$(CPP) $(CPPFLAGS_COMMON) $(CPPFLAGS_PS) $(CFLAGS_COMMON) $(CFLAGS_PS) $(DEPFLAG) "$<" | sed "s|^[^:]*:|$@:|" > "$(@:.o=.d)"
	$(CPP) $(CPPFLAGS_COMMON) $(CPPFLAGS_PS) $(CFLAGS_COMMON) $(CFLAGS_PS) $(COMPILE_ONLY_FLAG) "$<" -o "$@"

$(BUILD_DIR)/dp/%.o: %.cpp
	@mkdir -p "$(@D)"
	$(CPP) $(CPPFLAGS_COMMON) $(CPPFLAGS_DP) $(CFLAGS_COMMON) $(CFLAGS_DP) $(DEPFLAG) "$<" | sed "s|^[^:]*:|$@:|" > "$(@:.o=.d)"
	$(CPP) $(CPPFLAGS_COMMON) $(CPPFLAGS_DP) $(CFLAGS_COMMON) $(CFLAGS_DP) $(COMPILE_ONLY_FLAG) "$<" -o "$@"

$(BUILD_DIR)/capture/%.o: %.cpp
	@mkdir -p "$(@D)"
	$(CPP) $(CPPFLAGS_COMMON) $(CPPFLAGS_CAPTURE) $(CFLAGS_COMMON) $(CFLAGS_CAPTURE) $(DEPFLAG) "$<" | sed "s|^[^:]*:|$@:|" > "$(@:.o=.d)"
	$(CPP) $(CPPFLAGS_COMMON) $(CPPFLAGS_CAPTURE) $(CFLAGS_COMMON) $(CFLAGS_CAPTURE) $(COMPILE_ONLY_FLAG) "$<" -o "$@"

clean:
	rm -rf "$(BUILD_DIR)"

-include $(PDF_DEPS) $(PS_DEPS) $(DP_DEPS) $(CAPTURE_DEPS)
