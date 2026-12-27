#!/bin/sh
# What the iPad's build needs besides Xcode: SDL's sources and OpenSSL as static libraries, in native/build/ios.
#   ./deps.sh iphoneos|iphonesimulator
set -eu
case $1 in iphoneos) TARGET=ios64-xcrun LEAST=-miphoneos-version-min=16.0 ;; iphonesimulator) TARGET=iossimulator-arm64-xcrun LEAST=-mios-simulator-version-min=16.0 ;; *) exit 1 ;; esac
cd "$(dirname "$0")"
eval "$(grep -E '^(SDL|SSL)=' ../android/deps.sh)" # the same versions as Android's
mkdir -p ../build/ios
cd ../build/ios

get() { # address, SHA-256, folder
    [ -d "$3" ] && return
    curl -fsSL "$1" -o "$3.tar.gz"
    echo "$2  $3.tar.gz" | shasum -a 256 -c -
    tar xzf "$3.tar.gz"
    rm "$3.tar.gz"
}

get "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL2-$SDL.tar.gz" $SDL_SHA256 SDL2-$SDL
ln -sfn SDL2-$SDL SDL2
to="$PWD/openssl/$1"
[ -f "$to/lib/libssl.a" ] && exit
get "https://github.com/openssl/openssl/releases/download/openssl-$SSL/openssl-$SSL.tar.gz" $SSL_SHA256 openssl-$SSL
rm -rf ssl-build && mkdir ssl-build
(cd ssl-build && ../openssl-$SSL/Configure $TARGET $LEAST no-shared no-tests no-apps no-docs no-engine no-legacy \
    --libdir=lib --prefix="$to" >/dev/null && make -s -j"$(getconf _NPROCESSORS_ONLN)" build_libs >/dev/null && make -s install_dev >/dev/null)
rm -rf ssl-build openssl-$SSL
