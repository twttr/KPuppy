#!/usr/bin/env python3
"""build/webos/kpuppy, the assets and webos/ -> build/<id>_<version>_all.ipk, as ares-package lays one out."""
import io, json, os, tarfile

here = os.path.dirname(os.path.abspath(__file__))
info = json.load(open(os.path.join(here, "webos/appinfo.json"), encoding="utf-8"))
ID, version = info["id"], info["version"]
app = "usr/palm/applications/" + ID
# webOS refuses a package whose dates are all 0 ("ipk verified failed", code -5), so every entry gets the same real
# date: SOURCE_DATE_EPOCH when it's set, else 2010-01-01.
mtime = int(os.environ.get("SOURCE_DATE_EPOCH", 1262304000))

files = {app + "/" + info["main"]: open(os.path.join(here, "build/webos/kpuppy"), "rb").read()}
files[app + "/lib/libturbojpeg.so.0"] = open(os.path.join(here, "build/webos/lib/libturbojpeg.so.0"), "rb").read()
for folder, to in (("webos", ""), ("assets", "assets/"), ("homeplus/LICENSE", ""), ("third_party", "licences/")):
    top = os.path.join(here, folder)
    for path in [top] if os.path.isfile(top) else sorted(os.path.join(d, f) for d, _, fs in os.walk(top) for f in fs):
        name = "licences/LICENSE-HomePlus" if path == top else to + os.path.relpath(path, top)
        if folder == "third_party" and not os.path.basename(path).startswith(("LICENSE", "NOTICES")):
            continue
        files[app + "/" + name] = open(path, "rb").read()
files["usr/palm/packages/%s/packageinfo.json" % ID] = json.dumps({
    "app": ID, "id": ID, "loc_name": info["title"], "package_format_version": 2, "vendor": info["vendor"], "version": version}).encode()
control = ("Package: %s\nVersion: %s\nSection: misc\nPriority: optional\nArchitecture: all\nInstalled-Size: %d\n"
           "Maintainer: N/A <nobody@example.com>\nDescription: A client for online cinemas\nwebOS-Package-Format-Version: 2\n"
           "webOS-Packager-Version: x.y.x\n" % (ID, version, sum(map(len, files.values())) // 1024)).encode()


def owned(e):
    e.mtime, e.uname, e.gname = mtime, "root", "root"
    return e


def tar_gz(files):
    out, made = io.BytesIO(), set()
    with tarfile.open(fileobj=out, mode="w:gz", format=tarfile.GNU_FORMAT) as t:
        for name in sorted(files):
            parts = name.split("/")
            for i in range(1, len(parts)):
                d = "/".join(parts[:i])
                if d not in made:
                    made.add(d)
                    e = tarfile.TarInfo(d)
                    e.type, e.mode = tarfile.DIRTYPE, 0o755
                    t.addfile(owned(e))
            e = owned(tarfile.TarInfo(name))
            e.size, e.mode = len(files[name]), 0o755 if name in (app + "/" + info["main"], app + "/lib/libturbojpeg.so.0") else 0o644
            t.addfile(e, io.BytesIO(files[name]))
    return out.getvalue()


out = os.path.join(here, "build/%s_%s_all.ipk" % (ID, version))
with open(out, "wb") as f:
    f.write(b"!<arch>\n")
    for name, body in (("debian-binary", b"2.0\n"), ("control.tar.gz", tar_gz({"control": control})), ("data.tar.gz", tar_gz(files))):
        f.write(b"%-16s%-12d%-6d%-6d%-8s%-10d`\n" % (name.encode(), mtime, 0, 0, b"100644", len(body)) + body + b"\n" * (len(body) % 2))
print(out)
