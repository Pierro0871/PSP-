TARGET = probe
OBJS = src/main.o src/gfx.o src/ui.o src/audio.o src/util.o src/library.o src/journal.o src/trace.o src/paroles.o src/gps.o src/diag.o src/map.o src/route.o src/cover.o
CFLAGS = -O2 -G0 -Wall -Wno-misleading-indentation -Wno-unused-const-variable -Wno-unused-variable -Wno-unused-function -Wno-parentheses
LIBS = -lpspgu -lpspaudio -lpsprtc -lpsppower -lpsputility -lpspusb -lpspusbgps -lm
BUILD_PRX = 1
# signe l'appli : sans cela, une PSP sans custom firmware actif annonce des donnees endommagees
ENCRYPT = 1
PSP_FW_VERSION = 600
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = PROBE
PSP_EBOOT_ICON = ICON0.PNG
PSP_EBOOT_PIC1 = PIC1.PNG
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
