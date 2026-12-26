#!/bin/sh
# What the Android build needs besides the NDK: SDL's sources and OpenSSL as static libraries, in native/build/android.
#   ANDROID_NDK_ROOT=... ./deps.sh
set -eu
SDL=2.32.10 SDL_SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
SSL=3.5.7 SSL_SHA256=a8c0d28a529ca480f9f36cf5792e2cd21984552a3c8e4aa11a24aa31aeac98e8
API=24
cd "$(dirname "$0")"
mkdir -p ../build/android
cd ../build/android

get() { # address, SHA-256, folder
    [ -d "$3" ] && return
    curl -fsSL "$1" -o "$3.tar.gz"
    echo "$2  $3.tar.gz" | sha256sum -c -
    tar xzf "$3.tar.gz"
    rm "$3.tar.gz"
}

get "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL2-$SDL.tar.gz" $SDL_SHA256 SDL2-$SDL
ln -sfn SDL2-$SDL SDL2

export PATH="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/$(uname -s | tr A-Z a-z)-x86_64/bin:$PATH"
for abi in arm64-v8a:android-arm64 armeabi-v7a:android-arm x86_64:android-x86_64; do
    to="$PWD/openssl/${abi%%:*}"
    [ -f "$to/lib/libssl.a" ] && continue
    get "https://github.com/openssl/openssl/releases/download/openssl-$SSL/openssl-$SSL.tar.gz" $SSL_SHA256 openssl-$SSL
    rm -rf ssl-build && mkdir ssl-build
    (cd ssl-build && ../openssl-$SSL/Configure "${abi##*:}" -D__ANDROID_API__=$API no-shared no-tests no-apps no-docs no-engine no-legacy \
        --libdir=lib --prefix="$to" >/dev/null && make -s -j"$(getconf _NPROCESSORS_ONLN)" build_libs >/dev/null && make -s install_dev >/dev/null)
done
rm -rf ssl-build openssl-$SSL
