# KPuppy, the native prototype

A test of an idea: KPuppy drawn by the TV's GPU, in the style of
[Home+](https://github.com/pbalazaar/home-plus). It installs beside the regular KPuppy
as `com.kpuppy.prototype` and changes nothing in it.

It has sign-in by code, rows of posters, the picture, plot and ratings (KinoPub's own, Kinopoisk, IMDb) of the title in focus, and a
page for each title: likes and dislikes with their counts, director and
cast, seasons and episodes with what's been watched, bookmark folders, the watchlist, the trailer, similar titles and those of the
same director or any of the actors. A film
or an episode plays from where it was left, with pause and seeking, and the position is saved. The film's panel has voices,
subtitles, quality (1080p until another is chosen) and the next episode, which also begins by itself 8 seconds after the end of
one. What's chosen is kept for each title. A menu at the top (Up from the first row) has films, series, the
rest (documentaries, concerts, TV shows, 3D) and the settings: quality, a fixed or an adaptive stream, what KinoPub keeps for this TV
(its server, 4K, HDR, HEVC, HTTPS, mixed playlists), the app's language (Russian, English, German), and the account. The catalogue opens by genre and filters by genre, country and year, in one of six
orders; the search has a keyboard with both alphabets on it and looks as you type; one of its keys brings up the TV's own keyboard. There are the history, the watchlist with a mark for new episodes, bookmark folders,
collections and TV channels. Video is tried on webOS 4.5; what webOS 5 and
later need is written and tried on a computer only.

## Remote

| Button | Home | Title page | Film |
|---|---|---|---|
| Arrows | move | move | left and right seek by 15 seconds; down goes to the panel's buttons |
| OK | open the page | press the button, play the episode, open the title | pause; press the button |
| Up from the first row | the menu | | |
| Back | the first part of the menu, then quit | the page before | close the list, then the page |
| Red | in «Моё»: deletes a folder of bookmarks or takes a title out of the history, pressed twice; in a folder: takes the title out of it | | voices |
| Green | | | subtitles |
| Yellow | log and drawing speed | on an episode: watched or not; on a season: the same for all of it, pressed twice; elsewhere the log | log |
| 0 | log | log | log |

The same log is in `/tmp/com.kpuppy.prototype.log`, inside the app's sandbox (`/var/palm/jail/com.kpuppy.prototype/`). The app also
takes key presses and pictures of its screen from a file there, `/tmp/com.kpuppy.prototype.do` (`src/script.h`):

    0 Right;500 Return;5000 measure;20000 shot /tmp/screen.ppm

`measure` logs what each part of the screen's frame costs.

## Building

    make test                                                     # reading KinoPub's answers
    make walk                                                     # the whole app under ASan and UBSan, through its screens
    make preview && python3 test/fake_kinopub.py <folder> &       # the screen on a computer (Linux)
    KPUPPY_API=http://127.0.0.1:8099 KPUPPY_DATA=/tmp/kp build/host/kpuppy
    KPUPPY_CLIENT_SECRET=... make ipk WEBOS_SDK=...               # the package for the TV

`WEBOS_SDK` is the [openlgtv/buildroot-nc4](https://github.com/openlgtv/buildroot-nc4/releases) toolchain; run its
`relocate-sdk.sh` once after unpacking. `.github/workflows/native.yml` builds the package too: it's in the run's artifacts.

## Video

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

## Other people's work

- `homeplus/` is Home+'s renderer, © Paolo Miraka, MIT (`homeplus/LICENSE`). Changed in `render.c`: a window with alpha,
  a transparent frame, and glass with only its edge drawn.
- The order of the video plane's calls, and webOS 5's window for a film, were checked against the fork [darkpal/KPuppy](https://github.com/darkpal/KPuppy)
  (MIT), the measurements of [nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) and the
  [webosbrew samples](https://github.com/webosbrew/samples). No code was taken from them.
- `third_party/` has SDL2 (headers), cJSON, stb, and the licences of OpenSSL and libjpeg-turbo (this software is based in part on the work of the Independent JPEG Group); the font is Inter. The licences are beside them and
  in the package.
