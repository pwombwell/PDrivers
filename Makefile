# macOS helper build for the C++ ports and module linkage.
#
# Default target is `pdf`, which runs CMunge, assembles the generated module
# veneer, and links a module. Use `*-objs` targets for compile-only coverage.

SHELL := /bin/bash

TOOLCHAIN_BIN ?= /Users/piers/Develop/GitHub/aof-toolchain/bin
TOOLCHAIN_LIB ?= $(abspath $(TOOLCHAIN_BIN)/../lib)
CPP = $(TOOLCHAIN_BIN)/n++-riscos
AS = $(TOOLCHAIN_BIN)/asasm
CMUNGE = $(TOOLCHAIN_BIN)/cmunge
DRLINK = $(TOOLCHAIN_BIN)/drlink
GXX ?= g++

BUILD_DIR ?= build/macos
MODULE_BUILD_DIR ?= $(BUILD_DIR)/modules
PRINTING_INSTALL_DIR ?= $(BUILD_DIR)/install/HardDisc4/Printing
PRINTER_MANAGER_DIR ?= ../PrinterManager
PRINTER_MANAGER_VALUES ?= $(firstword $(wildcard $(PRINTER_MANAGER_DIR)/sources/Values.h) $(PRINTER_MANAGER_DIR)/h/Values)
BASIC_TOKENISE ?= riscos-basictokenise
CMHG_BUILD_DIR ?= $(BUILD_DIR)/generated
HOST_BUILD_DIR ?= $(BUILD_DIR)/host
REPLAY_OBJ_DIR ?= $(HOST_BUILD_DIR)/obj

INCLUDE_PATH =  -I$(BUILD_DIR)/include  -I.  -INorcroft

CPPFLAGS_COMMON ?= -zM $(INCLUDE_PATH)
CFLAGS_COMMON ?=
COMPILE_ONLY_FLAG ?= -c
DEPFLAG ?= -M

ASFLAGS_COMMON ?= -aof
CMUNGEFLAGS_COMMON ?= -32bit -tnorcroft
DRLINKFLAGS_COMMON ?= -c++ -m
MODULE_LDLIBS ?= $(TOOLCHAIN_LIB)/stubs.a

MODULES := pdf ps dp capture

pdf_NAME := PDriverPDF
ps_NAME := PDriverPS
dp_NAME := PDriverDP
capture_NAME := PDriverCapture

SHARED_SRCS := $(sort $(wildcard Core/*.cpp Common/*.cpp RLib/*.cpp RLib/*/*.cpp RLibX/*.cpp RLibX/*/*.cpp ROSLib/*.cpp ROSLib/*/*.cpp))
SHARED_ASM_SRCS := Core/EscapeState.s

define DEFINE_MODULE
$(1)_DIR := $$($(1)_NAME)
$(2) ?= -I$$($(1)_CMHG_DIR) -I$$($(1)_DIR) -DPDRIVER=$$($(1)_NAME)
$(3) ?=
$(1)_EXCLUDE_SRCS ?=
$(1)_CMHG_SPEC := $$($(1)_DIR)/PDriver.cmhg
$(1)_CMHG_DIR := $(CMHG_BUILD_DIR)/$$($(1)_NAME)
$(1)_CMHG_HDR := $$($(1)_CMHG_DIR)/cmhg.h
$(1)_CMHG_ASM := $$($(1)_CMHG_DIR)/cmhg.s
$(1)_CMHG_GEN_DEP := $$($(1)_CMHG_DIR)/cmunge.d
$(1)_LOCAL_SRCS := $$(wildcard $$($(1)_DIR)/*.cpp $$($(1)_DIR)/*/*.cpp)
$(1)_SRCS := $$(sort $$(filter-out $$($(1)_EXCLUDE_SRCS),$$(SHARED_SRCS) $$($(1)_LOCAL_SRCS)))
$(1)_ASM_OBJS := $$(patsubst %.s,$(BUILD_DIR)/$(1)/%.asm.o,$$(SHARED_ASM_SRCS))
$(1)_OBJS := $$(patsubst %.cpp,$(BUILD_DIR)/$(1)/%.o,$$($(1)_SRCS)) $$($(1)_ASM_OBJS)
$(1)_DEPS := $$($(1)_OBJS:.o=.d)
$(1)_CMHG_OBJ := $(BUILD_DIR)/$(1)/$$($(1)_DIR)/cmhg.o
$(1)_CMHG_OBJ_DEP := $$($(1)_CMHG_OBJ:.o=.d)
$(1)_MODULE ?= $(MODULE_BUILD_DIR)/$$($(1)_NAME)

$(BUILD_DIR)/$(1)/%.o: %.cpp $$($(1)_CMHG_HDR)
	@mkdir -p "$$(@D)"
	$(CPP) $(CPPFLAGS_COMMON) $$($(2)) $(CFLAGS_COMMON) $$($(3)) $(DEPFLAG) "$$<" | sed "s|^[^:]*:|$$@:|" > "$$(@:.o=.d)"
	$(CPP) $(CPPFLAGS_COMMON) $$($(2)) $(CFLAGS_COMMON) $$($(3)) $(COMPILE_ONLY_FLAG) "$$<" -o "$$@"

$(BUILD_DIR)/$(1)/%.asm.o: %.s
	@mkdir -p "$$(@D)"
	$(AS) $(ASFLAGS_COMMON) -Depend="$$(@:.o=.d)" -i. -i$(BUILD_DIR)/include -i$$($(1)_CMHG_DIR) -i$$($(1)_DIR) -o "$$@" "$$<"

ifeq ($$(wildcard $$($(1)_CMHG_SPEC)),)
$$($(1)_CMHG_HDR) $$($(1)_CMHG_ASM):
	@echo "error: missing $$($(1)_CMHG_SPEC)"; exit 1
else
$$($(1)_CMHG_HDR) $$($(1)_CMHG_ASM): $$($(1)_CMHG_SPEC)
	@mkdir -p "$$($(1)_CMHG_DIR)"
	$(CMUNGE) $(CMUNGEFLAGS_COMMON) -depend "$$($(1)_CMHG_GEN_DEP)" -d "$$($(1)_CMHG_HDR)" -s "$$($(1)_CMHG_ASM)" "$$<"
endif

$$($(1)_CMHG_OBJ): $$($(1)_CMHG_ASM)
	@mkdir -p "$$(@D)"
	$(AS) $(ASFLAGS_COMMON) -Depend="$$(@:.o=.d)" -i. -i$(BUILD_DIR)/include -i$$($(1)_CMHG_DIR) -i$$($(1)_DIR) -o "$$@" "$$<"

$(1)-objs: check-cc $$($(1)_OBJS)
	@echo "Built $$($(1)_NAME) objects: $$(words $$($(1)_OBJS))"

$(1): check-module-tools $$($(1)_MODULE)
	@echo "Built module: $$($(1)_MODULE)"

$$($(1)_MODULE): $$($(1)_CMHG_OBJ) $$($(1)_OBJS)
	@mkdir -p "$$(@D)"
	$(DRLINK) $(DRLINKFLAGS_COMMON) -o "$$@" $$^ $(MODULE_LDLIBS)
endef

dp_EXCLUDE_SRCS += Common/Ascii85.cpp
capture_EXCLUDE_SRCS += Common/Ascii85.cpp
CFLAGS_CAPTURE ?= -DCaptureTrace=1

$(eval $(call DEFINE_MODULE,pdf,CPPFLAGS_PDF,CFLAGS_PDF))
$(eval $(call DEFINE_MODULE,ps,CPPFLAGS_PS,CFLAGS_PS))
$(eval $(call DEFINE_MODULE,dp,CPPFLAGS_DP,CFLAGS_DP))
$(eval $(call DEFINE_MODULE,capture,CPPFLAGS_CAPTURE,CFLAGS_CAPTURE))

REPLAY_COMMON_SRCS ?= \
 HostCompat/Replay.cpp \
 HostCompat/ReplayShims.cpp \
 Common/ColourPixelValues.cpp \
 Common/GraphicsContext.cpp \
 Common/PlotDraw.cpp \
 Core/Colour.cpp \
 Core/ColourUtils.cpp \
 Core/ErrorBlocks.cpp \
 Core/FontNameMap.cpp \
 Core/Job.cpp \
 Core/MiscOp.cpp \
 Core/Workspace.cpp \
 RLib/Font/Identifier.cpp \
 RLib/Module.cpp \
 RLibX/Draw.cpp \
 RLibX/JPEG.cpp \
 RLibX/Sprite.cpp \
 RLibX/Utils/String.cpp \
 ROSLib/OSSpriteOp.cpp

REPLAY_CPPFLAGS_COMMON ?= -I. -IHostCompat/include -DPrinterNumber=0 -DVersionNumber=400
REPLAY_CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic -fdiagnostics-color=always
REPLAY_LDFLAGS ?=
REPLAY_LDLIBS ?=

capture_REPLAY_SRCS := $(REPLAY_COMMON_SRCS) \
 PDriverCapture/Capture.cpp \
 Common/OutputBuffer.cpp

pdf_REPLAY_SRCS := $(REPLAY_COMMON_SRCS) $(filter-out PDriverPDF/PDriverPDF.cpp,$(sort $(wildcard PDriverPDF/*.cpp PDriverPDF/*/*.cpp))) \
 Common/Ascii85.cpp \
 Common/ColTrans.cpp \
 Common/FontChunkPainter.cpp \
 Common/OutputBuffer.cpp \
 Common/PrinterFontName.cpp \
 Common/DeclaredFont.cpp

ps_REPLAY_SRCS := $(REPLAY_COMMON_SRCS) $(filter-out PDriverPS/PDriverPS.cpp,$(sort $(wildcard PDriverPS/*.cpp PDriverPS/*/*.cpp))) \
 Common/Ascii85.cpp \
 Common/ColTrans.cpp \
 Common/FontChunkPainter.cpp \
 Common/OutputBuffer.cpp \
 Common/PrinterFontName.cpp \
 Common/DeclaredFont.cpp

dp_REPLAY_SRCS := $(REPLAY_COMMON_SRCS) $(filter-out PDriverDP/PDriverDP.cpp,$(sort $(wildcard PDriverDP/*.cpp PDriverDP/*/*.cpp))) \
 Common/ColTrans.cpp \
 Common/OutputBuffer.cpp \
 Common/PrinterFontName.cpp \
 Common/DeclaredFont.cpp

capture_REPLAY_CPPFLAGS_EXTRA := -DREPLAY_BACKEND_CAPTURE=1

define DEFINE_REPLAY
$(1)_REPLAY_BIN ?= $(HOST_BUILD_DIR)/replay-$(1)
$(1)_REPLAY_OBJ_DIR := $(REPLAY_OBJ_DIR)/$(1)
$(1)_REPLAY_OBJS := $$(addprefix $$($(1)_REPLAY_OBJ_DIR)/,$$($(1)_REPLAY_SRCS:.cpp=.o))
$(1)_REPLAY_DEPS := $$($(1)_REPLAY_OBJS:.o=.d)
$(1)_REPLAY_CPPFLAGS ?= $(REPLAY_CPPFLAGS_COMMON) -I$$($(1)_CMHG_DIR) -I$$($(1)_DIR) $$($(1)_REPLAY_CPPFLAGS_EXTRA)

$$($(1)_REPLAY_OBJ_DIR)/%.o: %.cpp $$($(1)_CMHG_HDR)
	@mkdir -p "$$(@D)"
	$(GXX) $(REPLAY_CXXFLAGS) $$($(1)_REPLAY_CPPFLAGS) -MMD -MP -c "$$<" -o "$$@"

$$($(1)_REPLAY_BIN): $$($(1)_REPLAY_OBJS)
	@mkdir -p "$$(@D)"
	$(GXX) $(REPLAY_CXXFLAGS) $(REPLAY_LDFLAGS) $$^ $(REPLAY_LDLIBS) -o "$$@"

replay-$(1): check-gxx $$($(1)_REPLAY_BIN)
	@echo "Built host replay binary: $$($(1)_REPLAY_BIN)"
endef

$(eval $(call DEFINE_REPLAY,capture))
$(eval $(call DEFINE_REPLAY,pdf))
$(eval $(call DEFINE_REPLAY,ps))
$(eval $(call DEFINE_REPLAY,dp))

PDF_FONT_SMOKE_BIN ?= $(HOST_BUILD_DIR)/pdf-font-smoke
PDF_FONT_SMOKE_OBJ_DIR := $(REPLAY_OBJ_DIR)/pdf-font-smoke
PDF_FONT_SMOKE_SRCS := $(filter-out HostCompat/Replay.cpp,$(pdf_REPLAY_SRCS)) HostCompat/PDFSmoke.cpp
PDF_FONT_SMOKE_OBJS := $(addprefix $(PDF_FONT_SMOKE_OBJ_DIR)/,$(PDF_FONT_SMOKE_SRCS:.cpp=.o))
PDF_FONT_SMOKE_DEPS := $(PDF_FONT_SMOKE_OBJS:.o=.d)
PDF_FONT_SMOKE_CPPFLAGS ?= $(REPLAY_CPPFLAGS_COMMON) -I$(pdf_CMHG_DIR) -I$(pdf_DIR)

$(PDF_FONT_SMOKE_OBJ_DIR)/%.o: %.cpp $(pdf_CMHG_HDR)
	@mkdir -p "$(@D)"
	$(GXX) $(REPLAY_CXXFLAGS) $(PDF_FONT_SMOKE_CPPFLAGS) -MMD -MP -c "$<" -o "$@"

$(PDF_FONT_SMOKE_BIN): $(PDF_FONT_SMOKE_OBJS)
	@mkdir -p "$(@D)"
	$(GXX) $(REPLAY_CXXFLAGS) $(REPLAY_LDFLAGS) $^ $(REPLAY_LDLIBS) -o "$@"

pdf-font-smoke: check-gxx $(PDF_FONT_SMOKE_BIN)
	@echo "Built PDF font smoke binary: $(PDF_FONT_SMOKE_BIN)"

pdf-sprite-tests: replay-pdf
	python3 -B HostCompat/test_pdf_sprite_masks.py "$(pdf_REPLAY_BIN)" $(PDF_SPRITE_TEST_FLAGS)

pdf-text-tests: replay-pdf
	python3 -B HostCompat/test_pdf_text_positions.py "$(pdf_REPLAY_BIN)"

ps-sprite-tests: replay-ps
	python3 -B HostCompat/test_ps_sprite_masks.py "$(ps_REPLAY_BIN)" $(PS_SPRITE_TEST_FLAGS)

REPLAY_TARGETS := $(addprefix replay-,$(MODULES))
REPLAY_BINS := $(foreach module,$(MODULES),$($(module)_REPLAY_BIN))
REPLAY_DEPS := $(foreach module,$(MODULES),$($(module)_REPLAY_DEPS))

MODULE_DEPS := $(foreach module,$(MODULES),$($(module)_DEPS) $($(module)_CMHG_GEN_DEP) $($(module)_CMHG_OBJ_DEP))

.DEFAULT_GOAL := pdf

.PHONY: help all all-objs modules install-ps install-pdf replay replay-capture replay-pdf replay-ps replay-dp pdf-font-smoke pdf-sprite-tests pdf-text-tests ps-sprite-tests clean         check-cc check-as check-cmunge check-drlink check-module-tools check-gxx         $(MODULES) $(addsuffix -objs,$(MODULES))

help:
	@echo "Targets:"
	@echo "  pdf-objs      Compile Core/Common/RLib + PDriverPDF objects"
	@echo "  pdf           Run cmunge, assemble, and link the PDriverPDF module"
	@echo "  install-pdf   Stage PDriverPDF and the !Printers PDF backend"
	@echo "  ps-objs       Compile Core/Common/RLib + PDriverPS objects"
	@echo "  ps            Run cmunge, assemble, and link the PDriverPS module"
	@echo "  install-ps    Install PDriverPS and the Level 3 printer definition"
	@echo "  dp-objs       Compile Core/Common/RLib + PDriverDP objects"
	@echo "  dp            Run cmunge, assemble, and link the PDriverDP module"
	@echo "  capture-objs  Compile Core/Common/RLib + PDriverCapture objects"
	@echo "  capture       Run cmunge, assemble, and link the PDriverCapture module"
	@echo "  replay        Build all host replay binaries with g++"
	@echo "  replay-capture Build the host replay binary for PDriverCapture"
	@echo "  replay-pdf    Build the host replay binary for PDriverPDF"
	@echo "  replay-ps     Build the host replay binary for PDriverPS"
	@echo "  replay-dp     Build the host replay binary for PDriverDP"
	@echo "  pdf-font-smoke Build a host smoke binary for generated PDF fonts"
	@echo "  pdf-sprite-tests Run the PDriverPDF sprite mask replay regressions"
	@echo "  pdf-text-tests   Check PDriverPDF glyph positions with MuPDF"
	@echo "  ps-sprite-tests  Run the PDriverPS Level 3 sprite mask replay regressions"
	@echo "  all-objs      Compile all four RISC OS variants"
	@echo "  modules       Link all four RISC OS modules"
	@echo "  all           Build all modules, then replay"
	@echo "  clean         Remove $(BUILD_DIR)"
	@echo
	@echo "Variables (override as needed):"
	@echo "  TOOLCHAIN_BIN=$(TOOLCHAIN_BIN)"
	@echo "  CPP=$(CPP)"
	@echo "  AS=$(AS)"
	@echo "  CMUNGE=$(CMUNGE)"
	@echo "  DRLINK=$(DRLINK)"
	@echo "  TOOLCHAIN_LIB=$(TOOLCHAIN_LIB)"
	@echo "  MODULE_LDLIBS=$(MODULE_LDLIBS)"
	@echo "  GXX=$(GXX)"
	@echo "  BUILD_DIR=$(BUILD_DIR)"
	@echo "  PRINTING_INSTALL_DIR=$(PRINTING_INSTALL_DIR)"
	@echo "  PRINTER_MANAGER_DIR=$(PRINTER_MANAGER_DIR)"
	@echo "  BASIC_TOKENISE=$(BASIC_TOKENISE)"

all-objs: $(addsuffix -objs,$(MODULES))

modules: $(MODULES)

# Overlay an existing Printing directory or stage the files for transfer.
# The hexadecimal suffixes preserve filetypes on RISC OS HostFS.
install-ps: ps
	install -d "$(PRINTING_INSTALL_DIR)/!Printers/Modules" \
		"$(PRINTING_INSTALL_DIR)/!Printers/ps/PSFiles/Level2" \
		"$(PRINTING_INSTALL_DIR)/!Printers/ps/PSFiles/Level3" \
		"$(PRINTING_INSTALL_DIR)/PDFs/Generic"
	install -m 644 "$(ps_MODULE)" "$(PRINTING_INSTALL_DIR)/!Printers/Modules/PDriverPS,ffa"
	install -m 644 PDriverPS/PSFiles/Level2/PSprolog2 "$(PRINTING_INSTALL_DIR)/!Printers/ps/PSFiles/Level2/PSprolog2,fff"
	install -m 644 PDriverPS/PSFiles/Level3/PSprolog2 "$(PRINTING_INSTALL_DIR)/!Printers/ps/PSFiles/Level3/PSprolog2,fff"
	install -m 644 Printers/PDFs/Generic/PoScript3,fc6 "$(PRINTING_INSTALL_DIR)/PDFs/Generic/PoScript3,fc6"

pdf_SUPPORT_DIR := $(BUILD_DIR)/printers
pdf_MANAGER_DATA := $(PRINTER_MANAGER_DIR)/DataFiles/pdf
pdf_MANAGER_RESOURCES := $(PRINTER_MANAGER_DIR)/UK/pdf/Resources
pdf_INSTALL_DIR := $(PRINTING_INSTALL_DIR)/!Printers/pdf

$(pdf_SUPPORT_DIR)/SupportPDF.bas: Printers/SupportPDF.txt $(PRINTER_MANAGER_VALUES)
	@mkdir -p "$(@D)"
	$(CC) -E -P -x c '-DPRINTER_MANAGER_VALUES="$(abspath $(PRINTER_MANAGER_VALUES))"' "$<" -o "$@"

$(pdf_SUPPORT_DIR)/SupportPDF,ffb: $(pdf_SUPPORT_DIR)/SupportPDF.bas
	"$(BASIC_TOKENISE)" "$<" "$@"

install-pdf: pdf $(pdf_SUPPORT_DIR)/SupportPDF,ffb
	install -d "$(PRINTING_INSTALL_DIR)/!Printers/Modules" "$(pdf_INSTALL_DIR)/Resources" \
		"$(PRINTING_INSTALL_DIR)/PDFs/Generic"
	install -m 644 "$(pdf_MODULE)" "$(PRINTING_INSTALL_DIR)/!Printers/Modules/PDriverPDF,ffa"
	install -m 644 "$(pdf_SUPPORT_DIR)/SupportPDF,ffb" "$(pdf_INSTALL_DIR)/Resources/Support,ffb"
	install -m 644 "$(pdf_MANAGER_DATA)/PrData,fc6" "$(pdf_MANAGER_DATA)/Template,fc6" "$(pdf_INSTALL_DIR)"
	install -m 644 "$(pdf_MANAGER_DATA)/Resources/PaperRO,fc6" \
		"$(pdf_MANAGER_DATA)/Resources/!Sprites,ff9" "$(pdf_MANAGER_DATA)/Resources/!Sprites22,ff9" \
		"$(pdf_MANAGER_RESOURCES)/Messages" "$(pdf_MANAGER_RESOURCES)/Templates,fec" \
		"$(pdf_MANAGER_RESOURCES)/Template3D,fec" "$(pdf_INSTALL_DIR)/Resources"
	install -m 644 Printers/PDFs/Generic/PDF,fc6 "$(PRINTING_INSTALL_DIR)/PDFs/Generic/PDF,fc6"

# Temporarily removed 'replay' from all since it was only able to replay a
# capture from PDriverCapture to PDriverCapture. Changing the APIs meant
# regular updating, when this isn't very useful in its current state.
all: modules replay

replay: $(REPLAY_TARGETS)
	@echo "Built host replay binaries: $(REPLAY_BINS)"

check-cc:
	@command -v "$(CPP)" >/dev/null 2>&1 || {         echo "error: compiler '$(CPP)' not found in PATH";         exit 1;     }

check-as:
	@command -v "$(AS)" >/dev/null 2>&1 || {         echo "error: assembler '$(AS)' not found in PATH";         exit 1;     }

check-cmunge:
	@command -v "$(CMUNGE)" >/dev/null 2>&1 || {         echo "error: cmunge '$(CMUNGE)' not found in PATH";         exit 1;     }

check-drlink:
	@command -v "$(DRLINK)" >/dev/null 2>&1 || {         echo "error: linker '$(DRLINK)' not found in PATH";         exit 1;     }

check-module-tools: check-cc check-as check-cmunge check-drlink

check-gxx:
	@command -v "$(GXX)" >/dev/null 2>&1 || {         echo "error: compiler '$(GXX)' not found in PATH";         exit 1;     }

clean:
	rm -rf "$(BUILD_DIR)"

-include $(MODULE_DEPS) $(REPLAY_DEPS) $(PDF_FONT_SMOKE_DEPS)
