# Keep one app and the same generated configuration for both source trees.
IPCS_SRC ?= $(abspath $(CURDIR)/../../../../../../../src/ipcs_new_stub)
IPCS_DRIVER_DIR ?= .
IPCS_EXTRA_CFLAGS ?=
PLATFORM_FLAVOR ?= c1
TARGET ?= stub_test
BUILD := build
CONFIG := ../config/output
CORE := $(abspath $(IPCS_SRC))/ipcs_cores/mpu
UIO := $(abspath $(IPCS_SRC))/mpu/os_uio
UIO_LIB := $(UIO)/libipc-shm.a
INCLUDES := -I$(CONFIG)/include -I$(CORE) -I$(UIO) -Icompat
OBJECTS := $(BUILD)/main.o $(BUILD)/ipcs_Ip_Cfg.o

ifeq ($(origin CC),default)
CC := $(CROSS_COMPILE)gcc
endif
ifeq ($(origin CXX),default)
CXX := $(CROSS_COMPILE)g++
endif
ifeq ($(origin AR),default)
AR := $(CROSS_COMPILE)ar
endif

.PHONY: all clean FORCE
all: $(BUILD)/$(TARGET)

# Rebuild the small test on every invocation: the selected headers, toolchain
# and embedded module path may all change without touching the application.
$(BUILD)/$(TARGET): $(OBJECTS) $(UIO_LIB)
	$(CXX) $(LDFLAGS) -o $@ $^ -pthread -lrt $(LDLIBS)

$(BUILD):
	mkdir -p $@

$(BUILD)/main.o: main.cpp $(CONFIG)/include/ipcs_Ip_Cfg.h FORCE | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCLUDES) $(CXXFLAGS) -std=c++11 -Wall -Wextra -pthread -c $< -o $@

$(BUILD)/ipcs_Ip_Cfg.o: $(CONFIG)/src/ipcs_Ip_Cfg.c $(CONFIG)/include/ipcs_Ip_Cfg.h FORCE | $(BUILD)
	$(CC) $(CPPFLAGS) $(INCLUDES) $(CFLAGS) -std=c11 -Wall -Wextra -c $< -o $@

$(UIO_LIB): FORCE
	$(MAKE) -B -C "$(UIO)" libipc-shm.a CC="$(CC)" AR="$(AR)" CROSS_COMPILE="$(CROSS_COMPILE)" \
	    PLATFORM_FLAVOR="$(PLATFORM_FLAVOR)" IPCF_OS=uio \
	    IPC_UIO_MODULE_DIR="$(IPCS_DRIVER_DIR)" EXTRA_CFLAGS="$(IPCS_EXTRA_CFLAGS)"

clean:
	$(RM) $(OBJECTS) $(BUILD)/$(TARGET)
