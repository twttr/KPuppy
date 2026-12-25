# KPuppy

![CI](https://github.com/twttr/KPuppy/actions/workflows/ci.yml/badge.svg?branch=develop)
![License](https://img.shields.io/github/license/twttr/KPuppy)

A KinoPub client for LG TVs with webOS, native and drawn by the TV's GPU.

## Features

- Sign-in by a code on KinoPub's site
- Films, series, documentaries, concerts, TV shows, collections and TV channels
- A catalogue with filters, and a search with an on-screen keyboard
- Continue watching, new episodes, the history, folders of bookmarks
- Voices, subtitles, quality up to 4K HDR, the next episode by itself
- Russian, English and German

Tried on webOS 4.5. It's written for webOS 3 and later; how video works on each is in [native/README.md](native/README.md).

## Installing

Add `https://twttr.github.io/webos-apps` to the repositories of [Homebrew Channel](https://www.webosbrew.org/) and choose
KPuppy there, or install the `.ipk` of a [release](https://github.com/twttr/KPuppy/releases).

After an update from the web app (0.0.9 and earlier) you sign in once more.

## Building

[native/README.md](native/README.md) has the commands, the remote's keys and how the app is made. To release a version, set it in
`native/webos/appinfo.json` and push the tag `v<version>`.

## License

MIT
