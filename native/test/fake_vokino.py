#!/usr/bin/env python3
"""A made-up VoKino for the preview: fake_vokino.py <folder with p.jpg and wide.jpg> <port>. Its sign-in and its answers are as the real one's
were seen to be. The code is taken after three seconds. Every seventh question is one too many."""
import base64, hashlib, http.server, json, os, sys, time, urllib.parse
root, port = sys.argv[1], int(sys.argv[2])
here, asked = "http://127.0.0.1:%d" % port, 0
TOKEN = "t0k+en="
places, marked = {}, set()  # ident: (s, length); bookmarks
hex_id = lambda k: "%024x" % (0x64a1b2c3d4e5f60718290000 + k)
number = lambda i: int(i[:24], 16) - 0x64a1b2c3d4e5f60718290000


def timeline(ident):
    p = places.get(ident)
    return p and {"current": p[0], "time": p[1], "webplayer": True}


def details(k, more=False):
    tv = k % 5 == 4
    d = {"id": hex_id(k), "type": "movie", "name": "Название %d" % k, "originalname": "Title %d" % k, "released": 1950 + k % 76, "runtime": 103,
         "about": "О чём это, часть %d. " % k * (12 if more else 2), "director": "Дени Вильнёв, Второй Режиссёр", "country": "США, Канада", "genre": "фантастика, драма",
         "poster": here + "/image/t/p/w300/p.jpg", "is_tv": tv, "wide_poster": None if k % 3 else here + "/image/t/p/w500/wide.jpg",
         "bg_poster": {"backdrop": here + "/image/t/p/w780/wide.jpg"}, "ident": hex_id(k), "rating_kp": "7.7", "rating_imdb": "0.0", "tags": ["UHD"], "trailers": False}
    return d


channel = lambda k: {"details": details(k), "playlist_url": "https://api.vokino.pro/v2/view/" + hex_id(k)}


def listed(title, numbers, page=None, last=3):
    a = {"type": "list", "title": title, "channels": [channel(k) for k in numbers] or 0}
    if page:
        a["page"] = {"current": page, "next": "https://api.vokino.pro/v2/list?page=%d&token=%s" % (page + 1, TOKEN) if page < last else None}
    return a


def online(source, i, q):
    k, voice = number(i), q.get("translation", "Дубляж")
    file = lambda what: "%s/%s/%s%s" % (here, source, i, what)
    if source == "vkmovie":
        return {"channels": [{"stream_url": file(".mp4"), "quality_full": "Название целиком", "ident": i, "timeline": timeline(i)}]} if k % 5 != 4 else {"error": 404, "message": "Фильм не найден"}
    voices = [] if source == "vokino" else [{"title": "Перевод", "playlist_url": "submenu", "submenu": [
        {"title": t, "playlist_url": "https://api.vokino.pro/v2/online/%s/%s?translation=%s&token=%s" % (source, i, t, TOKEN), "selected": t == voice} for t in ("Дубляж", "MVO | Кубик в Кубе", "Оригинал")]}]
    name = {"Дубляж": "dub", "MVO | Кубик в Кубе": "cube", "Оригинал": "orig"}[voice]
    kind = "-%s.mkv" % name if source == "vokino" else "-%s.m3u8" % name
    if k % 5 == 4:
        quality = q.get("quality", "2160p.HDR")
        kind = "-" + quality + kind
        voices = voices or [{"title": "Качество", "playlist_url": "submenu", "submenu": [
            {"title": t, "playlist_url": "https://api.vokino.pro/v2/online/vokino/%s?quality=%s&token=%s" % (i, t, TOKEN), "selected": t == "Не выбрано"} for t in ("Не выбрано", "2160p.HDR", "60FPS", "1080p")]}]
        seasons = [{"title": "%d Сезон" % s, "index": s - 1, "playlist_url": "submenu", "submenu": [
            {"title": "%d Серия" % e, "index": e - 1, "stream_url": file("_%d_%d%s" % (s, e, kind)), "quality_full": quality, "extra": {}, "ident": "%s_%d_%d" % (i, s, e), "timeline": timeline("%s_%d_%d" % (i, s, e)),
             "details": {"duration": 59, "poster": here + "/image/t/p/w300/wide.jpg", "title": "Пилот" if e == 1 else ""}} for e in range(1, 8)]} for s in (1, 2)]
        return {"channels": seasons, "menu": voices}
    return {"channels": [{"title": q_, "stream_url": file("-%s%s" % (q_, kind)), "quality_full": q_, "extra": {"size": 1}, "ident": i, "timeline": timeline(i)} for q_ in ("2160p.HDR", "1080p", "Авто")], "menu": voices}


def element(number, inside):
    return bytes.fromhex(number) + (0x4000 | len(inside)).to_bytes(2, "big") + inside


# its audio tracks have these names, and a picture and subtitles are there too
mkv = element("1A45DFA3", b"") + bytes.fromhex("18538067" + "01FFFFFFFFFFFFFF") + element("EC", b"\0" * 9) + element("1654AE6B", b"".join(
    element("AE", element("83", bytes([kind])) + (element("536E", name.encode()) if name else b"") + element("86", codec)) for kind, name, codec in
    ((1, "Film", b"V_MPEGH"), (2, "Dub, iTunes", b"A_EAC3"), (2, "MVO, LostFilm", b"A_AC3"), (2, "", b"A_AAC"), (17, "Forced", b"S_TEXT/UTF8"))))


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def answer(self, body, kind="application/json", status=200):
        body = body if isinstance(body, bytes) else json.dumps(body, ensure_ascii=False).encode()
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    # ---- the sign-in: engine.io's and socket.io's packets in text frames ----
    def tell(self, text):
        b = text.encode()
        self.wfile.write(bytes([0x81]) + (bytes([len(b)]) if len(b) < 126 else bytes([126]) + len(b).to_bytes(2, "big")) + b)

    def hear(self):
        head = self.rfile.read(2)
        if len(head) < 2 or not head[1] & 128:
            return None  # gone, or a frame without a mask, which a server has to refuse
        n = head[1] & 127
        if n == 126:
            n = int.from_bytes(self.rfile.read(2), "big")
        mask, b = self.rfile.read(4), self.rfile.read(n)
        return bytes(c ^ mask[i % 4] for i, c in enumerate(b)).decode()

    def sign_in(self):
        self.send_response(101)
        key = self.headers["Sec-WebSocket-Key"] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
        for k, v in (("Upgrade", "websocket"), ("Connection", "Upgrade"), ("Sec-WebSocket-Accept", base64.b64encode(hashlib.sha1(key.encode()).digest()).decode())):
            self.send_header(k, v)
        self.end_headers()
        self.close_connection = True
        steps = []
        self.tell('0{"sid":"s","pingInterval":25000,"pingTimeout":20000}')
        while True:
            m = self.hear()
            if m is None:
                return
            if m.startswith("40"):
                self.tell('40{"sid":"x"}')
                self.tell("2")
            if not m.startswith("42"):
                continue
            e = json.loads(m[2:])[1]
            steps.append((e["method"], e.get("type")))
            print("sign-in:", steps[-1], flush=True)
            if steps[-1] == ("account", "code"):
                whole = steps == [("start", None), ("account", "sync"), ("account", "code")] and len(e["useragent"]) > 100 and e["device_id"].isdigit() and len(e["device_id"]) <= 10
                self.tell('42["server",%s]' % json.dumps({"method": "code", "code": 123456 if whole else 0}))
                time.sleep(3)
                self.tell('42["server",%s]' % json.dumps({"method": "auth", "data": {"email": "kinoman", "token": TOKEN}}))

    def do_GET(self):
        global asked
        url = urllib.parse.urlparse(self.path)
        p, q = url.path, {k: v[0] for k, v in urllib.parse.parse_qs(url.query).items()}
        if p == "/socket.io/":
            return self.sign_in()
        if p.startswith("/image/"):
            return self.answer(open(os.path.join(root, "wide.jpg" if p.endswith("wide.jpg") else "posters/p.jpg"), "rb").read(), "image/jpeg")
        if p.endswith(".mkv"):  # a film: a piece of it, when that's what is asked for
            return self.answer((mkv + b"0" * 1000)[:1000], status=206) if self.headers.get("Range") else self.answer(b"0" * 5000)
        if not p.startswith("/v2/"):
            return self.answer(b"", status=403)
        asked += 1
        if asked % 7 == 0:
            return self.answer({"error": 429, "message": "Слишком много запросов"})
        if "KPUPPY_ASKED" in os.environ:
            with open(os.environ["KPUPPY_ASKED"], "a") as f:
                f.write("%s?%s\n" % (p, "&".join("%s=%s" % kv for kv in q.items() if kv[0] != "token")))
        if q.get("token") == "gone" and p != "/v2/list":  # of a device that's no longer in the account: as the real one does
            return self.answer({"auth": False} if p == "/v2/check_auth" else {"error": 403, "message": "Устройство не найдено"})
        if q.get("token") not in (TOKEN, "gone"):
            return self.answer({"error": 401, "message": "Нужен вход"})
        page, last = int(q.get("page", 1)), p.split("/")[-1]
        if p == "/v2/list":
            if "director" in q or "cast" in q:
                return self.answer(listed("", range(40, 46), 1, 1))
            start = {"new": 0, "hybrid": 15, "rating": 30, "watching": 7}[q["sort"]] + 60 * (q["type"] != "movie")
            return self.answer(listed("", range(start + 15 * (page - 1), start + 15 * page), page))
        if p == "/v2/search":
            return self.answer(listed("", range(3, 12) if "ВО" in q["name"].upper() else [], 1, 1))
        if p == "/v2/check_auth":
            return self.answer({"auth": True, "is_vip": 3})
        if p == "/v2/logout":
            return self.answer({"success": True})
        if p == "/v2/continue-watching/list":
            return self.answer(listed("", sorted({number(i) for i in places})))
        if p == "/v2/timeline/list":
            return self.answer(listed("", sorted({number(i) for i in places}), 1, 1))
        if p == "/v2/timeline/watch":
            if q.get("all"):
                places.update({q["ident"]: (60, 60)})
            else:
                places[q["ident"]] = (int(q["current"]), int(q["time"]))
            return self.answer(timeline(q["ident"]))
        if p == "/v2/timeline/unwatch":
            for i in [i for i in places if i == q["ident"] or (q.get("all") and i.startswith(q["ident"]))]:
                del places[i]
            return self.answer({"success": True})
        if p == "/v2/bookmarks/bookmark_list":
            return self.answer(listed("", sorted(marked), 1, 1))
        if p in ("/v2/bookmarks/add", "/v2/bookmarks/remove"):
            (marked.add if last == "add" else marked.discard)(number(q["id"]))
            return self.answer({"success": True})
        if p == "/v2/compilations/list":
            return self.answer({"title": "Подборки", "type": "compilations", "page": {"current": 1, "next": None}, "channels": [
                {"playlist_url": "/v2/compilations/content/" + hex_id(9000 + k), "details": {"id": hex_id(9000 + k), "name": "Подборка %d" % k, "poster": here + "/image/p.jpg", "is_compilation": True}} for k in range(9)]})
        if p.startswith("/v2/compilations/content/"):
            return self.answer(listed("", range(100, 160)))
        if p.startswith("/v2/view/"):
            k = number(last)
            return self.answer({"type": "view", "details": details(k, True), "similars": [channel(k + n) for n in range(1, 9)], "sequelsAndPrequels": [channel(k + 1)] if k % 2 else 0,
                                "casts": [{"id": hex_id(5000 + n), "title": t, "playlist_url": "https://api.vokino.pro/v2/list?cast=" + hex_id(5000 + n)} for n, t in enumerate(("Эми Адамс", "Джереми Реннер", "Марк О’Брайен"))],
                                "bookmarks": {"watch": k in marked, "add": "", "remove": ""},
                                "online": {n: {"playlist_url": "https://api.vokino.pro/v2/online/%s/%s" % (n.lower(), last), "disabled": n == "Alloha", "tags": ["VIP"]} for n in ("Remux", "VkMovie", "Alloha", "Zetflix", "Vokino")}})
        if p.startswith("/v2/online/"):
            return self.answer(online(p.split("/")[3], last, q))
        self.answer({"error": 404, "message": "Нет такого"})

    def log_message(self, *a):
        pass


http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
