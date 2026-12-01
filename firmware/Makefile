#
# Makefile for the Enginornium firmware image
#
# Use scripts/build.sh from the repo root; it configures and builds Circle
# and the driver libraries for the selected Raspberry Pi model first.
#

CIRCLEHOME ?= ../extern/circle
LIBSHOME   ?= ../libs

OBJS	= main.o kernel.o controls.o canvas.o midiparser.o midirouter.o midioutputs.o \
	  eventlog.o sdlog.o netlog.o \
	  usbmidiport.o

INCLUDE	+= -I $(LIBSHOME)/circle-cs4270/include \
	   -I $(LIBSHOME)/circle-ssd1322/include

LIBS	= $(LIBSHOME)/circle-cs4270/libcs4270.a \
	  $(LIBSHOME)/circle-ssd1322/libssd1322.a \
	  $(CIRCLEHOME)/addon/fatfs/libfatfs.a \
	  $(CIRCLEHOME)/addon/SDCard/libsdcard.a \
	  $(CIRCLEHOME)/lib/usb/libusb.a \
	  $(CIRCLEHOME)/lib/input/libinput.a \
	  $(CIRCLEHOME)/lib/fs/libfs.a \
	  $(CIRCLEHOME)/lib/sound/libsound.a \
	  $(CIRCLEHOME)/lib/net/libnet.a \
	  $(CIRCLEHOME)/lib/sched/libsched.a \
	  $(CIRCLEHOME)/lib/libcircle.a

include $(CIRCLEHOME)/Rules.mk

-include $(DEPS)
