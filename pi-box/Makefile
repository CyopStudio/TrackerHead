# The program for the Raspberry Pi box.
#   make                 build for this computer (or on the Pi itself)
#   make test            the tests without hardware
#   make bundle          build/trackerhead-box-<version>.zip for the microSD card
# Needs libsystemd-dev. For the bundle also gcc-aarch64-linux-gnu, zip, and
# ARM64_LIB = a folder with the arm64 libsystemd.so.0 to link with.
VERSION := 0.3.0
SHARED := ../firmware/main
CFLAGS ?= -O2 -g
ALL_CFLAGS = $(CFLAGS) -std=gnu11 -Wall -Wextra -Werror -Isrc -I$(SHARED) -DBOX_VERSION='"$(VERSION)"'
# Typing is the same code as in the ESP32 box.
SRCS := $(wildcard src/*.c) $(SHARED)/key_map.c $(SHARED)/key_typing.c
HDRS := $(wildcard src/*.h) $(wildcard $(SHARED)/*.h)
CROSS ?= aarch64-linux-gnu-
ARM64_LIB ?= build/arm64-lib
BUNDLE := build/trackerhead

build/trackerhead-box: $(SRCS) $(HDRS) Makefile
	mkdir -p build
	$(CC) $(ALL_CFLAGS) $(SRCS) -o $@ -lsystemd

build/arm64/trackerhead-box: $(SRCS) $(HDRS) Makefile
	mkdir -p build/arm64
	$(CROSS)gcc $(ALL_CFLAGS) $(SRCS) -o $@ -idirafter /usr/include \
		-L$(ARM64_LIB) -Wl,--allow-shlib-undefined -l:libsystemd.so.0

bundle: build/arm64/trackerhead-box
	rm -rf $(BUNDLE) build/trackerhead-box-$(VERSION).zip
	mkdir -p $(BUNDLE)
	cp install/* $(BUNDLE)
	$(CROSS)strip -o $(BUNDLE)/trackerhead-box build/arm64/trackerhead-box
	cd build && zip -qr trackerhead-box-$(VERSION).zip trackerhead

test:
	$(MAKE) -C test

.PHONY: bundle test
