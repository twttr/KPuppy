<p align="center">
  <img src="docs/logo.svg" width="120" alt="KPuppy">
</p>

<h1 align="center">KPuppy</h1>

<p align="center">
  A fast, native client for online cinemas on TVs, tablets and phones.<br><br>
  <a href="https://github.com/twttr/KPuppy/releases/latest"><img src="https://img.shields.io/github/v/release/twttr/KPuppy?color=ff4b3e&cacheSeconds=600" alt="Latest release"></a>
  <img src="https://github.com/twttr/KPuppy/actions/workflows/ci.yml/badge.svg?branch=develop" alt="CI">
  <img src="https://img.shields.io/badge/webOS-3.0%2B-blue" alt="webOS 3.0 or later">
  <img src="https://img.shields.io/badge/Android-7%2B-3ddc84" alt="Android 7 or later">
  <img src="https://img.shields.io/badge/iOS%20%7C%20iPadOS-16%2B-lightgrey" alt="iOS and iPadOS 16 or later">
  <img src="https://img.shields.io/badge/license-MIT-blue" alt="MIT license">
</p>

![Home](docs/screenshots/home.jpg)

| | |
|---|---|
| ![A film's page](docs/screenshots/title.jpg) | ![A series' episodes](docs/screenshots/series.jpg) |

![The catalogue with its filters](docs/screenshots/catalogue.jpg)

<sub>The screenshots show a test catalogue of old films. Real titles and plots come from the cinema, mostly in Russian.</sub>

## What it does

- Films, series, documentaries, concerts, TV shows, collections and live TV
- 4K, HDR and HEVC, a choice of voices, subtitles and quality, and the next episode by itself
- Skips intros and credits, and goes on by itself when the stream breaks off
- Continue watching, new episodes, history and bookmark folders, shared with your account at the cinema
- Ratings from Kinopoisk, IMDb and the cinema's own viewers, likes and dislikes
- Films and episodes of KinoPub kept on a phone or a tablet, to watch without a network
- Search for titles, actors and directors, and a catalogue filtered by genre, country, year, rating, 4K and finished series
- Several cinemas in one app, with a button in the menu to go from one to the other
- Made for a remote on a TV and for fingers on a tablet or a phone
- In English, Russian and German

## Supported online cinemas

| Cinema | What's there | Since |
|---|---|---|
| KinoPub | Everything above | 1.0.0 |
| [VoKino](https://vokino.pro) | Films and series from several sources, history and bookmarks; no live TV, no likes | 1.3.0 |

You need your own account with a subscription at one of them. KPuppy has no videos of its own. To add another cinema, see
[Development](docs/development.md#cinemas).

## What it runs on

LG TVs with webOS 3.0 or later, Android 7 or later, and iPhones and iPads with iOS or iPadOS 16 or later.

| System | Devices | State |
|---|---|---|
| webOS 4.5 | LG TVs of 2019 | Tested: films, series, live TV, 4K HDR |
| webOS 3.x, 4.0 | LG TVs of 2016–2018 | Should work the same way, not tested |
| webOS 5 and later | LG TVs from 2020 on | The app is ready for it, but nobody has tested video there yet |
| Android | tablets | Tested on a Galaxy Tab S9: films, series, gestures |
| Android | phones | Laid out for a phone held upright or sideways, not tested on one yet |
| iPadOS | iPads | Tested on an iPad mini (A17 Pro): films, channels, gestures. No download yet, see [Development](docs/development.md#ipad-and-iphone) |
| iOS | iPhones | The same app, laid out for a phone held upright or sideways. Tested on an iPhone 13: films, live TV, downloads. No package to download yet either |
| Android TV, Google TV | TVs and boxes | The app is made for the remote there too, but nobody has tested it yet |

If you have one of the untested devices, please [tell us how it went](https://github.com/twttr/KPuppy/issues).

## Installing

### LG TVs

1. Install [Homebrew Channel](https://www.webosbrew.org/) on the TV.
2. In its settings, add the repository `https://twttr.github.io/webos-apps`.
3. Choose KPuppy in the list and install it.
4. Open it and enter the code from the screen on the cinema's site.

Or install the `.ipk` from the [latest release](https://github.com/twttr/KPuppy/releases/latest) yourself. Coming from version 0.x,
you sign in once more. 4K, HDR and HEVC are switched on in the settings.

### Android and Android TV

Take the `.apk` from the [latest release](https://github.com/twttr/KPuppy/releases/latest) and open it on the device.
Android asks once to allow apps from there. From a computer, or to a TV: `adb install KPuppy_<version>.apk`. A newer version goes over
the old one, and you stay signed in.

## More

- [Guide](docs/guide.md): the remote's buttons, the gestures and the settings
- [Privacy](docs/privacy.md): what the server for a shared sign-in keeps
- [Development](docs/development.md): building, testing and how video works
- [Changelog](CHANGELOG.md)
- [Credits and licences](docs/credits.md)

KPuppy is an unofficial app and isn't connected with any of these cinemas. [MIT](LICENSE) licensed.
