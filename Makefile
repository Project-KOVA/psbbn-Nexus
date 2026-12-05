# psbbn-Nexus
# Copyright (C) 2026 Danny Nunez (dnunezx)

OUT := build
UI := ui/appearance
MIPS_PREFIX ?= mipsel-linux-gnu-
MIPS_CFLAGS := -std=gnu99 -O2 -march=r5900 -msingle-float -mabi=32 -mno-abicalls \
    -fno-pic -fno-pie -fno-builtin -ffreestanding -fno-tree-loop-distribute-patterns \
    -fno-stack-protector -G0 -Wall -Wextra -Werror
DASHBOARD_FLAGS := -DNEXUS_FAVORITES_PREVIEW=1 -DNEXUS_OPL_PREVIEW=1 \
    -DNEXUS_LIBRARY_PREVIEW=1 -DNEXUS_PS1_PREVIEW=1 -DNEXUS_OEM_GAME_SETTINGS=1 \
    -DNEXUS_APPS_PREVIEW=1 -DNEXUS_NAVIGATOR_SHUTDOWN=1 -DNEXUS_LOGO_EFFECTS=2
# Enable these for images containing the music and card workers.
NEXUS_MUSIC_REFRESH ?= 0
NEXUS_STOCK_REFRESH ?= 0
NEXUS_VMC_CONSOLE ?= 0
DASHBOARD_FLAGS += -DNEXUS_MUSIC_REFRESH=$(NEXUS_MUSIC_REFRESH) -DNEXUS_VMC_CONSOLE=$(NEXUS_VMC_CONSOLE)
ifeq ($(NEXUS_STOCK_REFRESH),1)
ifneq ($(NEXUS_MUSIC_REFRESH),1)
$(error NEXUS_STOCK_REFRESH requires NEXUS_MUSIC_REFRESH=1)
endif
DASHBOARD_FLAGS += -DNEXUS_STOCK_REFRESH=1
$(OUT)/collection_call.o: MIPS_ASFLAGS += --defsym NX_STOCK_REFRESH=1
endif
STORAGE := block catalog collection_provider exfat iso launch layout scanner
STORAGE_OBJECTS := $(addprefix $(OUT)/,$(addsuffix .o,$(STORAGE)))

.PHONY: all dashboard
all: $(OUT)/libnexus.a
dashboard: $(OUT)/collection.elf $(OUT)/wallpaper.elf

$(OUT):
	mkdir -p $@

$(OUT)/libnexus.a: $(STORAGE_OBJECTS)
	$(AR) rcs $@ $^

$(OUT)/%.o: src/discovery/%.c $(wildcard include/*.h) | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Iinclude -c $< -o $@

$(OUT)/collection_modes.o $(OUT)/collection_action_modules.o: MIPS_CFLAGS += $(DASHBOARD_FLAGS)
$(OUT)/collection_modes.o: $(UI)/collection_modes.c $(wildcard $(UI)/*.inc) $(wildcard include/*.h)
$(OUT)/paired_wallpapers_v3.o: $(UI)/paired_wallpapers_v3.c $(UI)/paired_wallpapers_v2.c $(UI)/paired_wallpapers.c $(UI)/paired_addresses.h
$(OUT)/wallpaper_call.o: $(UI)/wallpaper_call.S $(UI)/wallpaper_addresses.inc

$(OUT)/%.o: $(UI)/%.c | $(OUT)
	$(MIPS_PREFIX)gcc $(MIPS_CFLAGS) -c $< -o $@

$(OUT)/%.o: $(UI)/%.S | $(OUT)
	$(MIPS_PREFIX)as $(MIPS_ASFLAGS) -march=r5900 -msingle-float -I $(UI) -o $@ $<

$(OUT)/icon-reuse.o: src/browse/icon_reuse.c | $(OUT)
	$(MIPS_PREFIX)gcc $(MIPS_CFLAGS) -c $< -o $@

$(OUT)/icon-reuse-entry.o: src/browse/icon_reuse.S | $(OUT)
	$(MIPS_PREFIX)as -march=r5900 -msingle-float -o $@ $<

$(OUT)/collection.elf: $(OUT)/collection_modes.o $(OUT)/collection_action_modules.o $(OUT)/collection_call.o $(OUT)/icon-reuse.o $(OUT)/icon-reuse-entry.o $(UI)/collection-view.ld
	$(MIPS_PREFIX)ld -T $(lastword $^) -o $@ $(filter %.o,$^)

$(OUT)/wallpaper.elf: $(OUT)/paired_wallpapers_v3.o $(OUT)/wallpaper_call.o $(UI)/paired.ld
	$(MIPS_PREFIX)ld -T $(lastword $^) -o $@ $(filter %.o,$^)
