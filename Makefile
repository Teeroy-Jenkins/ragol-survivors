# Xbox build (nxdk). Run through build.sh, which sets PROJ and NXDK_DIR (tools/env.sh).
$(if $(and $(PROJ),$(NXDK_DIR)),,$(error run build.sh instead of make))
XBE_TITLE = Ragol Survivors
OUTPUT_DIR = $(PROJ)/bin
GEN_XISO = RagolSurvivors.iso
SRCS = $(PROJ)/src/main.c $(PROJ)/src/audio.c $(PROJ)/src/gfx.c $(PROJ)/src/data.c $(PROJ)/src/game.c $(PROJ)/src/menus.c $(PROJ)/src/recipes.c $(PROJ)/src/pssp.c \
       $(PROJ)/src/xgpu.c $(PROJ)/src/xbox_video.c $(PROJ)/src/rgpu.c $(PROJ)/src/pbkit_local.c
# GPU shaders (src/xgpu.c); pbkit_local.c = nxdk's pbkit.c + pb_target_surface (GPU drawing); xbox_video.c = nxdk's hal video.c with one change (see its top)
SHADER_OBJS = $(PROJ)/src/present_vs.inl $(PROJ)/src/present_ps.inl $(PROJ)/src/rg_vs.inl $(PROJ)/src/rg_ps.inl
NXDK_SDL = y
CFLAGS += -O2 -Wall -Wno-unused-function -I$(NXDK_DIR)/lib/pbkit $(XDEFS)

include $(NXDK_DIR)/Makefile

# a changed header recompiles everything: the .d files name C:/..., make knows the same files as /c/..., so they never match
$(OBJS): $(wildcard $(PROJ)/src/*.h)

# copy the generated sprite atlas (if present) next to default.xbe
ASSET_FILES := $(wildcard $(PROJ)/assets/*.dat $(PROJ)/assets/ground_*.bmp $(PROJ)/assets/arena_*.bmp $(PROJ)/assets/*.adx)
TARGET += $(OUTPUT_DIR)/assets/.stamp
$(GEN_XISO): $(OUTPUT_DIR)/assets/.stamp
# SPRITE_PACKS=1: the ISO's sprites.dat is split into a core + spk_*.dat packs (tools/spritesplit.js, byte copy,
# checked after the split; GPU_DRAFT.md stage 2 memory; on since 2026-12-18, user approved). The PC build and assets/ keep the whole file.
SPRITE_PACKS ?= 1
ifneq ($(shell cat $(OUTPUT_DIR)/assets/.stamp 2>/dev/null),$(SPRITE_PACKS))
.PHONY: $(OUTPUT_DIR)/assets/.stamp
endif
$(OUTPUT_DIR)/assets/.stamp: $(ASSET_FILES) $(PROJ)/tools/spritesplit.js | $(OUTPUT_DIR)
	@mkdir -p $(OUTPUT_DIR)/assets
	@rm -f $(OUTPUT_DIR)/assets/spk_*.dat
	$(if $(ASSET_FILES),cp $(ASSET_FILES) $(OUTPUT_DIR)/assets/,true)
	$(if $(filter 1,$(SPRITE_PACKS)),"/c/Program Files/nodejs/node.exe" $(PROJ)/tools/spritesplit.js $(PROJ)/assets/sprites.dat $(OUTPUT_DIR)/assets && "/c/Program Files/nodejs/node.exe" $(PROJ)/tools/spritesplit.js --check $(PROJ)/assets/sprites.dat $(OUTPUT_DIR)/assets,true)
	@echo $(SPRITE_PACKS) > $@
