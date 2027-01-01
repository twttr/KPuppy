"""src/ahead.c between a made-up server, slow for each connection, and a made-up player."""
import concurrent.futures, os, socket, subprocess, sys, threading, time, urllib.error, urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

RATE = 2_000_000  # bytes a second for each connection
MOST = 5          # connections at once: one more is refused
PIECES = {f"/v/{k}.ts": os.urandom(3_000_000 + k * 700_001) for k in range(8)}
LISTS = {
    "/v/master.m3u8": '#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\nlist.m3u8?t=1\n',
    "/v/list.m3u8": "#EXTM3U\n#EXT-X-TARGETDURATION:10\n" + "".join(f"#EXTINF:10,\n{k}.ts?sign=a\n" for k in range(8)) + "#EXT-X-ENDLIST\n",
    "/v/live.m3u8": "#EXTM3U\n#EXTINF:10,\n0.ts\n",
    "/v/gone.m3u8": "#EXTM3U\n#EXTINF:10,\nnone.ts\n#EXT-X-ENDLIST\n",
    "/v/old.m3u8": "#EXTM3U\n#EXTINF:10,\nold.ts\n#EXT-X-ENDLIST\n",
}
busy = most = served = 0
refused = []
breaks = set()  # pieces whose connection breaks off once
lock = threading.Lock()


class Server(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def do_GET(self):
        global busy, most, served
        path = self.path.split("?")[0].replace(".mkv", ".ts")
        body = LISTS[path].encode() if path in LISTS else PIECES["/v/0.ts" if path == "/v/old.ts" else path] if path in PIECES or path == "/v/old.ts" else None
        if body is None:
            self.send_response(404); self.send_header("Content-Length", "0"); self.end_headers()
            return
        with lock:
            full = path in PIECES and busy >= MOST
            if not full: busy += 1; most = max(most, busy)
            else: refused.append(path)
        if full:
            self.send_response(429); self.send_header("Content-Length", "0"); self.end_headers()
            return
        size, begin, part = len(body), 0, self.headers.get("Range")
        if part and path != "/v/old.ts":  # (that one's server knows no parts)
            begin, end = part[6:].split("-")
            begin, end = int(begin), min(int(end or size), size - 1)
            body = body[begin:end + 1]
            self.send_response(206); self.send_header("Content-Range", f"bytes {begin}-{end}/{size}")
        else: self.send_response(200)
        self.send_header("Content-Length", str(len(body))); self.end_headers()
        try:
            for k in range(0, len(body), 50_000):
                if path in breaks and k >= 500_000:
                    breaks.discard(path); self.close_connection = True
                    break
                self.wfile.write(body[k:k + 50_000])
                served += 50_000
                if path in PIECES: time.sleep(50_000 / RATE)
        except OSError: self.close_connection = True
        with lock: busy -= 1


server = ThreadingHTTPServer(("127.0.0.1", 0), Server)
server.daemon_threads = True
threading.Thread(target=server.serve_forever, daemon=True).start()
base = f"http://127.0.0.1:{server.server_port}/v/"
app = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)


def play(name):
    app.stdin.write(base + name + "\n" if name else "\n"); app.stdin.flush()
    return app.stdout.readline().strip()

def till(at=0):
    app.stdin.write("?%d\n" % at); app.stdin.flush()
    return int(app.stdout.readline())

def get(url, part=None):
    return urllib.request.urlopen(urllib.request.Request(url, headers={"Range": f"bytes={part}"} if part else {}), timeout=60)

def names(url):
    root = url[:url.index("/", 8)]
    return [root + s for s in get(url).read().decode().split("\n") if s and s[0] != "#"]


# all of a film, whole and in order, with a break on the way, faster than one connection gives it
breaks.add("/v/2.ts")
own = play("master.m3u8")
assert own.startswith("http://127.0.0.1:") and base not in own
(stream,) = names(own)
pieces = names(stream)
assert len(pieces) == 8 and all(p.endswith(".ts") for p in pieces)
began = time.time()
for k, p in enumerate(pieces): assert get(p).read() == PIECES[f"/v/{k}.ts"], k
rate = sum(map(len, PIECES.values())) / (time.time() - began)
assert rate > 2 * RATE, rate
assert most == MOST and 1 <= len(refused) < 4 and not breaks

assert till() == 80_000 and till(30_000) == 50_000 and till(90_000) == 0

# parts, as after a seek, back too; and no more than the slots hold is fetched for a player that waits
a = get(pieces[5], "4000000-4000099")
assert a.status == 206 and a.read() == PIECES["/v/5.ts"][4_000_000:4_000_100] and a.headers["Content-Range"].endswith(f"/{len(PIECES['/v/5.ts'])}")
assert get(pieces[1], "100-").read() == PIECES["/v/1.ts"][100:]
get(pieces[0], "0-99").read()
least = till(); time.sleep(1)
assert 0 <= least < till() <= 80_000
time.sleep(0.5)

# the player goes to the real address: a channel, a server with no parts, a piece that isn't there
assert get(play("live.m3u8")).url == base + "live.m3u8"
assert get(names(play("old.m3u8"))[0]).read() == PIECES["/v/0.ts"]
try: get(names(play("gone.m3u8"))[0]); assert 0
except urllib.error.HTTPError as e: assert e.code == 404 and "/v/none.ts" in e.url

# an earlier film's address is no good, a stopped one fetches nothing, a file isn't touched
try: get(pieces[0]); assert 0
except urllib.error.HTTPError as e: assert e.code == 404
get(names(play("list.m3u8"))[0], "0-99").read()
assert play("") == "stopped"
time.sleep(0.5); was = served; time.sleep(0.5)
assert served == was

# a file: whole, its end first as players do; one that jumped away while it stood still is in nobody's way, two at a time both get theirs
own = play("7.mkv")
film = PIECES["/v/7.ts"]
assert own.endswith("/0.mkv") and get(own, f"{len(film) - 9}-").read() == film[-9:]
r = get(own)
assert r.headers["Content-Type"] == "video/x-matroska" and r.read(1000) == film[:1000]
assert r.read() == film[1000:]
get(own, "0-99").read(); time.sleep(2)
assert till() == 100_000
own = play("7.mkv")
s = socket.create_connection(("127.0.0.1", int(own.split(":")[2].split("/")[0])))
s.send(f"GET /{own.split('/', 3)[3]} HTTP/1.1\r\nRange: bytes=6000000-\r\n\r\n".encode()); time.sleep(0.05); s.close()
with concurrent.futures.ThreadPoolExecutor() as both:
    assert list(both.map(lambda p: get(own, p).read(), ("0-3999999", "4000000-"))) == [film[:4_000_000], film[4_000_000:]]

# a player that never comes: the next film goes without all this, the one after it with
play("")
assert till() == -1 and base not in play("list.m3u8")
assert play("list.m3u8") == base + "list.m3u8" and base not in play("list.m3u8")
app.stdin.close()
assert app.wait(10) == 0
print(f"ahead: ok, {len(refused)} refused, {rate / RATE:.1f} times a connection's speed")
