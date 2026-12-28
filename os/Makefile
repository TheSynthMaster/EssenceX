#
# EssenceX v0.6 - InfeKt-FM1 Synth Engine + Virus-Style 800x480 Touch UI
#
CIRCLEHOME = ../external/circle
INFEKT_ENG = ../external/InfeKt-FM1/firmware/cleaner/engine

OBJS	= main.o kernel.o ui.o i18n.o help.o edit_ctx.o seq.o drums.o song.o \
	  $(INFEKT_ENG)/synth.o \
	  $(INFEKT_ENG)/sy_voice.o \
	  $(INFEKT_ENG)/sy_tables.o \
	  $(INFEKT_ENG)/sy_fx.o \
	  $(INFEKT_ENG)/sy_waves.o \
	  $(INFEKT_ENG)/sy_dist_tab.o \
	  $(INFEKT_ENG)/sy_arp_tab.o \
	  $(INFEKT_ENG)/sy_hyb_lfow.o \
	  $(INFEKT_ENG)/sy_cln_rv.o

CFLAGS += -I$(INFEKT_ENG) -I../external/InfeKt-FM1/firmware/cleaner/fm1 -DSY_MAX_VOICES=40 -DPOLY_LOAD=0 -ffp-contract=off
CPPFLAGS += -I$(INFEKT_ENG) -I../external/InfeKt-FM1/firmware/cleaner/fm1 -DSY_MAX_VOICES=40 -DPOLY_LOAD=0 -ffp-contract=off
LDFLAGS += --wrap=_ZN17CUSBDeviceFactory9GetDeviceEP12CUSBFunctionP7CString

LIBS	= $(CIRCLEHOME)/lib/sound/libsound.a \
	  $(CIRCLEHOME)/addon/SDCard/libsdcard.a \
	  $(CIRCLEHOME)/lib/usb/libusb.a \
	  $(CIRCLEHOME)/lib/input/libinput.a \
	  $(CIRCLEHOME)/lib/fs/fat/libfatfs.a \
	  $(CIRCLEHOME)/lib/fs/libfs.a \
	  $(CIRCLEHOME)/lib/sched/libsched.a \
	  $(CIRCLEHOME)/lib/libcircle.a

include $(CIRCLEHOME)/Rules.mk

-include $(DEPS)
