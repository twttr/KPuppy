#!/usr/bin/env python3
"""The whole app, built with CHECK=1, walked through its screens by a script on a stand-in KinoPub: an error with memory fails it.
Needs xvfb-run and Mesa. KPUPPY_SHOTS=<folder> keeps the pictures of the screens and what KinoPub was asked for, for same.py."""
import concurrent.futures, os, re, struct, subprocess, sys, tempfile, time, zlib

here = os.path.dirname(os.path.abspath(__file__))
KEYS = """1500 Return;2300 Right;2350 Right;2400 Return;3000 Down;3100 Return;3400 Down;3500 Return;3900 Escape;4000 Right;4100 Return;4400 Return;
4600 Left;4700 Left;4800 Return;5400 Right;5500 Return;6300 Escape;6500 Down;6600 Right;6700 Return;6750 Down;7200 Return;7500 Escape;
7600 Escape;7650 Escape;8000 Down;8100 Return;8800 Down;8900 Right;8950 Right;9000 Down;9100 Right;9200 y;9500 y;9600 Right;
9700 Return;10500 Escape;10700 Down;10800 Right;10900 Return;10950 Escape;11000 Return;11010 Return;11020 Escape;11030 Escape;11500 0;
11800 Escape;12000 Escape;12400 Down;12500 Down;12600 Down;12800 measure;13000 shot /dev/null;13500 quit"""
# the player: an episode that ends in 2 s, the next one, its voices, subtitles, quality, the one after it, subtitles that aren't there
PLAYER = """1000 Right;1400 Return;2600 Return;6300 shot /dev/null;7000 Return;9000 Down;9100 Return;9200 Down;9300 shot /dev/null;9400 Return;11000 S;
11100 Down;11200 Down;11300 Return;12500 shot /dev/null;13000 V;13100 Escape;13300 S;13400 Up;13500 Escape;13600 Right;13700 Return;13800 Down;
13900 Return;15900 Right;16000 Return;18000 S;18100 Down;18200 Down;18300 Return;19000 Escape;19100 Escape;20000 quit"""
# a film that doesn't play in any way
FAILS = "1000 Right;1400 Return;2600 Return;9500 shot /dev/null;9700 Escape;10000 quit"
# the menu, every part of it, each setting, and out of the account
MENU = """500 Up;600 Right;700 Return;1500 Down;1600 Up;1700 Up;1800 Right;1900 Return;2700 Up;2800 Right;2900 Return;3700 Up;3800 Right;3820 Right;3840 Right;3900 Return;
4500 Return;4600 Up;4700 Return;4800 Down;4900 Return;5000 Down;5100 Return;5110 Down;5120 Return;5130 Down;5140 Return;5150 Down;5160 Return;5170 Down;5180 Return;5190 Down;5195 Return;5200 Down;5300 Return;5400 Down;5500 Return;5600 Down;5700 Return;5900 shot /dev/null;
6000 Down;6050 Down;6100 Down;6150 Down;6200 Down;6300 Return;6400 Down;6500 Return;6550 Escape;6600 Escape;7500 Up;7550 Right;7600 Right;7650 Right;7700 Right;7720 Right;7740 Right;7800 Return;
8000 Up;8100 Down;8200 Down;8250 Down;8300 Down;8350 Down;8400 Down;8450 Down;8500 Down;8550 Down;8560 Down;8570 Down;8580 Down;8600 Return;8700 Down;8720 Down;8740 Return;8900 shot /dev/null;9000 Down;9100 Return;9300 Return;10400 quit"""
# the catalogue: a genre, its filters, pages, a title and back; the search: letters, a title, nothing found, no answer
CATALOGUE = """200 Up;300 Right;400 Return;1200 Down;1220 Down;1250 Right;1300 Return;1900 shot /dev/null;2000 Up;2100 Right;2200 Return;2300 Down;2400 Return;2900 Up;
2950 Right;3000 Return;3050 Down;3100 Return;3500 Down;3550 Down;3600 Down;3650 Down;3700 Down;3750 Down;3800 Down;3850 Down;3900 Down;3950 Down;4000 Down;4050 Down;4100 Down;4150 Down;4200 Down;4250 Down;
4300 Down;4350 Down;4400 Down;4450 Down;4500 Return;5200 Escape;5300 Escape;5500 Escape;5600 Up;5700 Left;5800 Return;6000 Return;6050 Down;6100 Return;7300 shot /dev/null;
7400 Down;7450 Down;7500 Down;7550 Down;7600 Return;8200 Escape;8300 Escape;8400 Up;8450 Right;8500 Right;8550 Right;8600 Right;8630 Right;8650 Return;9500 Return;10500 Up;11000 quit"""
# the series' filters: a rating, 4K, finished ones; films have no such last one, so Right goes from 4K to the order
FILTERS = """200 Up;250 Right;300 Right;350 Return;1000 Down;1050 Down;1100 Return;1900 Up;2000 Right;2050 Right;2100 Right;2150 Return;2200 Down;2250 Down;2300 Return;
2500 Right;2550 Return;2600 Down;2650 Return;2800 Right;2850 Return;2900 Down;3300 shot /dev/null;3400 Return;3500 Right;3550 Return;3600 Down;3650 Return;3900 Escape;
4000 Up;4050 Up;4080 Up;4100 Left;4150 Return;4800 Down;4850 Down;4900 Return;5500 Up;5550 Right;5600 Right;5650 Right;5700 Right;5750 Right;5800 Return;5850 Down;5900 Return;7200 shot /dev/null;7300 quit"""
# the TV's keyboard: its key is the last of the digits' row
TV_KEYS = """200 Up;250 Left;300 Return;600 Down;650 Down;700 Down;750 Left;800 Return;900 type Ой;950 Clear;1000 type Тьма;1200 Backspace;1250 y;1300 Return;2700 shot /dev/null;2800 Return;3800 quit"""
# TV channels, the history, a folder, a collection
REST = """200 Up;250 Right;300 Right;350 Right;400 Right;450 Return;1300 Right;1350 Down;1400 Return;2200 Return;2400 Escape;2500 Up;2550 Up;2600 Right;2650 Return;
3400 Right;3500 Return;4100 Escape;4200 Down;4250 Down;4300 Return;5000 Right;5050 Down;5100 shot /dev/null;5200 Return;5800 Escape;5900 Escape;6000 Right;6050 Right;6100 Return;
6600 shot /dev/null;6700 Escape;6800 Escape;7500 Up;7550 Right;7600 Right;7650 Right;7700 Return;8500 Down;8600 Right;8700 Return;9500 Return;10200 Escape;10300 Escape;10600 quit"""
# the red key: a title out of the history, a new folder, away with it, and a title out of another
CHANGES = """200 Up;250 Right;300 Right;350 Right;400 Right;450 Right;500 Return;1500 V;1700 V;2700 Down;2800 Down;2900 Right;3000 Right;3100 Right;
3300 shot /dev/null;3400 Return;3900 Return;4000 Right;4100 Return;4200 Up;4300 Down;4400 Down;4500 Down;4600 Left;4650 Left;4700 Left;4900 shot /dev/null;5000 Return;
6500 V;6700 V;7900 Left;8000 Left;8100 Left;8200 Return;9000 Right;9200 V;10000 shot /dev/null;10200 Escape;11500 shot /dev/null;11600 quit"""
# a vote for the title, a second one that isn't counted
VOTES = """500 Return;1500 shot /dev/null;1600 Left;%s2300 Return;2800 Left;2900 Return;3400 shot /dev/null;3600 quit""" % "".join("%d Right;" % t for t in range(1700, 2050, 50))
# the title's people: an actor's films, a new choice while posters come, one of them opened, someone with none, similar ones again; a whole season
PEOPLE = """100 Down;500 Return;2000 Right;2050 Right;2100 Right;2150 Right;2200 Right;2300 Return;2400 Down;2450 Down;2500 Return;2900 shot /dev/null;
3000 Up;3050 Up;3060 Up;3100 Return;3150 Down;3200 Return;3700 Return;5000 Escape;5100 Up;5150 Up;5160 Up;5200 Return;5250 Down;5300 Down;5350 Down;5400 Down;5450 Down;5460 Down;
5500 Return;6000 Return;6100 Return;7000 Up;7050 Up;7100 y;7300 y;8500 shot /dev/null;9000 y;9200 Down;9300 y;9500 Escape;10500 quit"""
# the remote's other keys: pause, play, forward, the next episode and the one before; a film left by closing the app; channels up and down, the one watched last first
MEDIA = """1000 Right;1400 Return;2600 Return;5000 Pause;5200 AudioPlay;5300 F12;5400 F12;5500 AudioNext;5600 shot /dev/null;6500 PageUp;8500 PageDown;10500 AudioNext;12500 quit"""
CHANNELS = """200 Up;250 Right;300 Right;350 Right;400 Right;450 Return;1300 Right;1400 Return;2200 Up;3000 Down;3400 PageDown;3800 PageDown;4600 AudioStop;5000 shot /dev/null;5200 quit"""
PERSON = "200 Up;250 Left;300 Return;600 Down;650 Down;700 Down;750 Left;800 Return;900 type Нолан;2500 Return;2700 Right;2750 Right;2800 Right;2850 Right;2900 shot /dev/null;3000 Return;4000 quit"
# the stream breaks off, then stands still: the film goes on each time
BREAKS = "1000 Return;2300 Return;6000 shot /dev/null;42500 quit"
# only the third server has the films, and in the end KinoPub stays with it
SERVERS = "1000 Return;2300 Return;5000 shot /dev/null;13000 quit"
# an intro passed over, a season's list, how subtitles look, the credits (Back from how they look is to their list, then out of it, then off the buttons)
EXTRAS = """1000 Right;1400 Return;2600 Return;4500 shot /dev/null;4600 Return;6200 Down;6300 S;6400 Down;6450 Down;6500 Return;7500 S;7550 Down;7600 Down;7650 Down;7700 Return;
7800 Return;7900 Down;7950 Right;8000 Down;8050 Return;8100 Down;8150 Right;8200 Right;8250 Left;8400 shot /dev/null;8500 Escape;8550 Escape;8600 Escape;10500 shot /dev/null;10600 Return;
12500 Down;12600 Right;12700 Right;12800 Right;12900 Return;13000 Right;13100 Right;13200 Left;13250 Down;13400 shot /dev/null;13500 Return;15500 quit"""
# OK held: a film watched, then out of the history; a series followed, its episode watched, in a folder; what it's about, whole
HOLD = """500 hold;1500 shot /dev/null;1600 Down;1650 Down;1670 Down;1700 Return;2300 Down;2350 Return;2400 Return;3600 Right;3700 hold;4700 Down;4750 Down;4770 Down;4800 Return;5400 Down;
5450 Return;6000 Up;6050 Up;6100 Return;7000 shot /dev/null;7100 Return;7600 Escape;7700 Escape;7900 Return;9000 Up;9400 shot /dev/null;9500 Down;9700 Down;9750 Down;
9800 Down;9850 hold;10800 shot /dev/null;10900 Escape;11000 Escape;11500 quit"""
HOME = "2500 quit"
# the pointer: a title's page, a folder, a season, an episode, the film paused; then the settings, the search, a channel, a catalogue's filter
POINTER = """1000 click 452,800;2700 shot /dev/null;2750 click 1010,688;3500 shot /dev/null;3550 click 960,505;4300 Escape;4400 hold 280,960;5500 shot /dev/null;5600 Escape;5700 Up;5800 Up;
6700 click 344,800;7300 shot /dev/null;7400 click 280,960;8800 click 960,400;9200 shot /dev/null;9300 click 260,1005;9800 click 300,700;10400 Escape;10600 Escape;11600 hold 452,800;13000 shot /dev/null;13100 Escape;13600 quit"""
POINTED = """200 click 1260,80;1200 click 500,566;1400 click 500,206;1800 shot /dev/null;1900 click 1400,226;2300 click 160,80;3000 shot /dev/null;3100 click 230,300;3200 click 320,300;
4600 click 200,680;5600 shot /dev/null;5700 Escape;6200 click 964,80;7200 click 200,300;8200 shot /dev/null;8300 Escape;8400 Escape;9000 click 500,80;10000 Down;10200 Down;
10900 click 452,800;12000 shot /dev/null;12100 click 300,80;12500 shot /dev/null;12600 click 500,240;13600 click 452,300;14600 shot /dev/null;14700 quit"""
WEBP = "300 Right;2500 shot /dev/null;2600 quit"  # wide pictures as most of KinoPub's are
# the other cinema: from KinoPub to its sign-in, back, there again and in; rows KinoPub doesn't have, a collection, and back
OTHER = """200 click 1450,80;1200 shot /dev/null;1300 Left;3000 Up;%s3400 Return;5000 shot /dev/null;12000 Down;12100 Down;12500 shot /dev/null;
12600 click 838,80;19600 shot /dev/null;19700 Down;19800 Down;19900 Down;19950 Down;20500 shot /dev/null;20600 Return;24600 shot /dev/null;24700 Escape;25000 Up;25050 Up;25100 Up;25150 Up;25170 Up;%s25500 Return;27500 shot /dev/null;27600 quit""" % (
    "".join("%d Right;" % t for t in range(3050, 3400, 50)), "".join("%d Right;" % t for t in range(25200, 25500, 50)))
# there: a genre's films, one country's and only 4K; the search; the settings
# (the part's rows get their time: one of the requests for them is refused at first, and asked once more)
SEARCHED = """200 click 501,80;5500 Down;5550 Down;5600 Right;5650 Return;7500 shot /dev/null;7600 Down;7700 Down;9000 Up;9050 Up;9100 Up;9150 Right;9200 Return;9250 Down;9300 Return;11000 Right;11050 Right;11100 Return;11150 Down;11200 Return;
13000 shot /dev/null;13100 Right;13150 Return;13400 shot /dev/null;13500 Escape;13600 Escape;14000 click 164,80;15000 click 300,250;15200 click 468,318;17000 shot /dev/null;17100 click 1000,80;20500 shot /dev/null;20600 click 1122,80;22100 Down;22150 Down;22200 Down;22500 shot /dev/null;22600 quit"""
# there: a film's page, its people, the film, another voice of the stream's, another source, a voice that's a video of its own, a lower quality; then a series
THERE = """300 Down;600 Right;700 Return;4500 shot /dev/null;4600 Right;4630 Right;4660 Right;4700 Return;4900 shot /dev/null;5000 Down;5050 Down;5100 Return;7000 shot /dev/null;7100 Up;7200 Up;7250 Left;7270 Left;7290 Left;7300 Return;11000 shot /dev/null;
11100 V;11200 Down;11300 shot /dev/null;11400 Return;12000 Down;12100 Right;12200 Right;12250 shot /dev/null;12300 Return;12400 Down;12500 Return;17500 V;17600 Down;17700 shot /dev/null;17800 Return;22500 shot /dev/null;22600 Escape;22700 Escape;22800 Escape;23500 quit"""
SERIES = """300 Down;400 Right;500 Right;600 Right;700 Right;800 Return;5000 shot /dev/null;5100 Down;5200 Down;5300 Right;5400 Return;9500 shot /dev/null;9600 PageUp;14000 Escape;17000 shot /dev/null;17500 quit"""
START = 4000  # ms for the first screen to come, on a slow machine
WANTED = ["/v1/device/notify: 200", "page of title", "play: ", "/v1/watching/toggle: 200", "/v1/bookmarks/add: 200", "/v1/bookmarks/add: 500", "picture of the screen", "parts, ms", "the end;"]
PLAYED = ["master-v1a1.m3u8?loc=2, voice -1, from 1834000 ms", "voice 2 of 10", "1080p/master-v1a2.m3u8?loc=2, voice -1", "subtitles: status 200, 3000 lines",
          "720p/master-v1a2.m3u8?loc=2, voice -1", "video 4, season 1", "subtitles: status 404", "the end;"]


# there: the TV can't play its 4K file, and goes on in a lower quality from the same source
UNFIT = """300 Return;3500 Return;8000 shot /dev/null;8100 quit"""
# there: 4K breaks off twice, or stands still again and again, and it goes on in 1080p
SLOW = "300 Return;3500 Return;43500 shot /dev/null;44000 quit"
# there, the account: a film into the bookmarks and marked as watched, another left in the middle, an episode marked; My list, and the history without the first
ACCOUNT = """300 Return;3500 Right;3600 Return;4500 Right;4600 Return;5500 shot /dev/null;5600 Escape;6000 Right;6100 Return;9000 Return;17000 Escape;17100 Escape;18500 shot /dev/null;
19000 click 955,80;22000 shot /dev/null;22100 V;22300 V;28500 shot /dev/null;28600 Down;29000 shot /dev/null;29100 quit"""


def png(w, h, colour):
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress((b"\0" + bytes(colour) * w) * h)) + chunk(b"IEND", b""))


def walk(number, keys, wanted, more):
    """One run on a KinoPub of its own; what went wrong, or None."""
    port = 8090 + number
    with tempfile.TemporaryDirectory() as d:
        shots = os.environ.get("KPUPPY_SHOTS") or d
        os.mkdir(d + "/posters")
        open(d + "/posters/p.jpg", "wb").write(png(300, 450, (150, 60, 40)))
        webp = more.pop("WEBP", None)
        open(d + "/wide.jpg", "wb").write(open(here + "/wide.webp", "rb").read() if webp else png(1280, 720, (40, 60, 150)))
        open(d + "/catalog.tsv", "w").write("".join("p\t%d\tНазвание %d / Title %d\n" % (1950 + i, i, i) for i in range(24)))
        settings = more.pop("KPUPPY_SETTINGS", None)
        if settings:
            open(d + "/settings.json", "w").write(settings)
        there = more.pop("VOKINO", None)  # "in": signed in there already
        if there in ("in", "gone"):
            open(d + "/vokino.json", "w").write('{"token":"%s","email":"kinoman","device":"7"}' % ("gone" if there == "gone" else "t0k+en="))
        first, before = more.pop("FIRST", None), more.pop("BEFORE", "6000 quit")  # what the run before does
        # signed in already: the sign-in has its own test
        open(d + "/tokens.json", "w").write('{"access":"a","refresh":"r","expires":%s}' % more.pop("EXPIRES", "9999999999"))
        server = subprocess.Popen([sys.executable, here + "/fake_kinopub.py", d, str(port)], env=dict(os.environ, KPUPPY_ASKED="%s/%02d.asked" % (shots, number), **more))
        second = there and subprocess.Popen([sys.executable, here + "/fake_vokino.py", d, str(port + 100)], env=dict(os.environ, KPUPPY_ASKED="%s/%02d.vokino" % (shots, number)))
        shares = more.pop("SHARED", None) and subprocess.Popen(["node", here + "/../../server/local.mjs", str(port + 200)], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        if shares:
            shares.stdout.readline()  # it's ready
            more = dict(more, KPUPPY_SHARED="http://127.0.0.1:%d" % (port + 200))
        if more.pop("OUT", None):
            os.remove(d + "/tokens.json")
        places = more.pop("PLACES", None)  # no folder is named: the sign-in is in the second of two, and the first can be written too
        if places:
            os.makedirs(d + "/home/.com.kpuppy.app")
            os.rename(d + "/tokens.json", d + "/home/.com.kpuppy.app/tokens.json")
            more = dict(more, KPUPPY_DATA="", HOME=d + "/home", XDG_DATA_HOME=d + "/xdg")
        try:
            script = re.sub(r"\d+(?= )", lambda t: str(int(t.group()) + START), keys.replace("\n", ""))
            count = iter(range(100))
            script = re.sub("/dev/null", lambda _: "%s/%02d-%02d.ppm" % (shots, number, next(count)), script)
            env = dict(os.environ, KPUPPY_API="http://127.0.0.1:%d" % port, KPUPPY_VOKINO="127.0.0.1:%d" % (port + 100), KPUPPY_SCRIPT=script, KPUPPY_SKIPS="http://127.0.0.1:%d" % port, ASAN_OPTIONS="detect_leaks=0", **{"KPUPPY_DATA": d, **more})
            if first:  # a run before this one, whose rows and pictures are there at once; then KinoPub may be gone
                subprocess.run(["xvfb-run", "-a", "-s", "-screen 0 1920x1200x24", here + "/../build/host/kpuppy"], env=dict(env, KPUPPY_SCRIPT=before), timeout=120, stdout=subprocess.DEVNULL)
                if first == "gone":
                    server.kill()
            run = subprocess.run(["xvfb-run", "-a", "-s", "-screen 0 1920x1200x24", here + "/../build/host/kpuppy"], env=env, timeout=120,
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
            if webp:  # its green is behind the words, at the right
                with open("%s/%02d-00.ppm" % (shots, number), "rb") as f:
                    f.seek(-1920 * 1080 * 3 + (200 * 1920 + 1600) * 3, 2)
                    r, g, b = f.read(3)
                run.stdout += "WebP is %s\n" % ("there" if g > 2 * r and g > 2 * b else "not there: %d %d %d" % (r, g, b))
        finally:
            server.kill()
            for other in (second, shares):
                if other:
                    other.kill()
    missing = [w for w in wanted if (w.lstrip("!") in run.stdout) == (w[0] == "!")]  # "!": what mustn't be there
    if os.environ.get("KPUPPY_SHOTS"):
        open("%s/%02d.log" % (shots, number), "w").write(run.stdout)
    if run.returncode or missing:
        return "%s\nwalk %d: exit status %d, not in the log: %s" % (run.stdout, number, run.returncode, missing)
    print("walk %d: ok, %d answers" % (number, run.stdout.count(": 200")))


# fingers, on a tablet's higher screen: rows, a page, the player's bar and buttons, the search's field, the list of filters
TOUCH = """300 shot /dev/null;400 drag 1200,800,500,800;1100 shot /dev/null;1200 drag 600,900,600,350;2200 shot /dev/null;2300 tap 730,800;4000 shot /dev/null;
4100 drag 900,900,900,500;5000 shot /dev/null;5100 drag 1200,520,500,520;6000 shot /dev/null;6100 drag 900,500,900,900;6900 tap 200,688;9500 tap 900,300;10200 shot /dev/null;
10300 tap 960,988;10900 shot /dev/null;11000 tap 960,600;11200 drag 700,988,1100,988;12000 shot /dev/null;12200 tap 48,80;13100 tap 48,80;13900 tap 140,80;14600 shot /dev/null;14700 tap 400,170;15100 type мат;17200 shot /dev/null;
17300 drag 600,900,600,300;18200 shot /dev/null;18300 tap 730,600;19900 tap 48,80;20500 tap 1240,80;21900 shot /dev/null;22000 quit"""

# (the page opens at the episode that's begun, the third, so the second is the first in sight)
# a finger held on an episode opens its menu, once however it trembles; the page moves only as far as there's something below; then the film: two taps at a side, a finger up it
GESTURES = """1200 drag 600,900,600,350;2300 tap 945,800;4500 shot /dev/null;4600 drag 900,900,900,500;5600 shot /dev/null;5700 drag 900,500,900,900;6700 down 300,960;7400 move 302,961;7450 move 299,960;7500 move 301,962;7600 move 300,960;7700 up 300,960;8300 shot /dev/null;
8400 tap 900,620;9400 shot /dev/null;9500 down 300,960;10200 move 302,961;10300 up 300,960;10900 tap 900,540;14000 tap 1500,500;14120 tap 1500,500;14300 tap 1500,500;14400 shot /dev/null;15800 tap 300,500;15920 tap 300,500;
17500 drag 300,900,300,500;17600 shot /dev/null;19000 drag 1600,500,1600,900;19100 shot /dev/null;20500 tap 300,500;21100 shot /dev/null;21200 tap 1232,1123;21900 shot /dev/null;22000 drag 1232,900,1232,600;22800 tap 1232,1123;23500 shot /dev/null;26000 quit"""

# a film sent to a TV by the button in the corner, and taken back
CAST = "1500 drag 1400,900,500,900;3000 tap 200,900;5600 tap 200,688;10000 tap 900,300;10800 tap 1800,80;11500 shot /dev/null;12000 drag 1600,900,1600,500;12600 shot /dev/null;17000 tap 1800,80;17600 shot /dev/null;18000 quit"

RENEW = "3000 Return;5000 quit"
RUNS = ((KEYS, WANTED, {}), (PLAYER, PLAYED, {"KPUPPY_FILM_MS": "1836000"}),
        (FAILS, ["6 of 6", "look: its first stream: status 200", "look: its first piece: status 403", "the end;"], {"KPUPPY_FAIL": "http"}),
        (MENU, ["/v1/device/77/settings: 200", "settings: 4K 0", "settings: 4K 1", "the TV out of the account's list: status 200", "sign-in code: status 200", "the end;"], {}),
        (CATALOGUE, ["catalogue: movie, genre 1", "/v1/countries: 200", "/v1/items/search: 200", "page of title", "/v1/items/search: 500", "the end;"], {}),
        (REST, ["/v1/tv: 200", "play: channel", "/v1/history: 200", "page of title", "/v1/bookmarks/1: 200", "/v1/collections/view: 200", "the end;"], {}),
        (TV_KEYS, ["the TV's keyboard: asked for", "the TV's keyboard: 8 bytes", "backspace", "the TV's keyboard: let go", "the TV's keyboard: cleared", "/v1/items/search: 200", "page of title", "the end;"], {}),
        (CHANGES, ["/v1/history/clear-for-item: 200", "/v1/bookmarks/create: 200", "/v1/bookmarks/remove-folder: 200", "/v1/bookmarks/remove-item: 200", "row 0: anew, 9", "row 2: anew, 5", "row 2: anew, 4", "the end;"], {}),
        (PEOPLE, ["/v1/items: 200", "/v1/watching/toggle: 200", "row 1: anew, ", "the end;"], {}),
        (VOTES, ["vote -1: {\"voted\": true", "vote 1: {\"voted\": false", "/v1/items/vote: 200", "the end;"], {}),
        (FILTERS, ["type=serial&sort=views-&perpage=48&page=1&conditions%5B0%5D=kinopoisk_rating%3E%3D7&quality=4&finished=1", "asked: /v1/items?type=movie&sort=views-&perpage=48&page=1\n", "the end;"], {}),
        (MEDIA, ["voice -1, from 0 ms", "mark: 1852 s of video 3, season 1", "/v1/watching/marktime: 200", "the end;"], {}),
        (CHANNELS, ["live1.m3u8", "live2.m3u8", "live5.m3u8", "live19.m3u8", "the end;"], {"KPUPPY_SETTINGS": '{"channels":[6]}'}),
        (PERSON, ["page of title 7", "the end;"], {}),
        (BREAKS, ["play: broke off at ", "once more in 300 ms", "once more in 2000 ms", "the end;"], {"KPUPPY_BREAK": "1"}),
        (SERVERS, ["another server: the same one, asked anew: status 403", "another server: Россия: status 403", "another server: Германия: status 200", "master-v1a1.m3u8?loc=3, voice", "the end;"], {"KPUPPY_FAIL": "loc=2"}),
        (EXTRAS, ["intro to 1900, credits from 1903 s", "voice 6 of 10", "from 0 ms", "season 2, episode 2", "play: the cinema was asked ahead", "the end;"], {"KPUPPY_SETTINGS": '{"voice":"eng"}'}),
        (HOLD, ["menu of title 4", "menu of title 5", "/v1/history/clear-for-item: 200", "/v1/watching/togglewatchlist: 200", "/v1/watching/toggle: 200", "/v1/bookmarks/add: 200", "page of title 5", "the subscription ends in 2 days", "the end;"], {"KPUPPY_ENDS": str(int(time.time()) + 3 * 86400 - 600)}),
        (HOME, ["rows: as they were the last time", "the end;"], {"FIRST": "there"}),
        (HOME, ["rows: as they were the last time", "no connection", "the end;"], {"FIRST": "gone"}),
        (POINTER, ["page of title 5", "menu of episode", "/v1/bookmarks/add: 200", "play: season 2, episode 1", "voice 5 of 10", "menu of title 8", "the end;"], {}),
        (POINTED, ["/v1/device/77/settings: 200", "/v1/items/search: 200", "play: channel", "&genre=1&country=1", "page of title 50", "the end;"], {}),
        (WEBP, ["WebP is there", "the end;"], {"WEBP": "1"}),
        (OTHER, ["cinema: VoKino", "VoKino's sign-in: done", "cinema: Кинопаб", "/v2/compilations/content/", "the end;"], {"VOKINO": "out"}),
        (SEARCHED, ["&genre=%D0%B1", "&country=%D0%A1%D0%A8%D0%90&uhd=true", "/v2/search: 200", "/v2/check_auth: 200", "the end;"], {"VOKINO": "in", "KPUPPY_SETTINGS": '{"cinema":"v"}'}),
        (THERE, ["1080p-dub.mkv", "3 voices in the stream, the 1. of them, Dub, iTunes", "video: voice 1 of the stream", "1080p-dub.m3u8", "1080p-cube.m3u8", "the end;"], {"VOKINO": "in", "KPUPPY_SETTINGS": '{"cinema":"v"}'}),
        (SERIES, ["play: season 1, episode 2", "play: season 1, episode 3", "_1_3-1080p-dub.mkv", "1080p http , 1 of 3", "Cinemeta, status 200: tt0944947", "intro to 1900, credits from 1903 s", "the end;"], {"VOKINO": "in", "KPUPPY_SETTINGS": '{"cinema":"v"}'}),
        (ACCOUNT, ["/v2/bookmarks/add: 200", "/v2/timeline/watch: 200", "mark: ", "/v2/timeline/unwatch: 200", "/v2/timeline/list: 200", "/v2/bookmarks/bookmark_list: 200", "row 0: anew, 1", "the end;"], {"VOKINO": "in", "KPUPPY_SETTINGS": '{"cinema":"v"}'}),
        (UNFIT, ["play: 2160p http HDR, 3 of 3", "play: 1080p http , 1 of 3", "status 200, 1000 bytes", "the end;"], {"VOKINO": "in", "KPUPPY_FAIL": "2160p", "KPUPPY_SETTINGS": '{"cinema":"v","quality":"2160p"}'}),
        (SLOW, ["play: 2160p http HDR", "once more in 300 ms", "once more in 2000 ms", "play: 1080p http , 1 of 3", "the end;"], {"VOKINO": "in", "KPUPPY_BREAK": "2", "KPUPPY_SETTINGS": '{"cinema":"v","quality":"2160p"}'}),
        (SLOW, ["play: 2160p http HDR", "stood still for too long at 6 s", "play: 1080p http , 1 of 3", "the end;"], {"VOKINO": "in", "KPUPPY_SLOW": "2160p", "KPUPPY_SETTINGS": '{"cinema":"v","quality":"2160p"}'}),
        (TOUCH, ["page of title", "play: a finger's jump to", "the TV's keyboard: asked for", "/v1/items/search: 200", "the end;"], {"KPUPPY_TOUCH": "1", "KPUPPY_H": "1200"}),
        (GESTURES, ["menu of episode", "/v1/watching/toggle: 200", "play: 10 s by taps", "play: 20 s by taps", "play: -10 s by taps", "level: light 1.00", "level: sound 0.00", "play: season 1, episode 2", "!episode 1", "!episode 3", "!episode 4", "!episode 5", "the end;"], {"KPUPPY_TOUCH": "1", "KPUPPY_H": "1200"}))
# the token is out of date. What's on the way answers the renewal with a 400 of its own: the sign-in stays. KinoPub refuses it: the code is asked for.
# One address answers 401 whatever the token: the sign-in stays too
# a film gone on with, then asked from its start by the player's offer; the same from the page's button, and back to where it was
ANEW = "1000 Return;2300 Return;6000 Return;9000 Escape;10000 Right;10100 Return;14000 Return;17000 shot /dev/null;17500 quit"
RUNS += ((CAST, ["video: shown on a TV", "video: shown here", "the end;"], {"KPUPPY_TOUCH": "1", "KPUPPY_H": "1200", "KPUPPY_AIRPLAY": "1"}),)
# a phone with a camera in its screen: a film, a jump, the voices; the settings, longer than the screen
PHONE = """1500 drag 1300,500,500,500;2600 tap 200,500;5000 shot /dev/null;5100 tap 200,560;6000 said play: 1080p;9500 tap 750,200;10300 tap 900,568;11300 shot /dev/null;11400 tap 200,704;12300 shot /dev/null;12400 Escape;13000 Escape;
13600 Escape;15000 Escape;17000 tap 1130,720;17600 tap 1000,550;18500 drag 500,600,500,200;20000 shot /dev/null;20500 quit"""
RUNS += ((PHONE, ["drawn as 1500 x 780", "page of title", "play: a finger's jump to", "the end;"], {"KPUPPY_TOUCH": "1", "KPUPPY_PHONE": "1", "KPUPPY_W": "1688", "KPUPPY_H": "780", "KPUPPY_SIDE": "94"}),)
# upright: the bar at the foot and its list of the other parts, a catalogue and one of its filters; an episode, the bar, the list of qualities, sent to a TV, turned
UPRIGHT = """1500 tap 567,1261;2300 shot /dev/null;2400 tap 450,945;4300 drag 300,900,300,600;6000 shot /dev/null;6100 tap 120,700;9000 tap 100,164;9800 shot /dev/null;9900 tap 400,900;10800 shot /dev/null;11000 tap 48,80;
11800 tap 91,1261;13500 tap 120,950;15500 shot /dev/null;15600 tap 200,690;16500 said play: 1080p;21000 tap 330,300;21700 tap 500,930;22500 tap 120,1140;23300 shot /dev/null;
23400 tap 330,200;23900 tap 560,80;25000 shot /dev/null;25100 turn;26100 shot /dev/null;26200 turn;27200 Escape;28200 Escape;30000 shot /dev/null;30500 quit"""
RUNS += ((UPRIGHT, ["drawn as 660 x 1348", "/v1/items?type=", "page of title", "play: a finger's jump to", "video: shown on a TV", "drawn as 1500 x 780", "the end;"], {"KPUPPY_TOUCH": "1", "KPUPPY_PHONE": "1", "KPUPPY_W": "780", "KPUPPY_H": "1688", "KPUPPY_SIDE": "94"}),)
# a tablet, upright and then turned: a title from the row, and back
RUNS += (("1500 shot /dev/null;2500 tap 300,700;5000 shot /dev/null;5500 turn;6500 shot /dev/null;7000 Escape;8000 shot /dev/null;8500 quit", ["drawn as 1080 x 1593", "page of title", "drawn as 1920 x 1301", "the end;"],
          {"KPUPPY_TOUCH": "1", "KPUPPY_W": "800", "KPUPPY_H": "1180"}),)
# at the end of a row its first card in sight, a part of which is out of it, opens too
RUNS += (("1500 drag 600,750,100,750;3500 tap 100,750;6000 quit", ["page of title", "the end;"], {"KPUPPY_TOUCH": "1", "KPUPPY_PHONE": "1", "KPUPPY_W": "780", "KPUPPY_H": "1688", "KPUPPY_SIDE": "94"}),)
# a new folder with fingers: the window for its name, put away by a tap beside it, then by "Cancel", then made; an empty name isn't taken
FOLDER = """1500 tap 567,1261;2300 tap 450,800;4000 drag 300,1100,300,300;5500 drag 300,1100,300,700;7000 drag 600,700,100,700;8500 tap 540,700;9300 tap 300,900;10000 tap 540,700;10800 tap 150,430;
11500 tap 540,700;12300 tap 500,430;12800 shot /dev/null;12900 type Кино;13500 tap 500,430;15000 shot /dev/null;15500 quit"""
RUNS += ((FOLDER, ["/v1/bookmarks/create: 200", "the end;"], {"KPUPPY_TOUCH": "1", "KPUPPY_PHONE": "1", "KPUPPY_W": "780", "KPUPPY_H": "1688", "KPUPPY_SIDE": "94"}),)
# a film is chosen to be kept, in another quality, and comes though a piece is refused and an address gets too old; without a network the app opens at it, it plays and it goes
KEEP = "1500 tap 200,560;2800 tap 441,777;3700 tap 150,690;4300 tap 150,780;4900 tap 150,636;5500 said is there;6000 quit"
KEPT = "3000 shot /dev/null;3200 tap 200,220;6500 tap 48,80;8000 shot /dev/null;8100 tap 580,220;9000 tap 580,220;10000 shot /dev/null;10500 quit"
RUNS += ((KEPT, ["downloads: 1", "play: it's kept here", "play: 480p kept", "/film.m3u8, voice -1, from 1834000 ms", "goes", "the end;"],
          {"KPUPPY_TOUCH": "1", "KPUPPY_PHONE": "1", "KPUPPY_W": "780", "KPUPPY_H": "1688", "KPUPPY_SIDE": "94", "KPUPPY_LOADS": "1", "FIRST": "gone", "BEFORE": KEEP}),)
RUNS += ((ANEW, ["the other place to begin at, 0 s", "from 0 ms", "the end;"], {}),)
RUNS += ((RENEW, ["sign-in renewed: status 400", "!sign-in code", "the end;"], {"EXPIRES": "1", "KPUPPY_RENEW": "proxy"}),
         (RENEW, ["sign-in renewed: status 400", "the token to renew with was refused", "sign-in code: status 200", "the end;"], {"EXPIRES": "1", "KPUPPY_RENEW": "refused"}),
         (RENEW, ["sign-in renewed: status 200", "/v1/user: 403", "!sign-in code", "the end;"], {"KPUPPY_DENIED": "/v1/user"}))
# one sign-in for all devices: the code in the settings, and away with it; a code that's nobody's, by the keys on the screen, the remote's and a finger
SHOWN = "200 Up;%s1000 Return;%s2700 Return;4500 shot /dev/null;4600 Return;5500 quit" % ("".join("%d Right;" % t for t in range(250, 850, 100)), "".join("%d Down;" % t for t in range(1500, 2460, 60)) + "2500 Up;")
TYPED = "200 Right;1200 Right;1500 Down;1600 Return;1700 Right;1800 Return;1900 5;2000 Down;2100 Return;2200 shot /dev/null;2300 0;2400 0;2500 1;2600 1;4500 shot /dev/null;4700 Escape;5500 quit"
TAPPED = "200 tap %s;1000 tap 330,%d;1100 tap 330,%d;1300 shot /dev/null;1500 quit"
RUNS += ((SHOWN, ["a code for another device, status 200", "the end;"], {"SHARED": "1"}),
         (TYPED, ["with a code, status 404", "the end;"], {"SHARED": "1", "OUT": "1", "VOKINO": "out"}),
         (TAPPED % ("540,290", 700, 800), ["the end;"], {"SHARED": "1", "OUT": "1", "KPUPPY_TOUCH": "1", "KPUPPY_PHONE": "1", "KPUPPY_W": "780", "KPUPPY_H": "1688", "KPUPPY_SIDE": "94"}))
# once more when the settings are opened by a later run; and turned off by two presses, when it's all deleted
RUNS += ((SHOWN[:SHOWN.index("1000 Return")] + "1000 Return;4500 shot /dev/null;5500 quit", ["a code for another device, status 200", "the end;"],
          {"SHARED": "1", "FIRST": "1", "BEFORE": re.sub(r"\d+(?= )", lambda t: str(int(t.group()) + START), SHOWN)}),)
RUNS += ((SHOWN.replace("4600 Return;5500 quit", "4600 Return;4800 shot /dev/null;4900 Return;6000 shot /dev/null;6200 quit"), ["a code for another device, status 200", "deleted, status 200", "the end;"], {"SHARED": "1"}),)
# a token that only lists still come with: one signs in anew
RUNS += (("1500 shot /dev/null;7000 quit", ["VoKino's sign-in: done", "the end;"], {"VOKINO": "gone", "KPUPPY_SETTINGS": '{"cinema":"v","watching":false}'}),)
RUNS += (("1500 quit", ["data in", "home/.com.kpuppy.app", "!sign-in code", "the end;"], {"PLACES": "1"}),)
if __name__ == "__main__":
    which = [r for r in enumerate(RUNS) if len(sys.argv) < 2 or str(r[0]) in sys.argv[1:]]  # walk.py 4: only that one
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        wrong = [w for w in pool.map(lambda r: walk(r[0], *r[1]), which) if w]
    sys.exit("\n".join(wrong) or None)
