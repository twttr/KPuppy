# KPuppy, the native prototype

A test of an idea: KPuppy's home screen drawn by the TV's GPU, in the style of
[Home+](https://github.com/pbalazaar/home-plus), and a film that starts from it. It installs beside the regular KPuppy
as `com.kpuppy.prototype` and changes nothing in it.

It has sign-in by code, rows of posters, the picture and plot of the title in focus, playing a film or the first unwatched
episode from where it was left, pause, seeking, and saving the position. It has no search, title page, episode list, audio
tracks, subtitles or choice of quality (it takes 1080p). Video is written for webOS 3 and 4; on webOS 5 and later only the
interface works.

## Remote

| Button | Home | Film |
|---|---|---|
| Arrows | move | left and right seek by 15 seconds |
| OK | play | pause |
| Back | quit | back to the home screen |
| Yellow or 0 | log and drawing speed | the same |

The same log is in `/tmp/kpuppy.log`, inside the app's sandbox (`/var/palm/jail/com.kpuppy.prototype/`). The app also
takes key presses and pictures of its screen from a file there, `/tmp/kpuppy.do` (`src/script.h`):

    0 Right;500 Return;20000 shot /tmp/screen.ppm

## Building

    make test                                                     # reading KinoPub's answers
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

Tried on a 2019 TV with webOS 4.5 (firmware 05.30.25, SDL 2.0.5): picture, sound, seeking, pause and resume work. A film's `hls4`
address has a playlist for each voice and subtitle, and the TV gives up on all of it when one of them is missing on
KinoPub's side (404). So the app asks for `hls2` first, and tries the film's other addresses when one fails.

## Other people's work

- `homeplus/` is Home+'s renderer, © Paolo Miraka, MIT (`homeplus/LICENSE`). Changed in `render.c`: a window with alpha,
  and a transparent frame.
- The order of the video plane's calls was checked against the fork [darkpal/KPuppy](https://github.com/darkpal/KPuppy)
  (MIT), the measurements of [nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) and the
  [webosbrew samples](https://github.com/webosbrew/samples). No code was taken from them.
- `third_party/` has SDL2 (headers), cJSON, stb and OpenSSL's licence; the font is Inter. The licences are beside them and
  in the package.
