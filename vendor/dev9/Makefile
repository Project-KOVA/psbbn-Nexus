IOP_BIN = ../../build/nexus_dev9.irx
IOP_OBJS = ps2dev9.o imports.o exports.o
IOP_SRC_DIR = src/
IOP_INC_DIR = include/
IOP_OBJS_DIR = ../../build/dev9/
IOP_CFLAGS = -Isrc -I../common -DDEV9_SKIP_SMAP_INIT=1 -DDEV9_GAMESTAR_WORKAROUND=1 -DDEV9_PSX_SUPPORT=1
.DEFAULT_GOAL := all
all: $(IOP_BIN)
include $(PS2SDK)/Defs.make
include $(PS2SDK)/samples/Makefile.iopglobal
IOP_CFLAGS := -Iinclude -Isrc -I../common $(IOP_CFLAGS)
