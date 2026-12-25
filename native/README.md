# KPuppy, the native prototype

A test of an idea: KPuppy drawn by the TV's GPU, in the style of
[Home+](https://github.com/pbalazaar/home-plus). It installs beside the regular KPuppy
as `com.kpuppy.prototype` and changes nothing in it.

It has sign-in by code, rows of posters, the picture and plot of the title in focus, and a page for each title: director and
cast, seasons and episodes with what's been watched, bookmark folders, the watchlist, the trailer and similar titles. A film
or an episode plays from where it was left, with pause and seeking, and the position is saved. It has no search, settings,
audio tracks, subtitles or choice of quality (it takes 1080p). Video is written for webOS 3 and 4; on webOS 5 and later only the
interface works.

## Remote

| Button | Home | Title page | Film |
|---|---|---|---|
| Arrows | move | move | left and right seek by 15 seconds |
| OK | open the page | press the button, play the episode, open the title | pause |
| Back | quit | the page before | back to the page |
| Yellow | log and drawing speed | on an episode: watched or not; elsewhere the log | log |
| 0 | log | log | log |

The same log is in `/tmp/kpuppy.log`, inside the app's sandbox (`/var/palm/jail/com.kpuppy.prototype/`). The app also
takes key presses and pictures of its screen from a file there, `/tmp/kpuppy.do` (`src/script.h`):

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

Tried on a 2019 TV with webOS 4.5 (firmware 05.30.25, SDL 2.0.5): picture, sound, seeking, pause and resume work. The app asks for a
film's `hls` address first, which is of one quality: the TV begins the adaptive ones (`hls2`, `hls4`) at their worst, and
gives up on all of `hls4` when a single voice's or subtitle's playlist is missing on KinoPub's side (404). When an address
fails, the next one is tried.

## Other people's work

- `homeplus/` is Home+'s renderer, © Paolo Miraka, MIT (`homeplus/LICENSE`). Changed in `render.c`: a window with alpha,
  a transparent frame, and glass with only its edge drawn.
- The order of the video plane's calls was checked against the fork [darkpal/KPuppy](https://github.com/darkpal/KPuppy)
  (MIT), the measurements of [nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) and the
  [webosbrew samples](https://github.com/webosbrew/samples). No code was taken from them.
- `third_party/` has SDL2 (headers), cJSON, stb and OpenSSL's licence; the font is Inter. The licences are beside them and
  in the package.
