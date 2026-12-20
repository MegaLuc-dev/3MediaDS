#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

#---------------------------------------------------------------------------------
# TARGET: nombre del ejecutable generado (3MediaDS.3dsx / 3MediaDS.elf)
#---------------------------------------------------------------------------------
TARGET      := 3MediaDS
BUILD       := build
SOURCES     := source source/ui source/audio source/net source/input source/media third_party
DATA        :=
INCLUDES    := include
SYSINCLUDES := third_party
GRAPHICS    := gfx
ROMFS       := romfs

APP_TITLE       := 3MediaDS
APP_DESCRIPTION := Reproductor multimedia open source para New Nintendo 3DS
APP_AUTHOR      := MegaLuc

ifneq ($(wildcard meta/icon.png),)
APP_ICON        := meta/icon.png
endif

#---------------------------------------------------------------------------------
# Opciones de compilación (C11 / C++17 con warnings estrictos)
#---------------------------------------------------------------------------------
ARCH        := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

COMMONFLAGS := -g -Wall -Wextra -O2 -mword-relocations -ffunction-sections \
               $(ARCH) $(INCLUDE) -D__3DS__

CFLAGS      := $(COMMONFLAGS) -std=c11
CXXFLAGS    := $(COMMONFLAGS) -fno-rtti -fno-exceptions -std=c++17
ASFLAGS     := -g $(ARCH)
LDFLAGS     = -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

#---------------------------------------------------------------------------------
# Librerías enlazadas
#---------------------------------------------------------------------------------
LIBS        := -lcitro2d -lcitro3d -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lctru -lm

LIBDIRS     := $(PORTLIBS) $(CTRULIB)

#---------------------------------------------------------------------------------
# Sin cambios habituales por debajo de esta línea
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
                   $(foreach dir,$(DATA),$(CURDIR)/$(dir)) \
                   $(foreach dir,$(GRAPHICS),$(CURDIR)/$(dir))

export DEPSDIR  := $(CURDIR)/$(BUILD)

CFILES      := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES    := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES      := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
PICAFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))
SHLISTFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.shlist)))
BINFILES    := $(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))
T3SFILES    := $(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.t3s)))

ifeq ($(strip $(CPPFILES)),)
    export LD := $(CC)
else
    export LD := $(CXX)
endif

export OFILES_SOURCES := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES_BIN     := $(addsuffix .o,$(BINFILES)) \
                         $(PICAFILES:.v.pica=.shbin.o) \
                         $(SHLISTFILES:.shlist=.shbin.o)
export OFILES         := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES         := $(PICAFILES:.v.pica=_shbin.h) \
                         $(SHLISTFILES:.shlist=_shbin.h) \
                         $(addsuffix .h,$(subst .,_,$(BINFILES)))

export T3XFILES       := $(T3SFILES:.t3s=.t3x)
export T3XHFILES      := $(T3SFILES:.t3s=.h)

export INCLUDE        := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                         $(foreach dir,$(SYSINCLUDES),-isystem $(CURDIR)/$(dir)) \
                         $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                         -I$(CURDIR)/$(BUILD)

export LIBPATHS       := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export _3DSXDEPS      := $(if $(NO_SMDH),,$(OUTPUT).smdh)

export _3DSXFLAGS     := $(if $(NO_SMDH),,--smdh=$(OUTPUT).smdh)
ifneq ($(strip $(ROMFS)),)
    _3DSXFLAGS        += --romfs=$(TOPDIR)/$(ROMFS)
endif

.PHONY: $(BUILD) clean all

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(TARGET).smdh $(TARGET).elf $(CURDIR)/$(ROMFS)/gfx/*.t3x

else

.PHONY: all

DEPENDS := $(OFILES:.o=.d)

all: $(OUTPUT).3dsx

$(OUTPUT).3dsx: $(OUTPUT).elf $(_3DSXDEPS)

$(OFILES_SOURCES): $(HFILES) $(T3XHFILES)

$(OUTPUT).elf: $(OFILES)

#---------------------------------------------------------------------------------
# Aislar warnings de librerías de terceros sin relajar -Wall -Wextra en source/
#---------------------------------------------------------------------------------
cJSON.o: CFLAGS += -w
dr_libs_impl.o: CFLAGS += -w
stb_image_impl.o: CFLAGS += -w
stb_vorbis.o: CFLAGS := $(filter-out -std=c11,$(CFLAGS)) -std=gnu11 -w -DSTB_VORBIS_NO_PUSHDATA_API

#---------------------------------------------------------------------------------
# Generación de spritesheets (.t3s -> romfs/gfx/*.t3x + build/*.h)
#---------------------------------------------------------------------------------
%.t3x %.h: %.t3s
	@echo $(notdir $<)
	@mkdir -p $(TOPDIR)/$(ROMFS)/gfx
	@tex3ds -i $< -H $(DEPSDIR)/$*.h -d $(DEPSDIR)/$*.d -o $(TOPDIR)/$(ROMFS)/gfx/$*.t3x

#---------------------------------------------------------------------------------
# Regla genérica para shaders PICA
#---------------------------------------------------------------------------------
define shader-as
	@(eval "echo -n $1") | $(PICASSO) -o $2
endef

%.shbin: %.v.pica
	@echo $(notdir $<)
	@picasso -o $@ $<

%.shbin.h: %.shbin
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

endif
