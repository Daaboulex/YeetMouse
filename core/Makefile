# The userspace engine: the shared fixed-point math (driver/accel_modes.c and
# driver/profile_table.c, compiled without any kernel header) plus the runtime
# in this folder. Tools that are not part of the daemon or the tests link this
# archive; see tools/bench for its use in the pipeline benchmark.
CC ?= cc
AR ?= ar

CFLAGS = -O2 -std=gnu11 -Wall -Wextra -funsigned-char -I ..
BUILD = build

OBJS = $(BUILD)/yeetcore.o $(BUILD)/params.o $(BUILD)/accel_modes.o $(BUILD)/profile_table.o

vpath %.c . ../driver

libyeetcore.a: $(OBJS)
	$(AR) rcs $@ $(OBJS)

$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $(BUILD)

.PHONY: all clean
all: libyeetcore.a

clean:
	rm -rf $(BUILD) libyeetcore.a