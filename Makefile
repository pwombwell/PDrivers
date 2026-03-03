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

CPPFLAGS_PDF ?=
CPPFLAGS_PS ?=
CPPFLAGS_DP ?=
CFLAGS_PDF ?=
CFLAGS_PS ?=
CFLAGS_DP ?=

CORE_SRCS := $(sort $(wildcard Core/*.cpp)) $(sort $(wildcard PDriverV/*.cpp))
PDF_SRCS  := $(CORE_SRCS) $(sort $(wildcard PDriverPDF/*.cpp))
PS_SRCS   := $(CORE_SRCS) $(sort $(wildcard PDriverPS/*.cpp))
DP_SRCS   := $(CORE_SRCS) $(sort $(wildcard PDriverDP/*.cpp))

PDF_OBJS := $(addprefix $(BUILD_DIR)/pdf/,$(PDF_SRCS:.cpp=.o))
PS_OBJS  := $(addprefix $(BUILD_DIR)/ps/,$(PS_SRCS:.cpp=.o))
DP_OBJS  := $(addprefix $(BUILD_DIR)/dp/,$(DP_SRCS:.cpp=.o))
PDF_DEPS := $(PDF_OBJS:.o=.d)
PS_DEPS  := $(PS_OBJS:.o=.d)
DP_DEPS  := $(DP_OBJS:.o=.d)

.DEFAULT_GOAL := pdf

.PHONY: help pdf ps dp all clean check-cc

help:
	@echo "Targets:"
	@echo "  pdf   Compile Core + PDriverPDF C++ sources (default focus)"
	@echo "  ps    Compile Core + PDriverPS C++ sources"
	@echo "  dp    Compile Core + PDriverDP C++ sources"
	@echo "  all   Compile all three variants"
	@echo "  clean Remove $(BUILD_DIR)"
	@echo
	@echo "Variables (override as needed):"
	@echo "  CPP=n++-riscos"
	@echo "  BUILD_DIR=build/macos"
	@echo "  CPPFLAGS_COMMON=..."
	@echo "  CFLAGS_COMMON=..."
	@echo "  COMPILE_ONLY_FLAG=-c"

pdf: check-cc $(PDF_OBJS)
	@echo "Built PDriverPDF objects: $(words $(PDF_OBJS))"

ps: check-cc $(PS_OBJS)
	@echo "Built PDriverPS objects: $(words $(PS_OBJS))"

dp: check-cc $(DP_OBJS)
	@echo "Built PDriverDP objects: $(words $(DP_OBJS))"

all: pdf ps dp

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

clean:
	rm -rf "$(BUILD_DIR)"

-include $(PDF_DEPS) $(PS_DEPS) $(DP_DEPS)
