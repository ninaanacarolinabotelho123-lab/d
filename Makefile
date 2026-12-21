EE_BIN = together.elf
EE_OBJS = main.o qrcodegen.o irx_usbd.o irx_bdm.o irx_bdmfs_fatfs.o irx_usbmass_bd.o irx_ps2dev9.o irx_ata_bd.o
GSKIT ?= $(PS2DEV)/gsKit
EE_INCS += -I$(GSKIT)/include
EE_LDFLAGS += -L$(GSKIT)/lib
EE_LIBS += -lgskit -ldmakit -lmc -lpad -lpatches -lcdvd -lm -lc -lkernel
EE_CFLAGS += $(EXTRA_CFLAGS)

all: $(EE_BIN)

clean:
	rm -f $(EE_BIN) $(EE_OBJS)

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
