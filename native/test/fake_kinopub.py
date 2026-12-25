#!/usr/bin/env python3
"""A made-up KinoPub for the preview: fake_kinopub.py <folder> [port].

The folder has posters/*.jpg and catalog.tsv (poster, year, "Русское / Original"). The first two polls of a sign-in are answered
"not yet". Odd titles have no wide frame, as some of KinoPub's don't."""
import http.server, json, os, sys, urllib.parse
root, port = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 8099
titles = [l.rstrip("\n").split("\t") for l in open(os.path.join(root, "catalog.tsv"), encoding="utf-8") if l[0] != "#"]
plot = ("Экспедиция возвращается на Землю с грузом, о котором никто не решается говорить вслух. Пока власти ищут объяснение, "
        "в маленьком городке пропадают люди, а единственный свидетель уверен, что времени осталось до рассвета. "
        "Молодой журналист берётся за расследование и понимает, что искать придётся среди своих.")
polls = 0


def item(i, full):
    file, year, title = titles[i % len(titles)][:3]
    pic = "http://127.0.0.1:%d/posters/%s.jpg" % (port, file)
    it = {"id": i + 1, "type": "serial" if i % 5 == 4 else "movie", "title": title, "year": int(year),
          "posters": {"small": pic, "medium": pic, "big": pic}, "genres": [{"title": "Фантастика"}, {"title": "Триллер"}],
          "countries": [{"title": "США"}], "duration": {"average": 5400 + i * 60}, "kinopoisk_rating": 7.8, "imdb_rating": "7.4"}
    if i % 7 == 6:
        it["plot"], it["posters"]["wide"] = plot, "http://127.0.0.1:%d/catalog.tsv" % port  # not a picture
    if full:
        it["plot"] = plot
        if i % 2 == 0:
            it["posters"]["wide"] = "http://127.0.0.1:%d/wide.jpg" % port
        video = {"id": i, "number": 1, "title": "", "watching": {"status": 0, "time": 1834},
                 "files": [{"quality": "1080p", "url": {"hls4": "http://127.0.0.1:%d/film.m3u8" % port}}]}
        if it["type"] == "serial":
            it["seasons"] = [{"number": 1, "episodes": [dict(video, title="Начало", watching={"status": 1}), dict(video, number=2, title="Ночная смена")]}]
        else:
            it["videos"] = [video]
    return it


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def answer(self, status, body, kind="application/json"):
        body = body if isinstance(body, bytes) else json.dumps(body, ensure_ascii=False).encode()
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        global polls
        form = urllib.parse.parse_qs(self.rfile.read(int(self.headers.get("Content-Length", 0))).decode())
        if form.get("grant_type") == ["device_code"]:
            return self.answer(200, {"code": "c", "user_code": "K7PX2", "verification_uri": "https://kino.watch/device", "interval": 3})
        polls += 1
        if form.get("grant_type") == ["device_token"] and polls < 3:
            return self.answer(400, {"error": "authorization_pending"})
        self.answer(200, {"access_token": "a%d" % polls, "refresh_token": "r", "expires_in": 3600})

    def do_GET(self):
        url = urllib.parse.urlparse(self.path)
        p = url.path
        if p.startswith("/posters/") or p in ("/wide.jpg", "/catalog.tsv"):
            return self.answer(200, open(os.path.join(root, p.lstrip("/")), "rb").read(), "image/jpeg")
        if not self.headers.get("Authorization"):
            return self.answer(401, {})
        if p.startswith("/v1/items/"):
            return self.answer(200, {"status": 200, "item": item(int(p.split("/")[-1]) - 1, True)})
        start = {"/v1/watching/movies": 3, "/v1/watching/serials": -1}.get(p, sum(url.query.encode()) % 40)
        n = 4 if "movies" in p else 20
        self.answer(200, {"items": [] if start < 0 else [item(start + k, False) for k in range(n)]})

    def log_message(self, *a):
        pass


http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
