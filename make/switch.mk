#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>devkitPro")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules
export	FREETYPE_CFLAGS :=	`$(PORTLIBS)/bin/aarch64-none-elf-pkg-config --cflags freetype2`
export	FREETYPE_LIBS	:=	`$(PORTLIBS)/bin/aarch64-none-elf-pkg-config --libs --static freetype2`

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# TARGETDIR is the directory where the final binaries are placed
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
# DATA is a list of directories containing binary data to link in. The deko3d
# shaders in source/drivers/nx/shaders are compiled to .dksh and linked in the same way.
#---------------------------------------------------------------------------------
TARGET		:=	libgui-switch-demo
TARGETDIR	:=	executables
BUILD		:=	build/switch
SOURCES		:=	source source/drivers source/drivers/nx source/libgui source/widgets
INCLUDES	:=	source
DATA		:=	data/images_hd data/fonts data/sounds data/lang source/drivers/nx/shaders

APP_TITLE	:=	libgui Switch
APP_AUTHOR	:=	dborth
APP_VERSION	:=	4.00
APP_ICON	:=	$(TOPDIR)/data/meta/icon_switch.jpg

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH		:=	-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

# NX_USB_STORAGE links libusbhsfs for USB drives. Build with NX_USB_STORAGE=0 to leave it out.
NX_USB_STORAGE	?=	1
ifeq ($(NX_USB_STORAGE),1)
USB_DEFINES	:=	-DNX_USB_STORAGE
USB_LIBS	:=	-lusbhsfs
endif

CFLAGS		:=	-g -O2 -Wall -Wextra -ffunction-sections $(ARCH) $(INCLUDE) $(FREETYPE_CFLAGS) -D__SWITCH__ $(USB_DEFINES)
CXXFLAGS	:=	$(CFLAGS) -std=gnu++17
ASFLAGS		:=	-g $(ARCH)
LDFLAGS		=	-specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map) -Wl,--gc-sections

#---------------------------------------------------------------------------------
# any extra libraries we wish to link with the project
#
# usbhsfs, deko3d and smb2 come before libnx, which they depend on. With the ISC build of
# libusbhsfs that is all; the GPL build also needs -lntfs-3g -llwext4 (see README).
#---------------------------------------------------------------------------------
LIBS		:=	-lsmb2 $(USB_LIBS) -ldeko3d -lpng -lz -lvorbisidec -logg $(FREETYPE_LIBS) -lnx

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS		:=	$(PORTLIBS) $(LIBNX)

#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifeq ($(filter %/$(BUILD),$(CURDIR)),)
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGETDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

#---------------------------------------------------------------------------------
# automatically build a list of object files for our project
#---------------------------------------------------------------------------------
CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
sFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.S)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.ttf) \
					$(patsubst %.lang,%.mo,$(wildcard $(dir)/*.lang)) $(wildcard $(dir)/*.png) \
					$(wildcard $(dir)/*.ogg) $(wildcard $(dir)/*.pcm) \
					$(patsubst %.glsl,%.dksh,$(wildcard $(dir)/*.glsl))))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
	export LD	:=	$(CC)
else
	export LD	:=	$(CXX)
endif

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES_SOURCES := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(sFILES:.s=.o) $(SFILES:.S=.o)
export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES := $(addsuffix .h,$(subst .,_,$(BINFILES)))

#---------------------------------------------------------------------------------
# build a list of include paths
#---------------------------------------------------------------------------------
export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
				$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
				-I$(CURDIR)/$(BUILD)

#---------------------------------------------------------------------------------
# build a list of library paths
#---------------------------------------------------------------------------------
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export BUILD_EXEFS_SRC := $(TOPDIR)/$(EXEFS_SRC)

.PHONY: $(BUILD) clean

#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@[ -d $(TARGETDIR) ] || mkdir -p $(TARGETDIR)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/make/switch.mk

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).nro $(OUTPUT).nacp $(OUTPUT).elf

#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
all	:	$(OUTPUT).nro

$(OUTPUT).nro	:	$(OUTPUT).elf $(OUTPUT).nacp

$(OUTPUT).elf	:	$(OFILES)

$(OFILES_SOURCES) : $(HFILES)

NROFLAGS	+=	--icon=$(APP_ICON) --nacp=$(OUTPUT).nacp

#---------------------------------------------------------------------------------
# This rule links in binary data with .ttf, .png, .ogg, .pcm and shader extensions
#---------------------------------------------------------------------------------
%.ttf.o %_ttf.h : %.ttf
	@echo $(notdir $<)
	@$(bin2o)

# The language files are compiled to message catalogs (GNU gettext .mo) and the catalogs are linked in: GuiTextTranslator
# reads one where it lies. Needs msgfmt (GNU gettext). msgfmt writes nothing for a .lang with no translation in it, so
# English has no .lang file: it is the text in the program, and needs no catalog.
.SECONDARY: $(filter %.mo,$(BINFILES)) $(filter %.dksh,$(BINFILES))

%.mo : %.lang
	@echo msgfmt $(notdir $<)
	@command -v msgfmt >/dev/null 2>&1 || { echo "msgfmt (GNU gettext) is required to build the language files"; exit 1; }
	@{ grep -q 'charset=' $< || printf 'msgid ""\nmsgstr "Content-Type: text/plain; charset=UTF-8\\n"\n\n'; tr -d '\r' < $<; } | msgfmt --no-hash -o $@ -
	@test -f $@ || { echo "$(notdir $<) has no translations, so there is nothing to compile: remove it"; exit 1; }

%.mo.o %_mo.h : %.mo
	@echo $(notdir $<)
	@$(bin2o)

%.png.o %_png.h : %.png
	@echo $(notdir $<)
	@$(bin2o)

%.ogg.o %_ogg.h : %.ogg
	@echo $(notdir $<)
	@$(bin2o)

%.pcm.o %_pcm.h : %.pcm
	@echo $(notdir $<)
	@$(bin2o)

#---------------------------------------------------------------------------------
# deko3d shaders: GLSL compiled by uam, the stage is taken from the file name
# (name_vsh.glsl is a vertex shader, name_fsh.glsl a fragment shader)
#---------------------------------------------------------------------------------
%_vsh.dksh : %_vsh.glsl
	@echo {vert} $(notdir $<)
	@uam -s vert -o $@ $<

%_fsh.dksh : %_fsh.glsl
	@echo {frag} $(notdir $<)
	@uam -s frag -o $@ $<

%.dksh.o %_dksh.h : %.dksh
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
