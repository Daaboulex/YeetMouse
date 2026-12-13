CXX ?= g++
CC ?= gcc
PKG_CONFIG ?= pkg-config

SYSTEMD_CFLAGS := $(shell $(PKG_CONFIG) --cflags libsystemd 2>/dev/null)
SYSTEMD_LIBS := $(shell $(PKG_CONFIG) --libs libsystemd 2>/dev/null)

CXXFLAGS = -O2 -Wall -Wextra -pedantic -std=c++17 -isystem ../gui/External -MMD -MP -DTEST_ENV -I .. $(SYSTEMD_CFLAGS)
CFLAGS = -O2 -Wall -Wextra -Wsign-compare -DTEST_ENV -funsigned-char -I .. -MMD -MP

GUI_SRC = ConfigHelper DriverBackend DriverHelper CustomCurve FunctionHelper RawAccel ImGuiStubs Profiles

OBJ = yeetmouse-tray.o $(GUI_SRC:%=gui_%.o) driver_accel_modes.o driver_profile_table.o

default: all
all: check_deps yeetmouse-tray

check_deps:
	@command -v $(PKG_CONFIG) >/dev/null 2>&1 || { \
		echo "Missing dependency: pkg-config"; \
		exit 1; \
	}
	@$(PKG_CONFIG) --exists libsystemd || { \
		echo "Missing dependency: libsystemd development files"; \
		exit 1; \
	}

yeetmouse-tray.o: yeetmouse-tray.cpp TrayModel.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

gui_%.o: ../gui/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

driver_%.o: ../driver/%.c
	$(CC) $(CFLAGS) -c $< -o $@

yeetmouse-tray: $(OBJ)
	$(CXX) $(CXXFLAGS) -o yeetmouse-tray $(OBJ) $(SYSTEMD_LIBS)

.PHONY: all check_deps clean

clean:
	rm -f $(OBJ) $(OBJ:.o=.d) yeetmouse-tray

-include $(OBJ:.o=.d)
