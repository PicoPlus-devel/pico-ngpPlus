#!/usr/bin/env python3
"""Makes NGPMetadata.zip: the box art, the game info and a bezel for each game.

    tools/mkmetadata.py fetch <cache>            download the sources (needs an IGDB account)
    tools/mkmetadata.py make <cache> <outdir>    make <outdir>/Metadata/NGP and <outdir>/NGPMetadata.zip
                        [--only TEXT] [--sheet DIR] [--jobs N]

Sources, kept in <cache>: the names and checksums of the games from No-Intro, by way of
libretro-database; box art and logos from libretro-thumbnails; game info and artwork from
IGDB (igdb.com). For IGDB, IGDB_ID and IGDB_SECRET hold the Client ID and the secret of a
Twitch application.

Files on the card, one per game file, named after its CRC32 (C is its first digit):

    /Metadata/NGP/Descr/C/CRC.txt               game info, the tags that pico_shared's menu reads
    /Metadata/NGP/Images/160/C/CRC.444, .555    box art, 116 pixels wide
    /Metadata/NGP/Images/Bezels/C/CRC.444, .555 bezel, 320 x 240 with room for the picture at 80, 44

A picture is its width and height (uint16 each), then its pixels, RGB444 for DVI or RGB555 for
HSTX (uint16 each), all little endian.

tools/metadata/games.tsv links titles that the sources spell differently, extra_crcs.tsv gives
further checksums, and crops.tsv the parts of the art to show left and right of the picture where
the automatic choice is not good. --sheet writes PNG overviews of all bezels and box art.

Needs Python 3 with Pillow and numpy.
"""
import argparse
import concurrent.futures as cf
import json
import os
import re
import sys
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SYSTEMS = ("SNK - Neo Geo Pocket", "SNK - Neo Geo Pocket Color")
NGP, NGPC = 119, 120                        # IGDB's platforms
UA = {"User-Agent": "Mozilla/5.0 (compatible; metadata-script)"}
FIELDS = ("name,alternative_names.name,summary,first_release_date,release_dates.date,release_dates.platform,"
          "involved_companies.developer,involved_companies.publisher,involved_companies.company.name,genres.name,"
          "total_rating,game_modes.name,cover.image_id,artworks.image_id")
TEXT_MAX, NAME_MAX = 1000, 63               # the menu keeps 1023 and 63 characters
LAUNCH = 909532800                          # the console came out on 28 October 1998
W, H = 320, 240
BOX = (71, 35, 249, 214, 10)                # the screen cover
EDGE = (0.05, 0.08, 0.05, 0.12)             # of the box art, without anything of the game: left, top, right, bottom


# ---- names -----------------------------------------------------------------------------------

def base(name):
    """A No-Intro name without its brackets and extension"""
    return re.sub(r"\s*\([^)]*\)", "", re.sub(r"\.(ng[pc]|png)$", "", name)).strip()


def norm(s):
    """A title as compared: lower case, letters and digits"""
    s = re.sub(r"[^a-z0-9]+", " ", s.lower().replace("&", " and ").replace("_", " and ")).strip()
    return re.sub(r"^the ", "", s)


def tsv(name):
    path = os.path.join(HERE, "metadata", name)
    if not os.path.exists(path):
        return []
    with open(path, encoding="utf-8") as f:
        return [line.rstrip("\n").split("\t") for line in f if line.strip() and not line.startswith("#")]


# ---- fetch -----------------------------------------------------------------------------------

def get(url, headers=None, data=None):
    for n in range(6):
        try:
            req = urllib.request.Request(url, data=data, headers={**UA, **(headers or {})})
            with urllib.request.urlopen(req, timeout=60) as r:
                return r.read()
        except urllib.error.HTTPError as e:
            if e.code not in (429, 500, 502, 503):
                raise
        except (urllib.error.URLError, TimeoutError):
            pass
        time.sleep(1 + 2 * n)
    sys.exit("no answer from " + urllib.parse.urlsplit(url).netloc)


def save(path, url):
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        d = get(url)
        with open(path + ".part", "wb") as f:
            f.write(d)
        os.replace(path + ".part", path)


def fetch(cache):
    raw = "https://raw.githubusercontent.com/"
    jobs = []
    for s in SYSTEMS:
        save(os.path.join(cache, s + ".dat"),
             raw + "libretro/libretro-database/master/metadat/no-intro/" + urllib.parse.quote(s + ".dat"))
        repo = s.replace(" ", "_")
        tree = json.loads(get("https://api.github.com/repos/libretro-thumbnails/%s/git/trees/master?recursive=1" % repo))
        for t in tree["tree"]:
            if re.match(r"Named_(Boxarts|Logos)/[^.].*\.png$", t["path"]):
                jobs.append((os.path.join(cache, "lib", repo, t["path"]),
                             raw + "libretro-thumbnails/%s/master/%s" % (repo, urllib.parse.quote(t["path"]))))

    ident, secret = os.environ.get("IGDB_ID"), os.environ.get("IGDB_SECRET")
    if not ident or not secret:
        sys.exit("Set IGDB_ID and IGDB_SECRET")
    form = urllib.parse.urlencode({"client_id": ident, "client_secret": secret, "grant_type": "client_credentials"})
    token = json.loads(get("https://id.twitch.tv/oauth2/token", data=form.encode()))["access_token"]
    head = {"Client-ID": ident, "Authorization": "Bearer " + token, "Accept": "application/json"}
    games = []
    while len(games) % 500 == 0:
        q = "fields %s; where platforms=(%d,%d); sort id asc; limit 500; offset %d;" % (FIELDS, NGP, NGPC, len(games))
        r = json.loads(get("https://api.igdb.com/v4/games", head, q.encode()))
        games += r
        if not r:
            break
    with open(os.path.join(cache, "igdb.json"), "w", encoding="utf-8") as f:
        json.dump(games, f, ensure_ascii=False, indent=1)
    for g in games:
        for n, a in enumerate((g.get("artworks") or [])[:4]):
            jobs.append((os.path.join(cache, "igdb", "%d_art_%d.jpg" % (g["id"], n)),
                         "https://images.igdb.com/igdb/image/upload/t_1080p/%s.jpg" % a["image_id"]))
        if g.get("cover"):
            jobs.append((os.path.join(cache, "igdb", "%d_cov_0.jpg" % g["id"]),
                         "https://images.igdb.com/igdb/image/upload/t_original/%s.jpg" % g["cover"]["image_id"]))
    with cf.ThreadPoolExecutor(4) as pool:
        list(pool.map(lambda j: save(*j), jobs))
    print("%d games on IGDB, %d pictures" % (len(games), len(jobs)))


# ---- the game info ---------------------------------------------------------------------------

def plain(s):
    """The text in the characters that the menu has"""
    for a, b in (("\u2018", "'"), ("\u2019", "'"), ("\u201c", '"'), ("\u201d", '"'), ("\u2013", "-"),
                 ("\u2014", "-"), ("\u2026", "..."), ("\u00d7", "x")):
        s = s.replace(a, b)
    s = re.sub(r"\s*\([^()\x00-\x7f]+\)", "", s)     # a name in Japanese between brackets
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()
    s = s.replace("<", "").replace(">", "").replace("\r", "")
    s = re.sub(r"[ \t]+", " ", s)
    return re.sub(r" *\n\s*", "\n\n", s).strip()


def shorten(s):
    if len(s) <= TEXT_MAX:
        return s
    s = s[:TEXT_MAX]
    cut = max(s.rfind(". "), s.rfind(".\n"), s.rfind("! "))
    return s[:cut + 1] if cut > TEXT_MAX // 2 else s[:s.rfind(" ")] + "..."


def title_of(name):
    """The name as shown: The at the front, and at the end what sets a beta, demo or translation apart"""
    kind = re.search(r" \((Beta|Demo|English translation)( \d)?\)", name)
    kind = kind[0] if kind else ""
    room = NAME_MAX - len(kind)
    t = re.sub(r" - (Pocket (Sports|Fighting|Casino)|Real Casino) Series$", "", base(name))
    t = re.sub(r"^([^-]*), The\b", r"The \1", t)
    t = t.replace("_", "&")
    if len(t) > room:
        t = re.sub(r" Version$", "", t)
    while len(t) > room and " - " in t:
        t = t[:t.rfind(" - ")]
    return t + kind


def descr(name, g):
    out = ['<game id="%s">' % (g["id"] if g else 0), "    <name>%s</name>" % plain(title_of(name))]
    if g:
        text = shorten(plain(g.get("summary") or ""))
        if text:
            out.append("    <desc>%s</desc>" % text)
        if g.get("total_rating"):
            out.append("    <rating>%.2f</rating>" % (g["total_rating"] / 100))
        here = [d["date"] for d in g.get("release_dates") or [] if d.get("date") and d.get("platform") in (NGP, NGPC)]
        date = min(here) if here else g.get("first_release_date")
        if date and date >= LAUNCH:          # an earlier one is only a year
            out.append("    <releasedate>%s</releasedate>" % time.strftime("%Y%m%dT000000", time.gmtime(date)))
        who = g.get("involved_companies") or []
        dev = [c["company"]["name"] for c in who if c.get("developer") and c.get("company")]
        pub = [c["company"]["name"] for c in who if c.get("publisher") and c.get("company")]
        who = r"([A-Z][\w&' ]*?)(?= and published|,| for | in |\.)"
        if not dev and not pub:             # IGDB gives them in its text only
            m = re.search("developed (and published )?by " + who, text)
            dev = [m[2]] if m else []
            m = re.search("published by " + who, text)
            pub = [m[1]] if m else []
        if dev or pub:
            out.append("    <developer>%s</developer>" % plain((dev or pub)[0]))
        if pub:
            out.append("    <publisher>%s</publisher>" % plain(pub[0]))
        genres = [re.sub(r"\s*\(.*?\)", "", x["name"]) for x in g.get("genres") or []]
        if genres:
            out.append("    <genre>%s</genre>" % plain("-".join(genres[:2])))
        modes = {x["name"] for x in g.get("game_modes") or []}
        if modes:
            two = modes - {"Single player"} or re.search(r"link cable|(2|two)[- ]player|two player", text, re.I)
            out.append("    <players>%s</players>" % ("1-2" if two else "1"))
    return "\n".join(out) + "\n</game>\n"


# ---- pictures --------------------------------------------------------------------------------

def encode(im, bits, dither):
    """RGB444 or RGB555 with the header; with dither a smooth change of colour shows no bands"""
    import numpy as np
    a = np.asarray(im.convert("RGB"), dtype=np.float32) * (((1 << bits) - 1) / 255)
    if dither:
        t = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], dtype=np.float32) + 0.5) / 16
        a = a + np.tile(t, (im.height // 4 + 1, im.width // 4 + 1))[:im.height, :im.width, None]
    else:
        a = a + 0.5
    a = np.minimum(a.astype(np.uint16), (1 << bits) - 1)
    v = a[..., 0] << (2 * bits) | a[..., 1] << bits | a[..., 2]
    return np.array([im.width, im.height], "<u2").tobytes() + v.astype("<u2").tobytes()


def cover_row(y):
    """A row of the screen cover, four samples per pixel in each direction: R, G, B, A"""
    sys.path.insert(0, HERE)
    import make_assets
    row = []
    for x in range(W):
        s, n = [0, 0, 0], 0
        for j in range(4):
            for i in range(4):
                c = make_assets.cover(x + (i + 0.5) / 4, y + (j + 0.5) / 4, BOX, 90.5, 201.5)
                if c:
                    n += 1
                    s = [a + min(255, max(0, b)) for a, b in zip(s, c)]
        row += [int(v / n + 0.5) for v in s] + [n * 255 // 16] if n else [0, 0, 0, 0]
    return bytes(row)


def trimmed(im, box):
    """The art without the edge of the box: the parts of its size to cut off left, top, right, bottom"""
    return im.crop((int(im.width * box[0]), int(im.height * box[1]),
                    int(im.width * (1 - box[2])), int(im.height * (1 - box[3]))))


def windows(im, w):
    """Where to take the left and the right part of the art, w wide: where most is to be seen"""
    import numpy as np
    from PIL import ImageFilter
    a = np.asarray(im.filter(ImageFilter.GaussianBlur(1.5)).convert("RGB"), dtype=np.float32)
    e = np.abs(np.diff(a, axis=1)).sum(2)[1:] + np.abs(np.diff(a, axis=0)).sum(2)[:, 1:]
    col = np.minimum(e, 90).sum(0) + (a.max(2) - a.min(2)).sum(0)[1:] * 0.15
    c = np.concatenate(([0], np.cumsum(col)))
    n, half = len(col), im.width // 2
    left = max(range(0, max(1, half - w + 1), 2), key=lambda x: c[min(n, x + w)] - c[x] - x * 0.02)
    right = max(range(max(0, min(half, im.width - w)), im.width - w + 1, 2), key=lambda x: c[min(n, x + w)] - c[x])
    return left, right


def lettering(name):
    """The title itself, for a game without a logo"""
    from PIL import Image, ImageDraw, ImageFont
    font = ImageFont.load_default(64)
    im = Image.new("RGBA", (2000, 120))
    ImageDraw.Draw(im).text((20, 20), title_of(base(name)).split(" - ")[0], font=font, fill=(255, 226, 120), stroke_width=2, stroke_fill=(255, 226, 120))
    return im


def bezel(art, logo, name, plate, spots):
    """The art left and right of the screen cover, its colours above and below, the logo on top"""
    import numpy as np
    from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter, ImageOps
    if not spots:
        art = trimmed(art, EDGE)
    part = 88                               # wide, partly under the cover
    if spots:                               # x, y and height of each part, in parts of the size
        sides = []
        for x, y, h in spots:
            ph = min(art.height * h, art.width * H / part)
            pw = ph * part / H
            x, y = min(art.width * x, art.width - pw), min(art.height * y, art.height - ph)
            sides.append(art.resize((part, H), Image.LANCZOS, (x, y, x + pw, y + ph)))
    else:
        k = max(H / art.height, 2 * part / art.width)
        big = art.resize((max(2 * part, round(art.width * k)), max(H, round(art.height * k))), Image.LANCZOS)
        big = big.crop((0, (big.height - H) // 2, big.width, (big.height - H) // 2 + H))
        sides = [big.crop((x, 0, x + part, H)) for x in windows(big, part)]
    sides = [ImageEnhance.Sharpness(s).enhance(1.4) for s in sides]

    back = ImageOps.fit(art, (W, H), Image.LANCZOS).filter(ImageFilter.GaussianBlur(14))
    back = ImageEnhance.Brightness(ImageEnhance.Color(back).enhance(1.25)).enhance(0.5)
    ramp = Image.linear_gradient("L").rotate(90).resize((30, H))     # 0 at the left, 255 at the right
    mask = Image.new("L", (part, H), 255)
    mask.paste(ImageOps.invert(ramp), (part - 30, 0))
    back.paste(sides[0], (0, 0), mask)
    back.paste(sides[1], (W - part, 0), ImageOps.mirror(mask))

    shade = Image.new("L", (W, H), 0)
    ImageDraw.Draw(shade).rounded_rectangle((BOX[0] - 1, BOX[1] + 1, BOX[2] + 3, BOX[3] + 5), BOX[4] + 2, fill=190)
    back.paste((0, 0, 0), (0, 0), shade.filter(ImageFilter.GaussianBlur(4)))
    back.paste(plate, (0, 0), plate)

    logo = (logo or lettering(name)).convert("RGBA")
    logo = logo.crop(logo.getchannel("A").point(lambda v: 255 if v > 24 else 0).getbbox())
    k = min(176 / logo.width, 38 / logo.height)
    size = (max(1, round(logo.width * k)), max(1, round(logo.height * k)))
    logo = logo.resize(size, Image.LANCZOS)
    x, y = (W - size[0]) // 2, 22 - size[1] // 2
    layer = Image.new("RGBA", (W, H))
    layer.paste(logo, (x, y))
    alpha = layer.getchannel("A")
    grey, seen = np.asarray(logo.convert("L"), np.float32), np.asarray(logo.getchannel("A"), np.float32)
    light = (grey * seen).sum() / (seen.sum() + 1) < 95     # a dark logo gets a light edge
    glow = alpha.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(1.2 if light else 2))
    glow = ImageChops.multiply(glow.point(lambda v: min(255, v * 2)), Image.new("L", (W, H), 235))
    back.paste((235, 238, 245) if light else (0, 0, 0), (0, 0), glow)
    back.paste(layer, (0, 0), alpha)
    return back


# ---- make ------------------------------------------------------------------------------------

STATE = {}


def start(state):
    STATE.update(state)


def one(job):
    """All files of one title and art"""
    from PIL import Image
    crcs, name, g, box, logo, spots, art = job
    Image.MAX_IMAGE_PIXELS = None
    files = {}
    if box:
        im = Image.open(box).convert("RGB")
        small = im.resize((116, min(150, round(116 * im.height / im.width))), Image.LANCZOS)
        plate = Image.frombytes("RGBA", (W, H), STATE["plate"])
        back = bezel(Image.open(art).convert("RGB") if art else im, Image.open(logo) if logo else None,
                     name, plate, spots)
        for bits in (4, 5):
            ext = str(bits) * 3
            files["Images/160/%s." + ext] = encode(small, bits, bits == 4)
            files["Images/Bezels/%s." + ext] = encode(back, bits, True)
        if STATE["sheet"]:
            back.save(os.path.join(STATE["sheet"], crcs[0][0] + ".png"))
    for crc, own in crcs:
        for path, data in [("Descr/%s.txt", descr(own, g).encode("ascii"))] + list(files.items()):
            d, f = os.path.split(path % crc)
            d = os.path.join(STATE["out"], "Metadata", "NGP", d, crc[0])
            os.makedirs(d, exist_ok=True)
            with open(os.path.join(d, f), "wb") as o:
                o.write(data)
    return crcs[0][0], name, bool(box), bool(logo), bool(g and g.get("summary"))


def make(cache, out, only, sheet, jobs):
    roms = {}
    for s in SYSTEMS:
        with open(os.path.join(cache, s + ".dat"), encoding="utf-8") as f:
            for m in re.finditer(r'rom \( name "([^"]+)" size \d+ crc ([0-9A-F]{8})', f.read()):
                roms[m[2]] = m[1]
    for crc, name in tsv("extra_crcs.tsv"):
        roms.setdefault(crc, name)

    with open(os.path.join(cache, "igdb.json"), encoding="utf-8") as f:
        games = {g["id"]: g for g in json.load(f)}
    names = {}
    for g in games.values():
        for n in [g["name"]] + [a["name"] for a in g.get("alternative_names") or []]:
            names.setdefault(norm(n), g)
    links = {r[0]: r[1:] for r in tsv("games.tsv")}
    crops = {r[0]: r[1:] for r in tsv("crops.tsv")}

    lib = {"Boxarts": [], "Logos": []}
    for s in reversed(SYSTEMS):             # the art of the color version first
        for kind, files in lib.items():
            d = os.path.join(cache, "lib", s.replace(" ", "_"), "Named_" + kind)
            files += [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith(".png") and f[0] != "."]

    def find(kind, name, other):
        """The picture of this very version, or of the same title, the same region first"""
        if other == "none":
            return None
        if other and "/" in other:
            return os.path.join(cache, other)
        region = set(re.split(r"[,()]\s*", re.sub(r"^[^(]*", "", name)))
        want = norm(other if other and other != "-" else base(name))
        best = None
        for f in lib[kind]:
            n = os.path.basename(f)
            if want == norm(base(name)) and n[:-4] == re.sub(r"\.ng[pc]$", "", name).replace("&", "_"):
                return f
            if norm(base(n)) == want:
                score = len(region & set(re.split(r"[,()]\s*", re.sub(r"^[^(]*", "", n[:-4]))))
                if best is None or score > best[0]:
                    best = (score, f)
        return best and best[1]

    todo, unknown = {}, []
    for crc, name in sorted(roms.items(), key=lambda r: r[1]):
        t = base(name)
        if only and only.lower() not in t.lower():
            continue
        link = links.get(t, ["", "", ""])
        if link[0] and link[0] != "-":
            g = {}
            for n in link[0].split(","):
                g = {**games[int(n)], **g}
        else:
            g = None if link[0] else names.get(norm(t)) or names.get(norm(title_of(base(name))))
        if not g and link[0] != "-":
            unknown.append(t)
        box = find("Boxarts", name, link[1])
        todo.setdefault((t, os.path.realpath(box) if box else None), [[], name, g, box, find("Logos", name, link[2])])[0].append((crc, name))
    if unknown:
        print("not on IGDB:", ", ".join(sorted(set(unknown))))

    work = []
    for (t, _), (crcs, name, g, box, logo) in todo.items():
        spots, art = None, None
        file = os.path.splitext(os.path.basename(box))[0] if box else ""
        r = crops.get(file) or crops.get(base(file))
        if r:
            art = os.path.join(cache, r[0]) if r[0] != "-" else None
            spots = [tuple(float(v) / 100 for v in p.split(",")) for p in r[1].split(";")]
        work.append((crcs, name, g, box, logo, spots, art))

    with cf.ProcessPoolExecutor(jobs) as pool:
        plate = b"".join(pool.map(cover_row, range(H), chunksize=8))
    for d in (out, sheet):
        if d:
            os.makedirs(d, exist_ok=True)
    state = {"plate": plate, "out": out, "sheet": sheet}
    with cf.ProcessPoolExecutor(jobs, initializer=start, initargs=(state,)) as pool:
        done = list(pool.map(one, work))
    for text, n in (("box art", 2), ("logo", 3), ("text", 4)):
        miss = sorted({d[1] for d in done if not d[n]})
        print("%d pictures, without %s: %s" % (len(done), text, "; ".join(miss) or "none"))
    if sheet:
        sheets(sheet, done)
    if not only:
        pack(out)


def sheets(folder, done):
    from PIL import Image, ImageDraw
    done = [d for d in done if d[2]]
    for n in range(0, len(done), 20):
        s = Image.new("RGB", (5 * 326, 4 * 256), (40, 40, 40))
        for i, d in enumerate(done[n:n + 20]):
            x, y = i % 5 * 326 + 3, i // 5 * 256 + 2
            s.paste(Image.open(os.path.join(folder, d[0] + ".png")), (x, y))
            ImageDraw.Draw(s).text((x, y + 241), "%d %s" % (n + i, base(d[1])[:50]), fill="white")
        s.save(os.path.join(folder, "sheet%d.png" % (n // 20)))


def pack(out):
    root = os.path.join(out, "Metadata")
    files = sorted(os.path.join(d, f) for d, _, fs in os.walk(root) for f in fs)
    path = os.path.join(out, "NGPMetadata.zip")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in files:
            info = zipfile.ZipInfo(os.path.relpath(f, out), (2026, 1, 1, 0, 0, 0))
            info.compress_type, info.external_attr = zipfile.ZIP_DEFLATED, 0o644 << 16
            with open(f, "rb") as i:
                z.writestr(info, i.read())
    print("%s: %d files, %.1f MB" % (path, len(files), os.path.getsize(path) / 1e6))


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("what", choices=("fetch", "make"))
    p.add_argument("cache")
    p.add_argument("outdir", nargs="?")
    p.add_argument("--only", help="only the titles with this text, without the zip")
    p.add_argument("--sheet", help="folder for the overviews")
    p.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 4))
    a = p.parse_args()
    if a.what == "fetch":
        fetch(a.cache)
    elif a.outdir:
        make(a.cache, a.outdir, a.only, a.sheet, a.jobs)
    else:
        p.error("make needs an outdir")


if __name__ == "__main__":
    main()
