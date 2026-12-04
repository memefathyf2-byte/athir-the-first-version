TARGET = athir
OBJS = src/main.o
INCDIR =
CFLAGS = -O2 -G0 -Wall -I.
CXXFLAGS = $(CFLAGS) -fno-exceptions
ASFLAGS = $(CFLAGS)
PSPSDK = $(shell psp-config --pspsdk-path)
LIBS = -lpspgum -lpspgu -lm

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = ATHIR: THE FIRST NIGHT

include $(PSPSDK)/lib/build.mak
