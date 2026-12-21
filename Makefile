#---------------------------------------------------------------------------------
# Open City 3DS - Makefile (devkitARM + libctru + citro3d + citro2d)
#   make        -> OpenCity3DS.elf / .smdh / .3dsx
#   make cia    -> OpenCity3DS.cia   (needs bannertool + makerom)
#   make meta   -> regenerate icon/banner/jingle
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
SOURCES         := source source/engine source/render source/world source/gameplay \
                   source/ai source/audio source/ui shaders
INCLUDES        := source

APP_TITLE       := Open City 3DS
APP_DESCRIPTION := Port Vesper - original open-world crime comedy
APP_AUTHOR      := OpenCity3DS project

# Packaging tools: use project-local copies in .tools/ if present, else PATH
BANNERTOOL      ?= $(if $(wildcard $(CURDIR)/.tools/bannertool),$(CURDIR)/.tools/bannertool,bannertool)
MAKEROM         ?= $(if $(wildcard $(CURDIR)/.tools/makerom),$(CURDIR)/.tools/makerom,makerom)

#---------------------------------------------------------------------------------
ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS   := -g -Wall -Wno-unused-parameter -O2 -std=gnu11 -ffast-math \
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
PICAFILES       := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))

export LD       := $(CC)
export OFILES_SOURCES := $(CFILES:.c=.o)
export OFILES_BIN     := $(PICAFILES:.v.pica=.shbin.o)
export OFILES   := $(OFILES_BIN) $(OFILES_SOURCES)
export HFILES   := $(PICAFILES:.v.pica=_shbin.h)

export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                   $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                   -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export APP_ICON := $(TOPDIR)/meta/icon.png
export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh

.PHONY: $(BUILD) clean all cia meta fonts

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

meta:
	python3 tools/gen_meta.py

# Regenerate the bitmap fonts (needs: pip install pillow fonttools).
# The generated source/ui/font_data.c is committed, so normal builds don't need this.
fonts:
	python3 tools/gen_fonts.py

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

# sources include the generated shader headers
$(OFILES_SOURCES) : $(HFILES)

#---------------------------------------------------------------------------------
# rules for assembling GPU shaders (from the devkitPro 3DS template)
#---------------------------------------------------------------------------------
define shader-as
	$(eval CURBIN := $*.shbin)
	$(eval DEPSFILE := $(DEPSDIR)/$*.shbin.d)
	echo "$(CURBIN).o: $< $1" > $(DEPSFILE)
	echo "extern const u8" `(echo $(CURBIN) | sed -e 's/^\([0-9]\)/_\1/' | tr . _)`"_end[];" > `(echo $(CURBIN) | tr . _)`.h
	echo "extern const u8" `(echo $(CURBIN) | sed -e 's/^\([0-9]\)/_\1/' | tr . _)`"[];" >> `(echo $(CURBIN) | tr . _)`.h
	echo "extern const u32" `(echo $(CURBIN) | sed -e 's/^\([0-9]\)/_\1/' | tr . _)`_size";" >> `(echo $(CURBIN) | tr . _)`.h
	picasso -o $(CURBIN) $1
	bin2s $(CURBIN) | $(AS) -o $*.shbin.o
endef

%.shbin.o %_shbin.h : %.v.pica
	@echo $(notdir $<)
	@$(call shader-as,$<)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
