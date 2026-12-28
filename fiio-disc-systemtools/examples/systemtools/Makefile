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

CPPFLAGS += -I$(LVGL)/include -I$(LVGL)/include/lvgl/src
CPPFLAGS += -I$(FREETYPE)/include/freetype2
CPPFLAGS += -I$(LV_DRIVERS) -I$(LV_DRIVERS)/display -I$(LV_DRIVERS)/indev
CPPFLAGS += -D_GNU_SOURCE -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -D_FILE_OFFSET_BITS=64
CPPFLAGS += -DMAKE_SCREEN_RESOLUTION=2 -DMAKE_FBIO_WAITFORVSYNC -DLV_MAKE_BY_MIPS
CFLAGS += -O2 -Wall -Wextra -Werror -pthread -MMD -MP
LDLIBS += -pthread -lm -ldl

# 固件用的动态加载器是 nan2008 版，产物与原厂一样保持非 PIE
DYNAMIC_LINKER ?= /lib/ld-linux-mipsn8.so.1
LDFLAGS += -no-pie -Wl,--dynamic-linker=$(DYNAMIC_LINKER)

TARGET := build/systemtools
PACKAGE_DIR := build/tfcard/apps/systemtools
OBJECTS := build/main.o build/diagnostics.o build/capture.o build/bluetooth.o build/usb_role.o build/usb_diag.o build/fbdev.o build/evdev.o

LIBS := $(LVGL)/lib/liblvgl.a $(FREETYPE)/lib/libfreetype.a

.PHONY: all package clean

all: $(TARGET)

package: $(TARGET) app.json icon.png disc-demo.sh headset.sh
	mkdir -p $(PACKAGE_DIR)
	install -m 0755 $(TARGET) $(PACKAGE_DIR)/systemtools
	install -m 0755 disc-demo.sh $(PACKAGE_DIR)/disc-demo.sh
	install -m 0755 headset.sh $(PACKAGE_DIR)/headset.sh
	install -m 0644 app.json $(PACKAGE_DIR)/app.json
	install -m 0644 icon.png $(PACKAGE_DIR)/icon.png
	install -m 0644 Noto-LICENSE.txt $(PACKAGE_DIR)/Noto-LICENSE.txt
	cp -R notices $(PACKAGE_DIR)/

$(TARGET): $(OBJECTS) $(LIBS) Makefile
	$(CC) $(LDFLAGS) -Wl,-rpath,'$$ORIGIN' $(OBJECTS) $(LIBS) $(LDLIBS) -o $@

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

-include $(OBJECTS:.o=.d)
