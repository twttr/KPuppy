#!/bin/bash
# The debug APK on an Android emulator with a stand-in KinoPub: keys and fingers, pictures of the screen in build/emulator.
# Needs ANDROID_HOME, KVM and ffmpeg. Fails when the app dies or the film doesn't play.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=build/emulator IMAGE="system-images;android-34;google_apis;x86_64"
mkdir -p $OUT/avd
export ANDROID_AVD_HOME="$PWD/$OUT/avd" # else the two tools may look for it in different places
export PATH="$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$PATH"
get() { (yes || true) | sdkmanager --install "$IMAGE" emulator platform-tools >/dev/null; }
get || get # the image, a gigabyte and more, came broken once
echo no | avdmanager create avd --force -n kpuppy -k "$IMAGE" -d pixel_tablet
emulator -avd kpuppy -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect >$OUT/emulator.log 2>&1 &
trap 'tail -20 $OUT/emulator.log; timeout 20 adb logcat -d >$OUT/logcat.txt; grep "AndroidRuntime: " $OUT/logcat.txt | grep -A25 FATAL | head -60 || true; kill %1 %2 ${KEEPS:-}; wait; rm -rf $OUT/avd || true' EXIT # (the emulator writes there till it has gone)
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
logged() { # waits till the app's log has it, below $2 if that's given
    for _ in $(seq 60); do
        adb logcat -d -s 'KPuppy:*' >$OUT/kpuppy.log
        grep -q "$1" <(sed -n "/${2:-.}/,\$p" $OUT/kpuppy.log) && return
        sleep 1
    done
    tail -60 $OUT/kpuppy.log
    echo "not in the log: $1"
    exit 1
}
keys() { for k; do adb shell input keyevent $k; sleep 0.3; done; }
# The middle of what the system's own views have by that name; they're waited for.
where() {
    for _ in $(seq 20); do
        adb shell rm -f /sdcard/views.xml # (it's left as it was when there's no quiet moment to look at)
        adb shell uiautomator dump /sdcard/views.xml >/dev/null 2>&1 || true
        adb exec-out cat /sdcard/views.xml >$OUT/views.xml || true
        python3 - "$1" $OUT/views.xml <<'END' && return
import re, sys, xml.etree.ElementTree as x
for n in x.parse(sys.argv[2]).iter("node"):
    if sys.argv[1] in (n.get("text"), n.get("content-desc")):
        a, b, c, d = map(int, re.findall(r"\d+", n.get("bounds")))
        if c > a and d > b:
            print((a + c) // 2, (b + d) // 2)
            sys.exit()
sys.exit(1)
END
        sleep 1
    done
    {
        echo "not on the screen: $1; what is:"
        grep -o '\(text\|content-desc\)="[^"]\+"[^>]*bounds="[^"]*"' $OUT/views.xml | sed 's/" .*bounds=/" /' | head -60
        adb logcat -d -s 'KPuppy:*' | tail -40
        adb exec-out screencap -p >$OUT/missing.png
    } >&2
    return 1
}
press() { local at; echo "pressed: $1"; at=$(where "$1"); adb shell input tap $at; }
hold() { local at; echo "held: $1"; at=$(where "$1"); adb shell input swipe $at $at 900; }
begin() {
    adb logcat -c
    adb shell am start -W -n com.kpuppy.app/.KPuppyActivity -e KPUPPY_API http://127.0.0.1:8099 -e KPUPPY_SKIPS http://127.0.0.1:8099 # (else the real introdb.app is asked, and its intro ends the short film early)
    shot 0-sign-in 6
}
begin
for _ in 1 2 3; do # the system's theme changes some time after its start, sooner or later, and the app ends with its first activity: then once more
    for _ in $(seq 60); do
        adb logcat -d -s 'KPuppy:*' >$OUT/kpuppy.log
        if grep -q 'the end;' $OUT/kpuppy.log; then begin; fi
        grep -q 'rows: ' $OUT/kpuppy.log && break
        sleep 1
    done
    logged 'rows: ' # (begun anew, they're as they were the last time)
    shot 1-home 5
    read -r w h < <(adb shell wm size | sed -n 's/.*: \([0-9]*\)x\([0-9]*\)/\1 \2/p')
    adb shell input swipe $((w * 3 / 4)) $((h * 3 / 4)) $((w / 4)) $((h * 3 / 4)) 400
    shot 3-swipe
    touch() { adb shell input tap $(($1 * w / 1920)) $(($2 * w / 1920)); } # as the app counts
    sleep 4
    adb logcat -d -s 'KPuppy:*' >$OUT/kpuppy.log
    grep -q 'the end;' $OUT/kpuppy.log || break
    begin
done
press Catalogue
logged 'asked: .*type=movie&sort=created-'
shot 2-catalogue 5
press 'Newest first'
press Popular
logged 'asked: .*type=movie&sort=views-'
press Home
hold 'Название 10'
shot 3-held 4
keys BACK
sleep 1
press 'Название 10'
logged 'page of title'
shot 4-title 5
press '1. Начало' # by finger, as Android keeps the first key after one for itself
logged 'video: playing, shown'
shot 5-player 8 # its bar has gone
adb shell input swipe $((300 * w / 1920)) $((500 * w / 1920)) $((300 * w / 1920)) $((900 * w / 1920)) 400 # darker
sleep 1
adb shell input swipe $((1600 * w / 1920)) $((900 * w / 1920)) $((1600 * w / 1920)) $((600 * w / 1920)) 400 # louder
keys MEDIA_PLAY_PAUSE # with it what's over the film stays there
logged 'video: paused'
press 'Place in the film' # the middle of its bar
logged "play: a finger's jump"
logged 'level: light'
logged 'level: sound'
shot 6-seek 4
press 'To a TV'
logged 'video: the list of screens'
shot 6-screens 4
keys BACK
keys HOME # the film waits
logged 'in the background'
sleep 2
adb shell am start -W -n com.kpuppy.app/.KPuppyActivity
logged 'back in front'
shot 7-again 4
touch 960 600
logged 'video: playing, shown' 'back in front'
shot 8-goes-on 3
keys MEDIA_PLAY_PAUSE
logged 'video: paused' 'back in front'
keys BACK BACK
shot 9-back
adb shell pidof com.kpuppy.app
# a film kept on the device while another app is in front, a piece and an address refused; then, with the cinema gone, played from there
adb shell am force-stop com.kpuppy.app
KPUPPY_LOADS=1 python3 test/fake_kinopub.py $OUT/cinema 8098 >$OUT/kinopub2.log 2>&1 &
KEEPS=$!
adb reverse tcp:8098 tcp:8098
adb logcat -c
adb shell am start -W -n com.kpuppy.app/.KPuppyActivity -e KPUPPY_API http://127.0.0.1:8098 -e KPUPPY_SKIPS http://127.0.0.1:8098
logged 'rows: '
press 'Название 9'
logged 'page of title'
press Download
shot 10-choice 3
press Download # with the quality and the voice as they are
logged 'loader: status 429'
keys HOME
logged 'loader: stopped, status 403'
sleep 3
adb shell am start -W -n com.kpuppy.app/.KPuppyActivity # (what's asked anew after that is asked in front)
logged 'is there, '
kill $KEEPS
adb shell am force-stop com.kpuppy.app
adb logcat -c
adb shell am start -W -n com.kpuppy.app/.KPuppyActivity -e KPUPPY_API http://127.0.0.1:8098 -e KPUPPY_SKIPS http://127.0.0.1:8098
logged 'downloads: 1'
shot 11-downloads 8
press 'Название 9'
logged 'video: playing, shown'
shot 12-kept 3
# the system's look changes, as with a new wallpaper, and the film isn't begun anew with the app
for bars in gestural threebutton; do
    adb shell cmd overlay enable-exclusive --category com.android.internal.systemui.navbar.$bars
    sleep 3
done
adb logcat -d -s 'KPuppy:*' >$OUT/kpuppy.log
if grep 'the end;' $OUT/kpuppy.log; then exit 1; fi
