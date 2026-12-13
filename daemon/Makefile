# yeetmoused: the userspace daemon. It links the shared engine from core/ and
# driver/ (the same objects the kernel module and the tests compile) plus
# libevdev for the evdev and uinput plumbing.
CC ?= cc

include ../version.mk

CFLAGS = -O2 -std=gnu11 -Wall -Wextra -funsigned-char -DYEETMOUSE_VERSION=\"$(YEETMOUSE_VERSION)\" \
	$(shell pkg-config --cflags libevdev) -I ..
LDFLAGS = $(shell pkg-config --libs libevdev)

BUILD = build

OBJS = $(BUILD)/yeetmoused.o $(BUILD)/devices.o $(BUILD)/packet.o $(BUILD)/log.o \
	$(BUILD)/yeetcore.o $(BUILD)/params.o $(BUILD)/accel_modes.o $(BUILD)/profile_table.o

vpath %.c . ../core ../driver

yeetmoused: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $(BUILD)

.PHONY: all clean
all: yeetmoused

clean:
	rm -rf $(BUILD) yeetmoused