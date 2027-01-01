# KPuppy.
#   make preview   build/host/kpuppy, for a computer (a film is made up)
#   make preview CHECK=1   the same, stopping at the first error with memory
#   make test      what reads the cinemas' answers, and a film on webOS 5's way, on a computer
#   make webos     build/webos/kpuppy: 32-bit ARM, for the TV
#   make ipk       build/com.kpuppy.app_<version>_all.ipk
# The TV's build needs WEBOS_SDK, the toolchain of openlgtv/buildroot-nc4, and KPUPPY_CLIENT_SECRET (CI has it as
# the secret VITE_CLIENT_SECRET) in the environment to sign in. With KPUPPY_SHARED, the address of server/, one sign-in can be shared.

COMMON := src/ahead.c src/mkv.c src/main.c src/app.c src/login.c src/menu.c src/picture.c src/rows.c src/home.c src/downloads.c src/downloads_screen.c src/offer.c src/scene.c src/ui.c src/page.c src/title.c src/film.c src/player.c src/settings.c src/settings_screen.c src/catalogue.c src/grid.c src/subs.c src/net.c src/cinema.c src/kinopub.c src/vokino.c src/shared.c src/disk.c src/log.c src/words.c homeplus/render.c homeplus/gfx.c third_party/cJSON.c
WEBOS := platform/webos/platform.c platform/webos/video.c platform/pictures.c platform/no_views.c platform/no_loader.c
DESKTOP := platform/desktop/platform.c platform/desktop/video.c platform/pictures.c platform/no_views.c platform/loader.c
HEADERS := $(wildcard src/*.h homeplus/*.h)
appinfo = $(shell sed -n 's/^  "$(1)": "\(.*\)",/\1/p' webos/appinfo.json)
CFLAGS := -std=gnu11 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -D_REENTRANT -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -Wno-format-truncation -Isrc -Ihomeplus -Ithird_party -Ithird_party/SDL2 -DKPUPPY_ID='"$(call appinfo,id)"' -DKPUPPY_VERSION='"$(call appinfo,version)"'
SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=undefined
SECRET = -DKPUPPY_CLIENT_SECRET='"$(KPUPPY_CLIENT_SECRET)"' -DKPUPPY_SHARED='"$(KPUPPY_SHARED)"'
HOST_SDL ?= $(firstword $(wildcard /usr/lib/*/libSDL2-2.0.so.0))
WEBOS_SDK ?= $(HOME)/toolchain/arm-webos-linux-gnueabi_sdk-buildroot
CROSS := $(WEBOS_SDK)/bin/arm-webos-linux-gnueabi-
SYSROOT = $(shell $(CROSS)gcc -print-sysroot)

preview: $(COMMON) $(DESKTOP) $(HEADERS) webos/appinfo.json
	@mkdir -p build/host
	@$(CC) $(CFLAGS) $(if $(CHECK),$(SANITIZE)) $(SECRET) -o build/host/kpuppy $(COMMON) $(DESKTOP) $(HOST_SDL) -lssl -lcrypto -lm -lpthread -ldl
	@rm -rf build/host/assets && cp -r assets build/host/

test:
	python3 test/words_test.py
	@mkdir -p build/host
	$(CC) $(CFLAGS) $(SANITIZE) -o build/host/test test/kinopub_test.c src/mkv.c src/cinema.c src/kinopub.c src/vokino.c src/shared.c src/disk.c src/subs.c src/log.c src/words.c platform/desktop/platform.c third_party/cJSON.c $(HOST_SDL) -lcrypto -lm -lpthread
	build/host/test
	$(CC) $(CFLAGS) $(SANITIZE) -o build/host/rows_test test/rows_test.c src/rows.c src/mkv.c src/cinema.c src/kinopub.c src/vokino.c src/shared.c src/disk.c src/log.c src/words.c platform/desktop/platform.c third_party/cJSON.c $(HOST_SDL) -lcrypto -lm -lpthread
	build/host/rows_test
	$(CC) $(CFLAGS) $(SANITIZE) -o build/host/scene_test test/scene_test.c src/scene.c src/rows.c src/catalogue.c src/mkv.c src/cinema.c src/kinopub.c src/vokino.c src/shared.c src/disk.c src/log.c src/words.c platform/desktop/platform.c third_party/cJSON.c $(HOST_SDL) -lcrypto -lm -lpthread
	build/host/scene_test
	$(CC) $(CFLAGS) $(SANITIZE) -o build/host/catalogue_test test/catalogue_test.c src/catalogue.c src/mkv.c src/cinema.c src/kinopub.c src/vokino.c src/shared.c src/disk.c src/log.c src/words.c platform/desktop/platform.c third_party/cJSON.c $(HOST_SDL) -lcrypto -lm -lpthread
	build/host/catalogue_test
	$(CC) $(CFLAGS) $(SANITIZE) -o build/host/settings_test test/settings_test.c src/settings.c src/mkv.c src/cinema.c src/kinopub.c src/vokino.c src/shared.c src/disk.c src/log.c src/words.c platform/desktop/platform.c third_party/cJSON.c $(HOST_SDL) -lcrypto -lm -lpthread
	build/host/settings_test
	$(CC) $(CFLAGS) $(SANITIZE) -o build/host/page_test -Iplatform test/page_test.c platform/tell.c src/page.c src/offer.c src/mkv.c src/cinema.c src/kinopub.c src/vokino.c src/shared.c src/disk.c src/log.c src/words.c platform/desktop/platform.c third_party/cJSON.c $(HOST_SDL) -lcrypto -lm -lpthread
	build/host/page_test
	$(CC) $(CFLAGS) $(SANITIZE) -o build/host/downloads_test test/downloads_test.c src/downloads.c src/mkv.c src/cinema.c src/kinopub.c src/vokino.c src/shared.c src/disk.c src/log.c src/words.c platform/desktop/platform.c third_party/cJSON.c $(HOST_SDL) -lcrypto -lm -lpthread
	build/host/downloads_test
	$(CC) $(CFLAGS) $(SANITIZE) -o build/host/film_test -Iplatform test/film_test.c platform/tell_film.c src/film.c src/subs.c src/mkv.c src/cinema.c src/kinopub.c src/vokino.c src/shared.c src/disk.c src/log.c src/words.c platform/desktop/platform.c third_party/cJSON.c $(HOST_SDL) -lcrypto -lm -lpthread
	build/host/film_test
	$(CC) $(CFLAGS) $(SANITIZE) -o build/host/shared_test test/shared_test.c src/shared.c src/net.c src/mkv.c src/cinema.c src/kinopub.c src/vokino.c src/disk.c src/log.c src/words.c platform/desktop/platform.c platform/pictures.c third_party/cJSON.c $(HOST_SDL) -lssl -lcrypto -lm -lpthread -ldl
	node test/shared_test.mjs
	$(CC) $(CFLAGS) $(SANITIZE) -DPACE=400 -o build/host/ahead_test test/ahead_test.c src/ahead.c src/net.c src/disk.c src/log.c platform/desktop/platform.c platform/pictures.c $(HOST_SDL) -lssl -lcrypto -lm -lpthread -ldl
	python3 test/ahead_test.py build/host/ahead_test
	$(CC) -shared -fPIC -o build/host/libluna-service2.so.3 test/fake_bus.c
	ln -sf libluna-service2.so.3 build/host/libglib-2.0.so.0 # the same file, so one copy of what it keeps
	$(CC) $(CFLAGS) $(SANITIZE) -rdynamic -o build/host/video_test test/video_test.c platform/webos/platform.c platform/webos/video.c src/log.c src/words.c third_party/cJSON.c $(HOST_SDL) -lm -lpthread -ldl
	LD_LIBRARY_PATH=build/host ASAN_OPTIONS=detect_leaks=0 build/host/video_test

# The whole app under the same checks, through its screens; needs xvfb-run.
walk:
	@$(MAKE) preview CHECK=1
	python3 test/walk.py

webos: $(COMMON) $(WEBOS) $(HEADERS) webos/appinfo.json
	@mkdir -p build/webos
	@$(CROSS)gcc $(CFLAGS) $(SECRET) -ffunction-sections -fdata-sections -fstack-protector-strong -o build/webos/kpuppy $(COMMON) $(WEBOS) \
	  -L$(SYSROOT)/usr/lib -Wl,--gc-sections -lSDL2 -Wl,-Bstatic -lssl -lcrypto -Wl,-Bdynamic -lpthread -ldl -lm -Wl,-rpath-link,$(SYSROOT)/usr/lib -Wl,-rpath,'$$ORIGIN/lib'
	$(CROSS)strip build/webos/kpuppy
	@mkdir -p build/webos/lib # not every TV has it
	$(CROSS)strip -o build/webos/lib/libturbojpeg.so.0 $(SYSROOT)/usr/lib/libturbojpeg.so.0

ipk: webos
	python3 package.py

clean:
	rm -rf build
.PHONY: preview test walk webos ipk clean
