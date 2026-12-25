# KPuppy, the native prototype.
#   make preview   build/host/kpuppy, for a computer (a film is made up)
#   make test      what reads KinoPub's answers, on a computer
#   make webos     build/webos/kpuppy: 32-bit ARM, for the TV
#   make ipk       build/com.kpuppy.prototype_<version>_arm.ipk
# The TV's build needs WEBOS_SDK, the toolchain of openlgtv/buildroot-nc4, and KPUPPY_CLIENT_SECRET (the web app's
# VITE_CLIENT_SECRET) in the environment to sign in.

COMMON := src/main.c src/net.c src/kinopub.c src/log.c homeplus/render.c homeplus/gfx.c third_party/cJSON.c
HEADERS := $(wildcard src/*.h homeplus/*.h test/*.h)
CFLAGS := -std=gnu11 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -D_REENTRANT -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -Wno-format-truncation -Isrc -Ihomeplus -Ithird_party -Ithird_party/SDL2
SECRET = -DKPUPPY_CLIENT_SECRET='"$(KPUPPY_CLIENT_SECRET)"'
HOST_SDL ?= $(firstword $(wildcard /usr/lib/*/libSDL2-2.0.so.0))
WEBOS_SDK ?= $(HOME)/toolchain/arm-webos-linux-gnueabi_sdk-buildroot
CROSS := $(WEBOS_SDK)/bin/arm-webos-linux-gnueabi-
SYSROOT = $(shell $(CROSS)gcc -print-sysroot)

preview: $(COMMON) test/video_fake.c $(HEADERS)
	@mkdir -p build/host
	@$(CC) $(CFLAGS) $(SECRET) -DKPUPPY_PREVIEW -Itest -o build/host/kpuppy $(COMMON) test/video_fake.c $(HOST_SDL) -lssl -lcrypto -lm -lpthread -ldl
	@rm -rf build/host/assets && cp -r assets build/host/

test:
	@mkdir -p build/host
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o build/host/test test/kinopub_test.c src/kinopub.c src/log.c third_party/cJSON.c $(HOST_SDL) -lm -lpthread
	build/host/test

webos: $(COMMON) src/video.c $(HEADERS)
	@mkdir -p build/webos
	@$(CROSS)gcc $(CFLAGS) $(SECRET) -ffunction-sections -fdata-sections -fstack-protector-strong -o build/webos/kpuppy $(COMMON) src/video.c \
	  -L$(SYSROOT)/usr/lib -Wl,--gc-sections -lSDL2 -Wl,-Bstatic -lssl -lcrypto -Wl,-Bdynamic -lpthread -ldl -lm -Wl,-rpath-link,$(SYSROOT)/usr/lib
	$(CROSS)strip build/webos/kpuppy

ipk: webos
	python3 package.py

clean:
	rm -rf build
.PHONY: preview test webos ipk clean
