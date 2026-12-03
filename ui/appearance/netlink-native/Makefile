NEXUS_ROOT ?= ../../..
EE_BIN = /out/NetLink.elf
EE_OBJS = /out/main.o /out/browser.o /out/disc.o /out/favorites.o /out/iso.o /out/assets.o
EE_OBJS += /out/network.o /out/request.o /out/report.o /out/dev9_irx.o /out/netman_irx.o /out/smap_irx.o
EE_INCS = -I/out -I$(NEXUS_ROOT)/include -I$(PS2DEV)/gsKit/include -I$(PS2SDK)/ports/include
EE_LDFLAGS = -L$(PS2DEV)/gsKit/lib -L$(PS2SDK)/ports/lib
EE_LIBS = -lgskit -ldmakit -lpad -lmc -lz -lm -lnetman -lps2ip -lpatches
EE_WARNFLAGS = -Wall -Wextra -Werror
.DEFAULT_GOAL := all
include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
all: $(EE_BIN)
/out/disc.o: disc.c browser.h $(NEXUS_ROOT)/include/nexus_catalog.h
	$(EE_C_COMPILE) -c $< -o $@
/out/iso.o: $(NEXUS_ROOT)/src/discovery/iso.c $(NEXUS_ROOT)/include/nexus_catalog.h
	$(EE_C_COMPILE) -c $< -o $@
/out/favorites.o: favorites.c favorites.h
	$(EE_C_COMPILE) -c $< -o $@
/out/browser.o: browser.c browser.h favorites.h /out/boards.h
	$(EE_C_COMPILE) -c $< -o $@
/out/main.o: main.c browser.h
	$(EE_C_COMPILE) -c $< -o $@
/out/assets.o: assets.S /out/boards.z /out/ring.rgba
	$(EE_CC) -c $< -o $@
/out/browser.o: activity.h /out/baseline.h /out/glyphs.h
/out/main.o: activity.h
/out/%.o: %.c activity.h
	$(EE_C_COMPILE) -c $< -o $@
/out/dev9_irx.c: $(PS2SDK)/iop/irx/ps2dev9.irx
	bin2c $< $@ dev9_irx
/out/%_irx.c: $(PS2SDK)/iop/irx/%.irx
	bin2c $< $@ $*_irx
/out/%_irx.o: /out/%_irx.c
	$(EE_C_COMPILE) -c $< -o $@
