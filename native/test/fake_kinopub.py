#!/usr/bin/env python3
"""A made-up KinoPub for the preview: fake_kinopub.py <folder> [port].

The folder has posters/*.jpg and catalog.tsv (poster, year, "Русское / Original"), and may have film/, an HLS stream that all titles play. The first two polls of a sign-in are answered
"not yet". Odd titles have no wide frame, as some of KinoPub's don't. KPUPPY_ASKED=<file>: writes down what it's asked for."""
import http.server, json, os, sys, time, urllib.parse
root, port = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 8099
titles = [l.rstrip("\n").split("\t") for l in open(os.path.join(root, "catalog.tsv"), encoding="utf-8") if l[0] != "#"]
plot = ("Экспедиция возвращается на Землю с грузом, о котором никто не решается говорить вслух. Пока власти ищут объяснение, "
        "в маленьком городке пропадают люди, а единственный свидетель уверен, что времени осталось до рассвета. "
        "Молодой журналист берётся за расследование и понимает, что искать придётся среди своих. "
        "Чем ближе он к разгадке, тем меньше остаётся тех, кому можно верить, и тем чаще ему снится берег, на котором он никогда не был.")
polls, told, tries = 0, [], {}
left = 34 if "KPUPPY_LOADS" in os.environ and os.path.isdir(root + "/film") else 1834  # where the films were left: the real one is of two minutes
seen, followed = {(5, 1, 1), (5, 1, 2)}, {10}  # (title, season, episode); titles
folders = [{"id": 1, "title": "Посмотреть вечером", "count": 12}, {"id": 2, "title": "Для всей семьи", "count": 3}, {"id": 3, "title": "Документальное", "count": 0}]
votes, voted = [[2365, 83], [5, 0], [0, 0]], set()  # for and against, of every third title; who has voted
inside = {(4, 1)}  # (title, folder)
taken, cleared = set(), set()  # out of a folder's list, (title, folder); out of the history


def server_now():
    return next((t["serverLocation"] for t in reversed(told) if "serverLocation" in t), 2)


def item(i, full):
    file, year, title = titles[i % len(titles)][:3]
    pic = "http://127.0.0.1:%d/posters/%s.jpg" % (port, file)
    it = {"id": i + 1, "type": "serial" if i % 5 == 4 else "movie", "title": title, "year": int(year),
          "posters": {"small": pic, "medium": pic, "big": pic}, "genres": [{"title": "Фантастика"}, {"title": "Триллер"}],
          "countries": [{"title": "США"}], "duration": {"average": 5400 + i * 60}, "kinopoisk_rating": 7.8, "imdb_rating": "7.4",
          "rating": votes[i % 3][0] - votes[i % 3][1], "rating_votes": sum(votes[i % 3])}
    if i % 7 == 6:
        it["plot"], it["posters"]["wide"] = plot, "http://127.0.0.1:%d/catalog.tsv" % port  # not a picture
    if full:
        it["plot"], it["imdb"] = plot, 944947
        if i % 2 == 0:
            it["posters"]["wide"] = "http://127.0.0.1:%d/wide.jpg" % port
        it["director"], it["cast"] = "Дени Вильнёв", "Эми Адамс, Джереми Реннер, Форест Уитакер, Майкл Стулбарг, Марк О’Брайен"
        if i % 3 == 0:
            it["trailer"] = {"id": 1, "url": "http://127.0.0.1:%d/trailer.mp4" % port}
        video = {"id": i, "number": 1, "title": "", "watching": {"status": 0, "time": 1834},
                 "files": [{"quality": q, "url": {"hls": "http://127.0.0.1:%d/%s/master-v1a1.m3u8?loc=%d" % (port, q, server_now()), "hls4": "http://127.0.0.1:%d/%s.m3u8?loc=%d" % (port, q, server_now())}}
                           for q in ("1080p", "720p", "480p")],
                 "audios": [{"id": k, "index": k + 1, "lang": l, "channels": c, "type": {"title": t}, "author": a and {"title": a}} for k, (l, c, t, a) in enumerate([
                     ("rus", 6, "Дубляж", None), ("rus", 2, "Многоголосый", "LostFilm"), ("rus", 2, "Многоголосый", "Кубик в Кубе"),
                     ("rus", 2, "Авторский", "А. Гаврилов"), ("ukr", 6, "Дубляж", "Le Doyen"), ("eng", 6, "Оригинал", None), ("eng", 2, "Комментарии", None),
                     ("rus", 6, "Многоголосый закадровый", "Студия с довольно длинным названием"), ("fre", 6, "Дубляж", None), ("ger", 6, "Дубляж", None)])],
                 "subtitles": [{"lang": l, "shift": 0, "forced": f, "url": "http://127.0.0.1:%d/%s.srt" % (port, l if l != "ukr" else "none")}
                               for l, f in (("rus", True), ("rus", False), ("eng", False), ("ukr", False))]}
        if it["type"] == "serial":
            names = ["Начало", "Ночная смена", "Тот, кто ждёт на берегу, пока не погаснет маяк", "", "Обратный отсчёт", "Рассвет"]
            it["seasons"] = [{"number": s, "episodes": [
                dict(video, number=e, title=names[(e - 1) % 6], duration=2900 + e * 60, thumbnail="http://127.0.0.1:%d/%s" % (port, "wide.jpg" if e % 4 else "none.jpg"),
                     watching={"status": 1 if (i + 1, s, e) in seen else 0 if (s, e) == (1, 3) else -1, "time": 1834 if (s, e) == (1, 3) else 0})
                for e in range(1, 11)]} for s in range(1, 4 + i)]
        else:
            it["videos"] = [dict(video, watching={"status": 1 if (i + 1, 0, 1) in seen else 0, "time": left})]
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

    def note(self, body=""):
        if "KPUPPY_ASKED" in os.environ and self.path.startswith("/v1/"):
            with open(os.environ["KPUPPY_ASKED"], "a") as f:
                f.write("%s %s %s\n" % (self.command, self.path, body))

    def do_POST(self):
        global polls
        body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode()
        self.note(body)
        if self.path.startswith("/v1/bookmarks/"):
            if not self.headers.get("Authorization") or self.headers.get("Content-Type") != "application/json":
                return self.answer(400, {})
            b = json.loads(body)
            if self.path.endswith("/create"):
                folders.append({"id": max(f["id"] for f in folders) + 1, "title": b["title"], "count": 0})
                print("folders:", [f["title"] for f in folders], flush=True)
                return self.answer(200, {"status": 200, "folder": folders[-1]})
            if self.path.endswith("/remove-folder"):
                folders[:] = [f for f in folders if f["id"] != b["folder"]]
                print("folders:", [f["title"] for f in folders], flush=True)
                return self.answer(200, {"status": 200})
            if self.path.endswith("/remove-item"):
                taken.add((b["item"], b["folder"]))
            (inside.add if self.path.endswith("/add") else inside.discard)((b["item"], b["folder"]))
            return self.answer(500 if b["folder"] == 3 else 200, {"status": 200})  # the third refuses
        if self.path.startswith("/v1/history/clear-for-item"):
            query = urllib.parse.parse_qs(urllib.parse.urlparse(self.path).query)
            if "id" not in query:  # as the real one does, whatever the body holds
                return self.answer(400, {})
            cleared.add(int(query["id"][0]))
            return self.answer(200, {"status": 200})
        if self.path == "/v1/device/unlink":
            return self.answer(200 if self.headers.get("Authorization") == "Bearer a" else 401, {"status": 200})
        if self.path.startswith("/v1/device/"):
            told.append(json.loads(body))
            return self.answer(200, {"status": 200})
        form = urllib.parse.parse_qs(body)
        if form.get("grant_type") == ["device_code"]:
            return self.answer(200, {"code": "c", "user_code": "K7PX2", "verification_uri": "https://kino.watch/device", "interval": 3})
        if form.get("grant_type") == ["refresh_token"] and os.environ.get("KPUPPY_RENEW") == "proxy":  # something on the way, not KinoPub
            return self.answer(400, b"<html>Bad Request</html>", "text/html")
        if form.get("grant_type") == ["refresh_token"] and os.environ.get("KPUPPY_RENEW") == "refused":
            return self.answer(400, {"error": "invalid_grant"})
        polls += 1
        if form.get("grant_type") == ["device_token"] and polls < 3:
            return self.answer(400, {"error": "authorization_pending"})
        self.answer(200, {"access_token": "a%d" % polls, "refresh_token": "r", "expires_in": 3600})

    def do_GET(self):
        self.note()
        url = urllib.parse.urlparse(self.path)
        p = url.path
        if p.startswith("/posters/") or p in ("/wide.jpg", "/catalog.tsv"):
            return self.answer(200, open(os.path.join(root, p.lstrip("/")), "rb").read(), "image/jpeg")
        if p.endswith(".ts") and "KPUPPY_LOADS" in os.environ:  # they're to be kept: one is refused at first, and another once its address is too old
            tries[p] = tries.get(p, 0) + 1
            time.sleep(0.2)
            if tries[p] == 1 and p.endswith(("2.ts", "9.ts")) and not p.endswith(("12.ts", "19.ts")):
                return self.answer(429 if p.endswith("2.ts") else 403, {})
        if p.endswith((".m3u8", ".ts")) and os.path.isdir(root + "/film"):  # a real one, for a player that plays (emulator.sh)
            return self.answer(200, open(os.path.join(root, "film", "index.m3u8" if p.endswith(".m3u8") else os.path.basename(p)), "rb").read())
        if p.endswith(".m3u8"):
            name = p.split("/")[-1]
            return self.answer(200, ("#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1,CODECS=\"avc1\"\n/index-v1.m3u8?t=1\n" if name != "index-v1.m3u8" else "#EXTM3U\r\n" + "".join("#EXTINF:9,\r\nseg-%d.ts\r\n" % k for k in range(1, 13 if "KPUPPY_LOADS" in os.environ else 2))).encode())
        if p.startswith("/seg-") and "KPUPPY_LOADS" in os.environ:
            return self.answer(200, b"piece" * 300000, "video/mp2t")
        if p == "/seg-1.ts":
            return self.answer(200 if server_now() == 3 else 403, {})  # only one server has the films
        if p.startswith("/catalog/series/top/search="):  # Cinemeta's: near names, and the same one of another year
            name = p.split("=")[1][:-5].replace("%20", " ")
            year = 1950 + int(name.split()[-1]) % 76
            return self.answer(200, {"metas": [{"id": "tt1", "name": name + "s", "releaseInfo": "%d" % year}, {"id": "tt2", "name": name, "releaseInfo": "%d–" % (year + 1)},
                                               {"id": "tt0944947", "name": name, "releaseInfo": "%d–%d" % (year, year + 5)}]})
        if p == "/segments":
            if "imdb_id=tt0944947&season=1&episode=3" not in url.query:
                return self.answer(200, {"intro": None, "recap": None, "outro": None})
            part = lambda a, b: {"start_ms": a, "end_ms": b}
            return self.answer(200, {"intro": part(1830000, 1900000), "recap": None, "outro": part(1903000, 1990000)})
        if p.endswith(".srt"):
            cue = "%d\r\n%02d:%02d:%02d,000 --> %02d:%02d:%02d,500\r\n<i>Реплика номер %d,</i>\r\nа это её вторая строка\r\n\r\n"
            return self.answer(404 if "none" in p else 200, "".join(
                cue % (k, k * 2 // 3600, k * 2 // 60 % 60, k * 2 % 60, k * 2 // 3600, k * 2 // 60 % 60, k * 2 % 60 + 1, k) for k in range(3000)).encode())
        if not self.headers.get("Authorization") or p == os.environ.get("KPUPPY_DENIED"):  # (one address refused whatever the token)
            return self.answer(401, {})
        q = {k: int(v[0]) for k, v in urllib.parse.parse_qs(url.query).items() if v[0].isdigit()}
        if p == "/v1/watching/toggle":
            if "video" in q:
                seen.symmetric_difference_update({(q["id"], q.get("season", 0), q["video"])})
            else:  # the whole season, one way or the other
                all_of = {(q["id"], q["season"], e) for e in range(1, 11)}
                seen.difference_update(all_of) if all_of <= seen else seen.update(all_of)
            return self.answer(200, {"status": 200})
        if p == "/v1/watching/togglewatchlist":
            followed.symmetric_difference_update({q["id"]})
            return self.answer(200, {"status": 200})
        if p == "/v1/items/vote":
            v, new = votes[(q["id"] - 1) % 3], q["id"] not in voted  # a second vote isn't counted, as on the real one
            voted.add(q["id"])
            v[1 - q["like"]] += new
            return self.answer(200, {"voted": new, "total": str(sum(v)), "positive": str(v[0]), "negative": str(v[1]), "rating": v[0] - v[1]})
        if p == "/v1/watching/marktime":
            return self.answer(200, {"status": 200})
        if p == "/v1/user":
            return self.answer(200, {"user": {"username": "kinoman", "subscription": {"active": True, "end_time": int(os.environ.get("KPUPPY_ENDS", 1803859200)), "days": 60}}})
        if p == "/v1/device/info":
            now = {}
            for t in told:
                now.update(t)
            server = server_now()
            return self.answer(200, {"device": {"id": 77, "settings": dict(
                {k: {"label": k, "value": now.get(k, d)} for k, d in (("support4k", 0), ("supportHdr", 0), ("supportHevc", 1), ("supportSsl", 1), ("mixedPlaylist", 0))},
                serverLocation={"type": "list", "value": [{"id": i, "label": l, "selected": int(i == server)} for i, l in ((1, "Россия"), (2, "Нидерланды"), (3, "Германия"))]})}})
        if p == "/v1/bookmarks":
            return self.answer(200, {"items": folders})
        if p == "/v1/bookmarks/get-item-folders":
            return self.answer(200, {"folders": [f for f in folders if (q["item"], f["id"]) in inside]})
        if p == "/v1/items/similar":
            return self.answer(200, {"items": [item(q["id"] + k, False) for k in range(1, 12)]})
        if p == "/v1/watching/serials":
            return self.answer(200, {"items": [dict(item(i - 1, False), new=3 * (i % 5 == 0 and not any(s[0] == i for s in seen))) for i in sorted(followed)]})
        if p == "/v1/genres":
            names = ["Аниме", "Биография", "Боевик", "Вестерн", "Военный", "Детектив", "Драма", "История", "Комедия", "Мелодрама", "Мистика", "Триллер", "Ужасы", "Фантастика"]
            return self.answer(200, {"items": [{"id": k + 1, "title": t, "type": "movie"} for k, t in enumerate(names)] + [{"id": 50, "title": "Рок", "type": "music"}]})
        if p == "/v1/countries":
            return self.answer(200, {"items": [{"id": k + 1, "title": t} for k, t in enumerate(["США", "Франция", "Россия", "Великобритания", "Италия", "Япония"])]})
        if p == "/v1/history":
            return self.answer(200, {"history": [{"time": 1, "item": item(k // 2 + 8, False), "media": {"number": k}} for k in range(20) if k // 2 + 9 not in cleared]})
        if p.startswith("/v1/bookmarks/") or p == "/v1/collections/view":
            return self.answer(200, {"items": [item(k + 30, False) for k in range(0 if p.endswith("/3") else 60) if (k + 31, int(p.split("/")[-1]) if p[-1].isdigit() else 0) not in taken]})  # all at once, whatever the page
        if p == "/v1/collections":
            return self.answer(200, {"items": [dict(id=k + 1, title="Подборка %d" % (k + 1), posters=item(k + 20, False)["posters"]) for k in range(12)]})
        if p == "/v1/tv":
            return self.answer(200, {"channels": [{"id": k, "title": "Канал %d" % k, "logos": {"s": item(k, False)["posters"]["small"]}, "stream": "http://127.0.0.1:%d/live%d.m3u8" % (port, k)} for k in range(1, 20)]})
        if p == "/v1/items/search" or "page" in q:
            page, words = q["page"], urllib.parse.parse_qs(url.query).get("q", [""])[0]
            if words == "Нолан":  # nothing in the titles; what he directed, and what he's in, with one of the same
                found = {"director": (3, 4, 5), "cast": (5, 6)}.get(urllib.parse.parse_qs(url.query).get("field", [""])[0], ())
                return self.answer(200, {"items": [item(k, False) for k in found]})
            if "Ъ" in words:
                return self.answer(500 if "ЪЪ" in words else 200, {"items": []})
            return self.answer(200, {"items": [item(k + 48 * page, False) for k in range(48 if page < 3 else 5)], "pagination": {"total": 3, "current": page, "perpage": 48}})
        if p == "/v1/items" and ("actor=" in url.query or "director=" in url.query):
            who = [v[0] for k, v in urllib.parse.parse_qs(url.query).items() if k in ("actor", "director")][0]
            print("titles of", who, flush=True)
            return self.answer(200, {"items": [] if who.startswith("Марк") else [item(k, False) for k in range(9, 18 if who.startswith("Дени") else 40)]})
        if p.startswith("/v1/items/") and p not in ("/v1/items/hot", "/v1/items/popular"):
            return self.answer(200, {"status": 200, "item": item(int(p.split("/")[-1]) - 1, True)})
        now = time.localtime().tm_year  # "lately" asks for other years each year, and the walks count on its titles
        query = url.query.replace("year=%d-%d" % (now - 1, now), "year=2025-2026")
        start = {"/v1/watching/movies": 3}.get(p, sum(query.encode()) % 40)
        n = 4 if "movies" in p else 20
        self.answer(200, {"items": [] if start < 0 else [item(start + k, False) for k in range(n)]})

    def log_message(self, *a):
        pass


http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
