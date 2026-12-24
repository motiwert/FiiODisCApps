ifeq ($(OS),Windows_NT)
$(error 工具链是 Linux 二进制，Windows 下请改用 WSL 编译，详见 README 的 Windows 用户一节)
endif

SDK_ROOT := ../..
THIRD_PARTY := $(SDK_ROOT)/third_party

# SDK 自带的工具链优先，缺失时回落到 PATH 里的同名前缀
TOOLCHAIN := $(SDK_ROOT)/toolchain/bin/mips-linux-gnu-
ifeq ($(wildcard $(TOOLCHAIN)gcc),)
CROSS_COMPILE ?= mips-linux-gnu-
else
CROSS_COMPILE ?= $(TOOLCHAIN)
endif
CC := $(CROSS_COMPILE)gcc

LVGL ?= $(THIRD_PARTY)/lvgl
FREETYPE ?= $(THIRD_PARTY)/freetype
LV_DRIVERS ?= $(THIRD_PARTY)/lv_drivers
TINYALSA ?= $(THIRD_PARTY)/tinyalsa
DISC_HW ?= $(SDK_ROOT)
FIIO_DECODER ?= $(THIRD_PARTY)/fiio_decoder

CPPFLAGS += -I$(LVGL)/include -I$(LVGL)/include/lvgl/src
CPPFLAGS += -I$(FREETYPE)/include/freetype2
CPPFLAGS += -I$(LV_DRIVERS) -I$(LV_DRIVERS)/display -I$(LV_DRIVERS)/indev
CPPFLAGS += -I$(TINYALSA)/include/tinyalsa
CPPFLAGS += -I$(DISC_HW)/include -I$(FIIO_DECODER)/include
CPPFLAGS += -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE
CPPFLAGS += -DMAKE_SCREEN_RESOLUTION=2 -DMAKE_FBIO_WAITFORVSYNC -DLV_MAKE_BY_MIPS
CFLAGS += -O2 -Wall -Wextra -Werror -pthread -MMD -MP
LDLIBS += -pthread -lm -ldl

# 固件用的动态加载器是 nan2008 版，产物与原厂一样保持非 PIE
DYNAMIC_LINKER ?= /lib/ld-linux-mipsn8.so.1
LDFLAGS += -no-pie -Wl,--dynamic-linker=$(DYNAMIC_LINKER)

TARGET := build/trainer
PACKAGE_DIR := build/tfcard/apps/trainer
EXPORT_DEPS ?= ../../../../dist/export-deps
CXX_EXTRA := $(EXPORT_DEPS)/toolchain/usr
CXX_LIB := $(EXPORT_DEPS)/runtime/libstdc++.so.6
GCC_RUNTIME := $(EXPORT_DEPS)/runtime/libgcc_s.so.1
CXX_FLAGS := -B$(CXX_EXTRA)/lib/gcc-cross/mipsel-linux-gnu/8/ -isystem $(CXX_EXTRA)/mipsel-linux-gnu/include/c++/8 -isystem $(CXX_EXTRA)/mipsel-linux-gnu/include/c++/8/mipsel-linux-gnu
NAN2008_FLAGS := -mnan=2008 -isystem $(EXPORT_DEPS)/nan2008-headers
LAME_LIB := $(EXPORT_DEPS)/libmp3lame.so.0
HQ_LIB := build/libtrainerhq.so
OBJECTS := build/export_path.o build/export_loader.o build/radio_ui.o build/hebrew_14.o build/hebrew_20.o build/main.o build/music.o build/audio_out.o build/fbdev.o build/evdev.o

DISC_HW_LIB := $(DISC_HW)/lib/libdisc_hw.so.1
TINYALSA_LIB := $(TINYALSA)/lib/libtinyalsa.so
LIBS := $(LVGL)/lib/liblvgl.a $(FREETYPE)/lib/libfreetype.a $(DISC_HW_LIB) $(TINYALSA_LIB)

.PHONY: all package clean

all: $(TARGET) $(HQ_LIB)

package: $(TARGET) $(HQ_LIB) app.json icon.png $(LAME_LIB)
	mkdir -p $(PACKAGE_DIR)
	install -m 0755 $(TARGET) $(PACKAGE_DIR)/trainer
	install -m 0755 $(DISC_HW_LIB) $(PACKAGE_DIR)/libdisc_hw.so.1
	install -m 0755 $(LAME_LIB) $(PACKAGE_DIR)/libmp3lame.so.0
	install -m 0755 $(HQ_LIB) $(PACKAGE_DIR)/libtrainerhq.so
	install -m 0644 app.json $(PACKAGE_DIR)/app.json
	install -m 0644 disc-demo.sh $(PACKAGE_DIR)/disc-demo.sh
	install -m 0644 icon.png $(PACKAGE_DIR)/icon.png
	install -m 0644 Noto-LICENSE.txt $(PACKAGE_DIR)/Noto-LICENSE.txt
	cp -R notices $(PACKAGE_DIR)/

$(TARGET): $(OBJECTS) $(LIBS) Makefile
	$(CC) $(LDFLAGS) -Wl,-rpath,'$$ORIGIN' $(OBJECTS) $(LIBS) $(LDLIBS) -o $@

$(HQ_LIB): build/export_hq.o build/export_path_pic.o $(CXX_LIB) $(GCC_RUNTIME) Makefile
	# Use real NaN2008 objects; do not link legacy-NaN SDK crt objects.
	# GCC's unwind tables are discoverable through PT_GNU_EH_FRAME.
	$(CC) -mnan=2008 -nostartfiles -nodefaultlibs -shared -Wl,--eh-frame-hdr -Wl,-soname,libtrainerhq.so -Wl,-rpath,'$$ORIGIN' -Wl,--no-undefined build/export_hq.o build/export_path_pic.o $(CXX_LIB) $(GCC_RUNTIME) -l:libdl.so.2 -l:libm.so.6 -l:libpthread.so.0 -l:libc.so.6 -o $@
	readelf -h $@ | grep -q nan2008

build/export_hq.o: export_hq.cpp $(CXX_LIB) | build
	$(CC) $(CPPFLAGS) $(CXX_FLAGS) $(NAN2008_FLAGS) -std=c++11 -O2 -fPIC -fexceptions -pthread -MMD -MP -c $< -o $@

build/export_path_pic.o: export_path.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(NAN2008_FLAGS) -fPIC -c $< -o $@

build/%.o: %.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/fbdev.o: $(LV_DRIVERS)/display/fbdev.c | build
	$(CC) $(CPPFLAGS) $(filter-out -Wextra -Werror,$(CFLAGS)) -c $< -o $@

build/evdev.o: $(LV_DRIVERS)/indev/evdev.c | build
	$(CC) $(CPPFLAGS) $(filter-out -Wextra -Werror,$(CFLAGS)) -c $< -o $@

build:
	mkdir -p $@

clean:
	rm -rf build

-include $(OBJECTS:.o=.d) build/export_hq.d build/export_path_pic.d
