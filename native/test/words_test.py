#!/usr/bin/env python3
"""Every Russian word of the app's own has its English and German in src/words.c, with the same %s and %d."""
import glob, os, re, sys

src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src")
text = lambda f: re.sub(r"/\*.*?\*/", "", open(f, encoding="utf-8").read(), flags=re.S)
literal = r'"((?:[^"\\]|\\.)*)"'
rows = re.findall(r"\{ \{ " + literal + r",\s*" + literal + r",\s*" + literal + r" \} \}", text(src + "/words.c"))
known = {r[0] for r in rows}
used = {s for f in glob.glob(src + "/*.c") + glob.glob(src + "/../platform/*.c") + glob.glob(src + "/../platform/*/*.[cm]") if not f.endswith(("words.c", "vokino.c")) for s in re.findall(literal, text(f)) if re.search("[А-яЁё]", s)}
# (vokino.c's are the cinema's own names for genres and countries, which stay Russian)
used = {s for s in used if len(s) > 1 and s != "Русский"}  # but for the keyboard's letters and the language's own name
wrong = ["not translated: " + s for s in used - known] + ["not used: " + s for s in known - used if re.search("[А-яЁё]", s)]
places = lambda s: re.findall(r"%[-0-9.*]*[a-z]", s)
wrong += ["other places for values: " + r[0] for r in rows if not places(r[0]) == places(r[1]) == places(r[2])]
wrong += ["Russian left in: " + r[0] for r in rows if re.search("[А-яЁё]", r[1] + r[2])]
if len(known) != len(rows):
    wrong.append("one is there twice")
sys.exit("\n".join(wrong) or print("words: ok, %d" % len(rows)))
