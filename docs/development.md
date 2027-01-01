# Development

KPuppy is a client for online cinemas, a native app in C (`native/`), for LG's webOS, Android, iPads and iPhones, drawn by the GPU with SDL2 and OpenGL ES. Before 1.0.0 it was a web app; it's in the
history up to the tag `v0.0.9`.

| Folder | What's there |
|---|---|
| `native/src` | the app: `main.c` the window, the keys, the fingers and the frame, `app.c` which screen is open and signing in, `menu.c`, `login.c` and `picture.c` how the menu, the sign-in and the picture behind everything look, `home.c` the home screen and `rows.c` what it holds, `title.c` a title's page and `page.c` what it holds, `player.c` the player and `film.c` what plays, `grid.c` the catalogue and the search and `catalogue.c` what they hold, `settings_screen.c` the settings and `settings.c` what's kept of them, `cinema.c` what the screens show, read from a cinema's answers, `kinopub.c` and `vokino.c` the cinemas: their sign-in and their addresses, `mkv.c` the names of voices in a Matroska file, `disk.c` what's kept for the next run, `words.c` the translations |
| `native/platform` | what each system does its own way, in a folder of its own: `webos`, `android`, `ios`, and `desktop` for a computer. `video.c` there plays the film, `platform.c` has the rest. `pictures.c` is for the systems with libwebp and libjpeg-turbo |
| `native/homeplus` | the renderer |
| `native/test` | the tests, and `fake_kinopub.py` and `fake_vokino.py`, stand-ins for the cinemas |
| `native/webos` | the TV package's manifest and icons |
| `native/android` | the Android project: its Java, manifest and build |
| `native/ios` | the iPad's and the iPhone's: a CMake project |
| `server` | what devices share a sign-in through, see below |

## Building

    cd native
    make test                                                     # reading the cinemas' answers
    make walk                                                     # the whole app under ASan and UBSan, through its screens
    python3 test/walk.py 23 24                                    # only these of its walks
    KPUPPY_SHOTS=<folder> python3 test/walk.py                    # the same, keeping its screens and requests; test/same.py compares two such folders
    make preview && python3 test/fake_kinopub.py <folder> &       # the screen on a computer (Linux)
    KPUPPY_API=http://127.0.0.1:8099 KPUPPY_DATA=/tmp/kp build/host/kpuppy
    KPUPPY_CLIENT_SECRET=... make ipk WEBOS_SDK=...               # the package for the TV

`WEBOS_SDK` is the [openlgtv/buildroot-nc4](https://github.com/openlgtv/buildroot-nc4/releases) toolchain; run its
`relocate-sdk.sh` once after unpacking. CI builds the package too: it's in the run's artifacts (`.github/workflows/ci.yml`).

## Systems

The app in `src/` asks nowhere which system it runs on. What differs is behind two headers: `platform.h` (the device's name, the language, the
folders, the log, the remote's own keys, reading pictures) and `video.h` (the film). The screens know keys by SDL's names; `platform_key()` turns
what a system's remote sends into those (LG's numbers and scancodes are in `platform/webos`). For another system, write both in `platform/<system>/` and give its build
`platform/no_views.c`, `platform/no_loader.c`, `src/*.c`, `homeplus/*.c`, `third_party/cJSON.c` and that folder. It needs SDL2, OpenGL ES and OpenSSL. A system is chosen when the app is built, not while it runs.

## Screens

A screen is two files: what it holds and what can be done with it, and how that's drawn, moved and pointed at. The first knows no focus, no finger
and no place on the screen, so keys, fingers and a system's own controls all call the same, and it's tested by itself (`test/rows_test.c`, `test/catalogue_test.c`,
`test/settings_test.c`, `test/scene_test.c`, `test/page_test.c`, `test/film_test.c`). `rows.c` with `home.c`, `catalogue.c` with `grid.c`, `settings.c` with `settings_screen.c`,
`page.c` with `title.c`, `downloads.c` with `downloads_screen.c` and `film.c` with `player.c` are such pairs, and `app.c` leads from one screen to another
(what a system's own tab bar needs of it are `part_there()`, `part_name()` and `app_open()`).

In the view for fingers the screens of rows (Home, My list), the grids of titles (the catalogue, the search, whole lists), the downloads, the settings, what's over a film, a title's page and the menu aren't drawn: they're the system's own views, SwiftUI's on an iPhone and an iPad,
Compose's (Material 3) on Android's tablets and phones. `scene.c` says what there is to show and takes the presses, `views.h` is what a system does with it. Both get it as one
JSON text from `platform/tell.c`, only when something is another than before; what's in it is read by `platform/ios/Model.swift` and `Views.kt`, and shown by `Rows.swift` with
`Overlay.swift` (the bar of tabs, the menu of a held title), `Title.swift` with `Titles.swift` (the stack of pages), `Grid.swift`, `My.swift`, `Player.swift` and by `Screen.kt`, `Title.kt`, `Grid.kt`, `My.kt` and `Player.kt`. The other systems share `platform/no_views.c`, which has none.

The menu for a hand has four parts, `scene_tab()`; `app.c`'s parts lie within them. The screens that are still drawn are seen where the views have nothing. On Android the menu lies
beside them (`views_beside()`): SDL's surface gets the rest of the window, `KPuppyActivity.taken()`. On iOS it lies over them.

While such a screen is up nothing is drawn. On iOS the loop in `main.c` leaves the thread to the system, 30 ms at a time or till something has happened. On Android the loop has a thread of its own:
what's pressed waits in a queue, `Views.await()`, and all of the app's own functions are called there. The pictures are fetched by the app's loader (`TAG_VIEWS`).

## Fingers

There's one set of screens with two ways to use them. `U.touch` is the view for fingers (the setting "View", or what the device is), `U.finger` says that
the last to be used in it was a finger: then nothing is lit as in focus, what's in sight moves with the finger (`drag()` in `ui.c`, which hands over to the
same springs), and the buttons for going back and for a pause are drawn. A key brings the focus back. In the player a finger up or down the
left side is for the screen's light and at the right side for the sound (`platform_level()`), two taps at a side jump by 10 s. Those are `player.c`'s
under the system's own views too: over a film they take only what falls on a button, and the subtitles are drawn as everywhere.

The screens are drawn in a space of `W` by `H`, which `fit()` in `main.c` chooses: 1920 by 1080 on a TV, higher on a tablet. On a phone (`platform_small()`) in the view for
fingers it's 780 high and as wide as the screen's shape asks for, so everything is larger there and there's room for less. Held upright (`TALL` in `ui.h`) it's 660 wide, on a tablet 1080, and as high as it comes; what a row has no room for goes below or moves sideways. `platform_side()` is what the camera takes
at the ends of the longer side: nothing is drawn there, so nothing of the app hides under it.
Upright only the top is left free, and what has to be pressed keeps clear of the system's line at the foot (`U.foot`). Where a system has no views of its own, a phone's menu is `menu_draw_tabs()` in `menu.c`, a tablet's and a TV's `menu_draw()`.
Words and posters are made for the phone's own pixels (`r_density()`).

    KPUPPY_TOUCH=1 KPUPPY_H=1200 build/host/kpuppy                # a tablet's view on a computer; script.h has "tap", "drag" and "turn"
    KPUPPY_TOUCH=1 KPUPPY_PHONE=1 KPUPPY_W=1688 KPUPPY_H=780 KPUPPY_SIDE=94 build/host/kpuppy    # a phone's; with W and H exchanged it stands upright

## Android

    ANDROID_HOME=... ANDROID_NDK_ROOT=... native/android/deps.sh  # SDL and OpenSSL, once
    native/android/gradlew -p native/android assembleRelease
    native/test/emulator.sh                                       # the debug APK on an emulator, with the stand-in cinema

CI builds the APK too (the artifact `kpuppy-android`), for Android 7 and later: TVs, tablets and phones. Its log: `adb logcat -s KPuppy`.

CI signs the release APK with the key in the secrets `ANDROID_KEYSTORE` (a PKCS12 file in base64, alias `kpuppy`) and `ANDROID_KEYSTORE_PASSWORD`.
Android takes an update only with the same key, so keep a copy: GitHub doesn't give a secret back. Without `KPUPPY_KEYSTORE` a build on a computer has the debug key.

## iPad and iPhone

CI builds an unsigned app (the artifact `kpuppy-ios`) and runs it on simulators of both (`native/test/simulator.sh`). To install it, sign it with an Apple account; with a free one that
lasts for 7 days. Its log is in Console, the lines that begin with `KPuppy:`.

On a Mac, with CMake and Ninja, `KPUPPY_CLIENT_SECRET` in the environment and no `KPuppy.app` left from the last time:

    native/ios/deps.sh iphoneos                                   # once
    cmake -G Ninja -S native/ios -B native/build/ios/iphoneos -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64
    ninja -C native/build/ios/iphoneos KPuppy

SDL2 has no scenes, and without them an app built with iOS 27's SDK doesn't start there. So after Xcode 27, and before it's signed, the app has to say it's of
iOS 26's (Xcode 26 needs none of this; for a simulator it's `iossim`, and `codesign --force --sign -` after it):

    cd native/build/ios/iphoneos/KPuppy.app
    xcrun vtool -set-build-version ios 16.0 26.0 -replace -output KPuppy.new KPuppy && mv -f KPuppy.new KPuppy && chmod +x KPuppy

Films are played by AVPlayer, which can't read Matroska.

## A film on a TV

`video_casts()`, `video_cast()` and the TV's name in `VideoInfo` (`video.h`) are all that the player knows of it. On iPads and iPhones AVPlayer hands the address to the TV
(`platform/ios/video.m`); on Android `Cast.java` does it with Google's own receiver, and `Film.java` changes between that and ExoPlayer. The desktop's `video.c` pretends (`walk.py`).

## Films kept on the device

`downloads.c` has the list (`films/list.json` in the app's data), the addresses and the places, `offer.c` the choice before and `downloads_screen.c` the screen. KinoPub's `hls` address is
taken, which is one quality with one voice: its playlist is written anew with names of the folder's own, and the addresses of its pieces go to `pieces`. `loader.h` is what a system does with
that: put the pieces there, also while the app isn't in front. On iPads and iPhones it's a background `NSURLSession` (`platform/ios/loader.m`), elsewhere three threads (`platform/loader.c`). KinoPub
answers 429 when it's asked too fast, and its addresses get too old: then the title is asked about once more, and what's there already stays.

A kept film is played from its folder; AVPlayer takes no playlist from the disk, so `platform/ios/serve.m` serves that folder on 127.0.0.1. On the computer `KPUPPY_LOADS=1` turns all of it on, with a
stand-in that refuses a piece and an address (`walk.py`, `test/downloads_test.c`).

## Cinemas

A cinema is a table of functions, `struct Cinema` in `cinema.h`, and `cinema` points at the one that's open. What a cinema can't do is
NULL there, or has no address in `list_address()`: the screens then leave the button, the row or the part of the menu out. Its `call()`
answers in the form of KinoPub's JSON, so there's one reader for all of them. To add one, write such a table and name it in
`other_cinema()`, which knows of two for now.

VoKino has no published API; `vokino.c` was written from what its site asks for. Three things to know about it:

- The sign-in is a WebSocket, which gives the code and, once it's typed on the site, a token. The account takes 3 devices.
- It allows about two requests a second and answers the rest with an error 429 in a normal answer. So requests go one after another, and
  the last few answers are kept for a minute and a half.
- A title has several sources. Each gives a file or a playlist for every voice, except Vokino's own MKV files: there the voices are
  inside, and the player lists them once the TV has read the file. The TV doesn't give their names, so `mkv.c` reads them from the file's
  first 64 KB. Sources whose video didn't play or
  whose answers have another form are left out.

`KPUPPY_VOKINO=127.0.0.1:<port>` points the app at `fake_vokino.py`.

## One sign-in for all devices

`server/` is a Cloudflare Worker with a D1 database; `src/shared.c` is the app's side. Without the server's address (`KPUPPY_SHARED`, when the app is built) nothing of this is
in the app.

- The first device makes a random key of 32 bytes. Out of it come, for each cinema, the record's name and the key that AES-256-GCM encrypts the cinema's tokens
  with. The server has the name, a version and the encrypted text.
- KinoPub's old tokens die when one device renews them. So a device whose token is refused looks for a newer record before it renews or signs out, and tells the server when
  it has renewed. Of two that renew at once KinoPub refuses one, which then waits for the other's record. A record is only replaced by who knows its latest version.
- Another device gets the key under a code: 3 digits name the meeting on the server, 5 are the secret. They're too few to encrypt with, so the two agree on a key by SPAKE2
  (RFC 9382) first: the server sees nothing it could try codes on, and who meddles has one guess in 100,000, after which that code is void.
- Who deletes what's shared leaves the two records' names on the server, empty: a device that finds its record so signs out (410). One that finds none (404) goes on by itself.
- What the server's owner does see: addresses, times, and how many records there are. And an app is only as good as who builds it: one that sends the key away
  would be seen in its source alone.

To set it up, with [wrangler](https://developers.cloudflare.com/workers/wrangler/) 4.36 or later:

    cd server
    npx wrangler login
    npx wrangler d1 create kpuppy-eu --jurisdiction eu  # its database_id goes into wrangler.toml
    npx wrangler d1 execute kpuppy-eu --remote --file schema.sql
    npx wrangler deploy                           # says the address

The address goes into `SHARED` in `.github/workflows/ci.yml`, and the next build has it, but for a release. `server/wrangler.toml` names the database of KPuppy's own: for a server of yours put your `database_id` there. On a computer `node server/local.mjs <port>` (Node 22) is the same server with
nothing kept, and `KPUPPY_SHARED=http://127.0.0.1:<port>` points the app at it. `test/shared_test.c` has two devices meet over it.

## Video on webOS

Before webOS 5 the picture is on a single video plane under the app's window, so the window over a film is transparent.
The TV's media server (`luna://com.webos.media`) runs the stream, and `libAcbAPI.so.1` turns the plane on. The order
matters: stream, load, connect, describe the picture, window. There are pauses of 200 to 300 ms in between: a step that
comes too early is lost, and the film has sound but no picture. The plane has to be given back on exit and after a crash,
or the next run doesn't get it.

From webOS 5 on there's no such plane. The TV makes a window for the film (`SDL_webOSCreateExportedWindow`), its name goes to
the media server with the address, and the server shows the picture there by itself. `make test` runs this on a made-up server.
No such TV has run this app yet. The same way of loading has shown HLS on webOS 5.4 and other films on 5.6, 10 and 11, as testers of [Plyn](https://github.com/plyn-tv/plyn/blob/main/docs/uri-mode.md) report.

Tried on a 2019 TV with webOS 4.5 (firmware 05.30.25, SDL 2.0.5): picture, sound, seeking, pause and resume work. The app asks for a
film's `hls` address first, which is of one quality: the TV begins the adaptive ones (`hls2`, `hls4`) at their worst, and
gives up on all of `hls4` when a single voice's or subtitle's playlist is missing on KinoPub's side (404). When an address
fails, the next one is tried.

KinoPub's `hls` address has the voice in its name (`master-v1aN.m3u8`), so another voice is the same film asked for again at the
same place. In the other kinds of address the voice is picked by the media server's `selectTrack`, which hasn't been tried on a TV.
Subtitles are KinoPub's SRT files, drawn by the app.

The TV's player fetches a stream over a single connection and keeps at most 24 MB or 20 s of it (measured on webOS 4.5). With the setting "Several connections" on, which it isn't at first, the app stands in between
(`src/ahead.c`): the player gets a film, a stream or a file, from 127.0.0.1, and the app fetches it over several connections, in parts of 2 MB, up to 48 MB
ahead, all in memory. It begins with three and tries one more, up to eight, as long as each makes it a tenth faster; it goes back when one doesn't, or when the server refuses it (KinoPub answers more than three with 429). What can't be done this way (a channel, a server that gives no parts of a file, a piece that
doesn't come) is answered with a redirect to the real address. If the player never comes for a film, the next one goes to it directly. The log has a line every 15 s with
the speed in all and of each connection; the first well above the second is what this is for. `test/ahead_test.py` tries it on a made-up server.

## Log and scripts on the TV

The log of the yellow button is in `/tmp/com.kpuppy.app.log`, inside the app's sandbox (`/var/palm/jail/com.kpuppy.app/`). The app also
takes key presses and pictures of its screen from a file there, `/tmp/com.kpuppy.app.do` (`src/script.h`):

    0 Right;500 Return;5000 measure;20000 shot /tmp/screen.ppm

`measure` logs what each part of the screen's frame costs.

## Releasing

1. Set the version in `native/webos/appinfo.json` (the Android app takes it from there) and write it up in `CHANGELOG.md`.
2. Push the tag `v<version>`. The workflow builds the packages for webOS and Android, makes the release with both and the text from the changelog, and updates
   [webos-apps](https://github.com/twttr/webos-apps), where Homebrew Channel finds it.
