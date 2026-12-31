# nx_connection.cpp on its own: make OUT=<folder with no spaces>. Needs switch-dev, switch-mbedtls.
OUT ?= build
CXX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-g++
ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
INC := -I$(DEVKITPRO)/libnx/include -I$(DEVKITPRO)/portlibs/switch/include
CXXFLAGS := -std=gnu++20 -O2 -g -Wall -ffunction-sections $(ARCH) -D__SWITCH__ $(INC)
LDFLAGS := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -L$(DEVKITPRO)/libnx/lib -L$(DEVKITPRO)/portlibs/switch/lib
LIBS := -lmbedtls -lmbedx509 -lmbedcrypto -lnx

$(OUT)/connecttest.nro: $(OUT)/connecttest.elf
	$(DEVKITPRO)/tools/bin/elf2nro $< $@

$(OUT)/connecttest.elf: main.cpp ../../nx_connection.cpp ../../nx_connection.h
	mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) main.cpp ../../nx_connection.cpp $(LDFLAGS) $(LIBS) -o $@
