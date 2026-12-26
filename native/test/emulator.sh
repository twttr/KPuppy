#!/bin/bash
# The debug APK on an Android emulator with a stand-in KinoPub: keys and fingers, pictures of the screen in build/emulator.
# Needs ANDROID_HOME and KVM. Fails when the app dies or doesn't get as far as its rows.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=build/emulator IMAGE="system-images;android-34;google_apis;x86_64"
mkdir -p $OUT
export PATH="$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$PATH"
(yes || true) | sdkmanager --install "$IMAGE" emulator platform-tools >/dev/null
echo no | avdmanager create avd --force -n kpuppy -k "$IMAGE" -d pixel_tablet
emulator -avd kpuppy -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect >$OUT/emulator.log 2>&1 &
trap 'adb logcat -d >$OUT/logcat.txt || true; adb emu kill || true; kill %2 2>/dev/null || true' EXIT
mkdir -p $OUT/cinema/posters
cp test/wide.webp $OUT/cinema/wide.jpg
for i in $(seq 24); do
    printf 'p%d\t%d\tНазвание %d / Title %d\n' "$i" $((1950 + i)) "$i" "$i"
    python3 -c "import colorsys, sys; sys.path.insert(0, 'test'); from walk import png
sys.stdout.buffer.write(png(300, 450, [int(255 * c) for c in colorsys.hsv_to_rgb($i / 24, 0.6, 0.6)]))" >"$OUT/cinema/posters/p$i.jpg"
done >$OUT/cinema/catalog.tsv
python3 test/fake_kinopub.py $OUT/cinema >$OUT/kinopub.log 2>&1 &
timeout 300 adb wait-for-device shell 'while [ "$(getprop sys.boot_completed)" != 1 ]; do sleep 1; done'
adb reverse tcp:8099 tcp:8099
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
adb shell input tap $((w / 2)) $((h * 3 / 4))
shot 4-title 4
keys DPAD_CENTER
shot 5-player 5
keys BACK BACK
shot 6-back
keys HOME
sleep 2
adb shell am start -W -n com.kpuppy.app/.KPuppyActivity
shot 7-again 3
adb logcat -d -s KPuppy:* >$OUT/kpuppy.log
adb shell pidof com.kpuppy.app
grep -q 'first frame' $OUT/kpuppy.log
