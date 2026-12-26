#!/bin/bash
# The debug APK on an Android emulator with a stand-in KinoPub: keys and fingers, pictures of the screen in build/emulator.
# Needs ANDROID_HOME, KVM and ffmpeg. Fails when the app dies or the film doesn't play.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=build/emulator IMAGE="system-images;android-34;google_apis;x86_64"
mkdir -p $OUT/avd
export ANDROID_AVD_HOME="$PWD/$OUT/avd" # else the two tools may look for it in different places
export PATH="$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$PATH"
(yes || true) | sdkmanager --install "$IMAGE" emulator platform-tools >/dev/null
echo no | avdmanager create avd --force -n kpuppy -k "$IMAGE" -d pixel_tablet
emulator -avd kpuppy -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect >$OUT/emulator.log 2>&1 &
trap 'tail -20 $OUT/emulator.log; timeout 20 adb logcat -d >$OUT/logcat.txt; kill %1 %2; rm -rf $OUT/avd' EXIT
mkdir -p $OUT/cinema/posters
cp test/wide.webp $OUT/cinema/wide.jpg
for i in $(seq 24); do
    printf 'p%d\t%d\tНазвание %d / Title %d\n' "$i" $((1950 + i)) "$i" "$i"
    python3 -c "import colorsys, sys; sys.path.insert(0, 'test'); from walk import png
sys.stdout.buffer.write(png(300, 450, [int(255 * c) for c in colorsys.hsv_to_rgb($i / 24, 0.6, 0.6)]))" >"$OUT/cinema/posters/p$i.jpg"
done >$OUT/cinema/catalog.tsv
mkdir -p $OUT/cinema/film
ffmpeg -loglevel error -y -f lavfi -i testsrc2=size=1280x536:rate=25 -f lavfi -i sine=440 -t 120 -c:v libx264 -preset ultrafast -pix_fmt yuv420p -g 50 -c:a aac \
    -f hls -hls_time 6 -hls_playlist_type vod $OUT/cinema/film/index.m3u8
python3 test/fake_kinopub.py $OUT/cinema >$OUT/kinopub.log 2>&1 &
timeout 300 adb wait-for-device shell 'while [ "$(getprop sys.boot_completed)" != 1 ]; do sleep 1; done'
adb reverse tcp:8099 tcp:8099
sleep 30 # a system just started changes its theme, which begins its apps anew
adb shell settings put secure immersive_mode_confirmations confirmed # its dialog would take the keys
adb install android/app/build/outputs/apk/debug/app-debug.apk

shot() { sleep "${2:-2}"; adb exec-out screencap -p >$OUT/$1.png; }
keys() { for k; do adb shell input keyevent $k; sleep 0.3; done; }
adb shell am start -W -n com.kpuppy.app/.KPuppyActivity -e KPUPPY_API http://127.0.0.1:8099
shot 0-sign-in 6
shot 1-home 25
keys DPAD_DOWN DPAD_RIGHT
shot 2-remote
read -r w h < <(adb shell wm size | sed -n 's/.*: \([0-9]*\)x\([0-9]*\)/\1 \2/p')
adb shell input swipe $((w * 3 / 4)) $((h * 3 / 4)) $((w / 4)) $((h * 3 / 4)) 400
shot 3-swipe
touch() { adb shell input tap $(($1 * w / 1920)) $(($2 * w / 1920)); } # as the app counts
touch 200 800
shot 4-title 12
touch 300 960 # its first episode, from the start; by finger, as Android keeps the first key after one for itself
shot 5-player 12
adb shell input swipe $((300 * w / 1920)) $((500 * w / 1920)) $((300 * w / 1920)) $((900 * w / 1920)) 400 # darker
adb shell input swipe $((1600 * w / 1920)) $((900 * w / 1920)) $((1600 * w / 1920)) $((600 * w / 1920)) 400 # louder
touch 900 300
sleep 1
touch 1240 988 # the film's bar
shot 6-seek 4
keys HOME # the film waits
sleep 2
adb shell am start -W -n com.kpuppy.app/.KPuppyActivity
shot 7-again 4
touch 960 600
shot 8-goes-on 3
keys BACK BACK
shot 9-back
adb logcat -d -s KPuppy:* >$OUT/kpuppy.log
adb shell pidof com.kpuppy.app
grep -q 'video: playing, shown' $OUT/kpuppy.log
grep -q "play: a finger's jump" $OUT/kpuppy.log
grep -q 'level: light' $OUT/kpuppy.log
grep -q 'level: sound' $OUT/kpuppy.log
grep -q 'back in front' $OUT/kpuppy.log
sed -n '/back in front/,$p' $OUT/kpuppy.log | grep -q 'video: playing, shown'
