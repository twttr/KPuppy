#!/bin/bash
# The app on the simulator of an iPad, or of another device, with a stand-in KinoPub: pictures of the screen in build/simulator (of a phone in build/simulator/phone). Needs ffmpeg. Fails when the app dies or the film doesn't play.
#   simulator.sh <KPuppy.app> [phone]
set -euo pipefail
APP=$(cd "$1" && pwd) ID=com.kpuppy.app OUT=build/simulator${2:+/$2} DEVICE=${2:+iPhone 1[0-9]}
DEVICE=${DEVICE:-iPad mini}
cd "$(dirname "$0")/.."
mkdir -p $OUT/cinema/posters $OUT/cinema/film
cp test/wide.webp $OUT/cinema/wide.jpg
for i in $(seq 24); do
    printf 'p%d\t%d\tНазвание %d / Title %d\n' "$i" $((1950 + i)) "$i" "$i"
    python3 -c "import colorsys, sys; sys.path.insert(0, 'test'); from walk import png
sys.stdout.buffer.write(png(300, 450, [int(255 * c) for c in colorsys.hsv_to_rgb($i / 24, 0.6, 0.6)]))" >"$OUT/cinema/posters/p$i.jpg"
done >$OUT/cinema/catalog.tsv
ffmpeg -loglevel error -y -f lavfi -i testsrc2=size=1280x536:rate=25 -f lavfi -i sine=440 -t 120 -c:v libx264 -preset ultrafast -pix_fmt yuv420p -g 50 -c:a aac \
    -f hls -hls_time 6 -hls_playlist_type vod $OUT/cinema/film/index.m3u8
python3 test/fake_kinopub.py $OUT/cinema >$OUT/kinopub.log 2>&1 &
trap 'kill %1; tail -80 $OUT/kpuppy.log; xcrun simctl shutdown "$SIM" || true' EXIT # (with one still running the next took ten minutes to start)
xcrun simctl list devices available | grep 'iPad\|iPhone'
SIM=$(xcrun simctl list devices available | sed -n "s/.*$DEVICE.*(\([0-9A-F-]\{36\}\)).*/\1/p" | tail -1)
xcrun simctl bootstatus "$SIM" -b >/dev/null
xcrun simctl install "$SIM" "$APP"
export SIMCTL_CHILD_KPUPPY_API=http://127.0.0.1:8099 SIMCTL_CHILD_KPUPPY_SKIPS=http://127.0.0.1:8099
data="$(xcrun simctl get_app_container "$SIM" $ID data)/Library/Application Support/KPuppy/$ID"
mkdir -p "$data" # signed in already: a runner has no GPU, and all takes its time
echo '{"access":"a","refresh":"r","expires":9999999999}' >"$data/tokens.json"
shot() { # once the log has it: a name, what's waited for, how much longer
    for _ in $(seq 240); do
        if grep -q "$2" $OUT/kpuppy.log; then
            sleep "$3"
            xcrun simctl io "$SIM" screenshot --type=jpeg "$OUT/$1.jpg"
            return
        fi
        sleep 1
    done
    echo "not in the log: $2"
    exit 1
}
curl -sS -o /dev/null --retry 30 --retry-delay 2 --retry-connrefused http://127.0.0.1:8099/
# first only till the rows are there: a simulator just started is busy with itself, and its network can take two minutes
xcrun simctl launch --stdout="$PWD/$OUT/out.log" --stderr="$PWD/$OUT/kpuppy.log" "$SIM" $ID
shot 1-home 'rows: as the cinema has them' 5
xcrun simctl terminate "$SIM" $ID
mv $OUT/kpuppy.log $OUT/first.log
# the catalogue's rows; "My list", and a film from it; a film's page; the film from its start; its bar shown, and a jump by it; the list of TVs
script="30000 tab 1;38000 tab 2;39000 said /v1/bookmarks: 200;45000 press 0,0;46000 said items/similar;75000 tap 568,689;80000 said playing, shown;120000 tap 900,300;122000 tap 1240,1048;134000 tap 900,300;136000 tap 1800,80;160000 quit"
# the same on a phone, which stands upright: 660 wide, and the film's bar is so far from the foot, its buttons taking two rows
if [ -n "${2:-}" ]; then
    read -r wide high top <<< "$(sed -n 's/.*the screen: \([0-9]*\) x .*drawn as 660 x \([0-9]*\), \([0-9]*\) free.*/\1 \2 \3/p' $OUT/first.log | tail -1)"
    bar=$((high - top * 660 / wide * 34 / 47 - 283))
    script="30000 tab 1;38000 tab 2;39000 said /v1/bookmarks: 200;45000 press 0,0;46000 said items/similar;75000 tap 200,776;80000 said playing, shown;120000 tap 330,300;122000 tap 500,$bar;134000 tap 330,300;136000 tap 560,80;160000 quit"
fi
export SIMCTL_CHILD_KPUPPY_SCRIPT=$script
xcrun simctl launch --stdout="$PWD/$OUT/out.log" --stderr="$PWD/$OUT/kpuppy.log" "$SIM" $ID
shot 2-title 'page of title' 5
shot 3-player 'video: playing, shown' 8
shot 4-seek "play: a finger's jump" 4
shot 5-screens 'video: the list of screens' 3
for _ in $(seq 60); do
    if grep -q 'the end;' $OUT/kpuppy.log; then exit; fi
    sleep 1
done
exit 1
