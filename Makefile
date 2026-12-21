#---------------------------------------------------------------------------------
# OpenCity3DS - Milestone 1 Makefile (devkitARM + libctru + citro2d/citro3d)
#   make        -> OpenCity3DS.elf / .smdh / .3dsx
#   make cia    -> OpenCity3DS.cia   (needs bannertool + makerom on PATH)
#   make clean
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

TARGET          := OpenCity3DS
BUILD           := build
SOURCES         := source
INCLUDES        := source

APP_TITLE       := Open City 3DS
APP_DESCRIPTION := M1 hardware test - original crime sandbox
APP_AUTHOR      := OpenCity3DS project

# Packaging tools: use project-local copies in .tools/ if present, else PATH
BANNERTOOL      ?= $(if $(wildcard $(CURDIR)/.tools/bannertool),$(CURDIR)/.tools/bannertool,bannertool)
MAKEROM         ?= $(if $(wildcard $(CURDIR)/.tools/makerom),$(CURDIR)/.tools/makerom,makerom)

#---------------------------------------------------------------------------------
ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS   := -g -Wall -Wextra -Wno-unused-parameter -O2 -std=gnu11 \
            -mword-relocations -ffunction-sections -fdata-sections $(ARCH)
CFLAGS   += $(INCLUDE) -D__3DS__
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map) -Wl,--gc-sections

LIBS     := -lcitro2d -lcitro3d -lctru -lm
LIBDIRS  := $(CTRULIB)

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)

CFILES          := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))

export LD       := $(CC)
export OFILES   := $(CFILES:.c=.o)
export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                   $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                   -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export APP_ICON := $(TOPDIR)/meta/icon.png
export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh

.PHONY: $(BUILD) clean all cia meta

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

# Regenerate icon / banner / jingle (pure Python 3, no extra packages)
meta:
	python3 tools/gen_meta.py

cia: $(BUILD)
	$(BANNERTOOL) makebanner -i meta/banner.png -a meta/banner.wav -o $(BUILD)/banner.bnr
	$(BANNERTOOL) makesmdh -s "$(APP_TITLE)" -l "$(APP_DESCRIPTION)" -p "$(APP_AUTHOR)" \
		-i meta/icon.png -o $(BUILD)/icon.icn
	$(MAKEROM) -f cia -o $(OUTPUT).cia -elf $(OUTPUT).elf -rsf meta/app.rsf \
		-icon $(BUILD)/icon.icn -banner $(BUILD)/banner.bnr -exefslogo -target t
	@echo "==> built $(OUTPUT).cia"

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(TARGET).smdh $(TARGET).elf $(TARGET).cia

#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------

DEPENDS := $(OFILES:.o=.d)

$(OUTPUT).3dsx : $(OUTPUT).elf $(OUTPUT).smdh
$(OUTPUT).elf  : $(OFILES)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
