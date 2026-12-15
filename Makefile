#---------------------------------------------------------------------------------
# Build do port para o 3DS (devkitARM + libctru). Docs/02_Build.md.
#
# Não usa o Makefile modelo do devkitPro: ele monta os caminhos com $(CURDIR), e o caminho do projeto tem
# espaço, o que o make não aceita. Aqui tudo é relativo à pasta deste Makefile.
#
# Uso: build3ds.bat (monta o build/romfs com o Python do Windows e chama este make no msys2 do devkitPro)
#      ou, no shell do devkitPro, depois do romfs pronto: make / make clean
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITARM)),)
$(error "Defina DEVKITARM (o shell do devkitPro já define)")
endif
include $(DEVKITARM)/base_tools

TARGET      := VirtuousSpeedway3D
BUILD       := build/3ds
ROMFS       := build/romfs
SOURCES     := source source/sim source/assets source/render source/debug source/audio source/flow
CTRULIB     := $(DEVKITPRO)/libctru

#Os textos do ícone (.smdh) do .3dsx, que o Homebrew Launcher mostra: o nome, a descrição e o autor. O .cia tem um
#.smdh próprio (tools/build.py), com o nome também no lugar da descrição, porque o menu HOME mostra a descrição como
#nome do jogo; o nome curto (VS3D) fica no Title do VirtuousSpeedway3D.rsf.
APP_TITLE       := Virtuous Speedway 3D
#Curta: o SMDH aceita 128 caracteres, mas a de 127 aparecia com lixo no fim no Homebrew Launcher.
APP_DESCRIPTION := Unofficial fan port of Virtua Racing Deluxe (32X)
APP_AUTHOR      := Airrel
#O ícone do Homebrew Launcher (48x48): Logo/Icon.png reduzido (Logo/Icon48.png).
APP_ICON        := Logo/Icon48.png

ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
#-fwrapv: estouro de int definido, como no C# e no 68000 (source/sim/cs.h)
CFLAGS   := -g -Wall -O2 -mword-relocations -ffunction-sections -fwrapv $(ARCH) -D__3DS__ \
            $(foreach d,$(SOURCES),-I$(d)) -I$(CTRULIB)/include
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
LDFLAGS  := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(BUILD)/$(TARGET).map
LIBS     := -L$(CTRULIB)/lib -lcitro3d -lctru -lm

CPPFILES := $(foreach d,$(SOURCES),$(wildcard $(d)/*.cpp))
OFILES   := $(patsubst %.cpp,$(BUILD)/%.o,$(CPPFILES))
DEPENDS  := $(OFILES:.o=.d)

#Shaders do PICA200: source/shaders/<nome>.v.pica -> picasso -> <nome>.shbin -> bin2s, que gera o
#objeto e o cabeçalho <nome>_shbin.h (símbolos <nome>_shbin e <nome>_shbin_size).
SHADERDIR := $(BUILD)/shaders
PICAFILES := $(wildcard source/shaders/*.v.pica)
SHBIN_O   := $(patsubst source/shaders/%.v.pica,$(SHADERDIR)/%_shbin.o,$(PICAFILES))
SHBIN_H   := $(SHBIN_O:.o=.h)
CXXFLAGS  += -I$(SHADERDIR)

.PHONY: all clean
all: build/$(TARGET).3dsx

$(SHADERDIR)/%.shbin: source/shaders/%.v.pica
	@mkdir -p $(dir $@)
	@echo $<
	@picasso -o $@ $<

$(SHADERDIR)/%_shbin.o $(SHADERDIR)/%_shbin.h: $(SHADERDIR)/%.shbin
	@bin2s -a 4 -H $(SHADERDIR)/$*_shbin.h $< | $(AS) -o $(SHADERDIR)/$*_shbin.o

#Os .cpp só compilam depois dos cabeçalhos dos shaders existirem.
$(OFILES): | $(SHBIN_H)

$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@echo $<
	@$(CXX) -MMD -MP $(CXXFLAGS) -c $< -o $@

#A versão no console (VrVersion, main.cpp): o número do arquivo VERSION mais a data e hora do link, gerados de novo a
#cada link.
VERSION := $(strip $(shell cat VERSION))

build/$(TARGET).elf: $(OFILES) $(SHBIN_O) VERSION
	@echo linking $(notdir $@) $(VERSION)
	@printf 'extern const char* const VrVersion = "%s (%s)";\n' "$(VERSION)" "$$(date '+%Y-%m-%d %H:%M')" > $(BUILD)/version.cpp
	@$(CXX) $(CXXFLAGS) -c $(BUILD)/version.cpp -o $(BUILD)/version.o
	@$(CXX) $(LDFLAGS) $(OFILES) $(BUILD)/version.o $(SHBIN_O) $(LIBS) -o $@

build/$(TARGET).smdh: Makefile $(APP_ICON)
	@smdhtool --create "$(APP_TITLE)" "$(APP_DESCRIPTION)" "$(APP_AUTHOR)" $(APP_ICON) $@

#O .cia (cia = yes no build.ini) não é feito aqui: o tools/build.py o monta com o makerom, que é um programa do
#Windows.

#O .3dsx refaz quando qualquer arquivo do romfs muda (os conversores só regravam o que mudou).
ROMFS_FILES := $(shell find $(ROMFS) -type f 2>/dev/null)

build/$(TARGET).3dsx: build/$(TARGET).elf build/$(TARGET).smdh $(ROMFS_FILES)
	@test -d $(ROMFS) || (echo "falta $(ROMFS): rode build3ds.bat" && false)
	@3dsxtool $< $@ --smdh=build/$(TARGET).smdh --romfs=$(ROMFS)
	@echo built ... $(notdir $@)

clean:
	@rm -rf $(BUILD) build/$(TARGET).elf build/$(TARGET).smdh build/$(TARGET).3dsx build/$(TARGET).cia \
	       build/$(TARGET)_cia.smdh build/banner.wav build/banner.bnr

-include $(DEPENDS)
