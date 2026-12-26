<p align="center">
  <img src="docs/logo.svg" width="120" alt="KPuppy">
</p>

<h1 align="center">KPuppy</h1>

<p align="center">
  A fast, native client for online cinemas on LG TVs.<br><br>
  <a href="https://github.com/twttr/KPuppy/releases/latest"><img src="https://img.shields.io/github/v/release/twttr/KPuppy?color=ff4b3e&cacheSeconds=600" alt="Latest release"></a>
  <img src="https://github.com/twttr/KPuppy/actions/workflows/ci.yml/badge.svg?branch=develop" alt="CI">
  <img src="https://img.shields.io/badge/webOS-3.0%2B-blue" alt="webOS 3.0 or later">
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
- Search for titles, actors and directors, and a catalogue filtered by genre, country, year, rating, 4K and finished series
- Several cinemas in one app, with a button in the menu to go from one to the other
- In English, Russian and German

## Supported online cinemas

| Cinema | What's there | Since |
|---|---|---|
| KinoPub | Everything above | 1.0.0 |
| [VoKino](https://vokino.pro) | Films and series from several sources, history and bookmarks; no live TV, no likes | the next version |

You need your own account with a subscription at one of them. KPuppy has no videos of its own. To add another cinema, see
[Development](docs/development.md#cinemas).

## What it runs on

webOS 3.0 or later.

| webOS | TVs from | State |
|---|---|---|
| 4.5 | 2019 | Tested: films, series, live TV, 4K HDR |
| 3.x, 4.0 | 2016–2018 | Should work the same way, not tested |
| 5 and later | 2020 | The app is ready for it, but nobody has tested video there yet |

If you have one of the untested TVs, please [tell us how it went](https://github.com/twttr/KPuppy/issues).

## Installing

1. Install [Homebrew Channel](https://www.webosbrew.org/) on the TV.
2. In its settings, add the repository `https://twttr.github.io/webos-apps`.
3. Choose KPuppy in the list and install it.
4. Open it and enter the code from the screen on the cinema's site.

Or install the `.ipk` from the [latest release](https://github.com/twttr/KPuppy/releases/latest) yourself. Coming from version 0.x,
you sign in once more. 4K, HDR and HEVC are switched on in the settings.

## More

- [Guide](docs/guide.md): the remote's buttons and the settings
- [Development](docs/development.md): building, testing and how video works
- [Changelog](CHANGELOG.md)
- [Credits and licences](docs/credits.md)

KPuppy is an unofficial app and isn't connected with any of these cinemas. [MIT](LICENSE) licensed.
