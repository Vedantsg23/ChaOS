"""Makes a web font of the letters in programs/canvas/letters.c, so that the
website can write the way ChaOS does. Needs shapely, fonttools and brotli."""
import pathlib
import re

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from shapely.geometry import LineString
from shapely.ops import unary_union

ROOT = pathlib.Path(__file__).parent.parent
source = (ROOT / "programs/canvas/letters.c").read_text()
table = source[source.index("shapes[] = {"):source.index("#define MOST_POINTS")]
signs = {"TIMES": "×", "DIVIDE": "÷", "DEGREE": "°", "RUPEE": "₹", "RIGHT": "→", "LEFT": "←", "TICK": "✓", "ROOT": "√", "SQUARED": "²"}
letters = {}
for name, wide, way in re.findall(r"\{ ('(?:\\.|[^'])'|[A-Z_]+), (\d+), \"([^\"]*)\" \}", table):
    char = signs.get(name) if name[0] != "'" else name[1:-1].replace("\\'", "'").replace("\\\\", "\\")
    if char:
        letters[char] = int(wide), way
letters["’"] = letters["'"]
letters["“"] = letters["”"] = letters['"']
letters["–"] = letters["-"]


def strokes(way):
    for stroke in filter(None, way.split(";")):
        points = [tuple(map(float, p.split(","))) for p in stroke.split()]
        line = []
        for i, (x, y, *r) in enumerate(points):
            if not r or i in (0, len(points) - 1):
                line.append((x, y))
                continue
            (ax, ay), (bx, by) = points[i - 1][:2], points[i + 1][:2]
            a = r[0] / max(((ax - x) ** 2 + (ay - y) ** 2) ** 0.5, 1)
            b = r[0] / max(((bx - x) ** 2 + (by - y) ** 2) ** 0.5, 1)
            for k in range(9):
                t = k / 8
                u = 1 - t
                line.append((x + u * u * (ax - x) * a + t * t * (bx - x) * b, y + u * u * (ay - y) * a + t * t * (by - y) * b))
        yield line


def build(weight, style, pen_width):
    names, cmap, glyphs, metrics = [".notdef"], {}, {".notdef": TTGlyphPen(None).glyph()}, {".notdef": (500, 0)}
    for char, (wide, way) in letters.items():
        name = f"u{ord(char):04X}"
        pen = TTGlyphPen(None)
        shape = unary_union([LineString(s).buffer(pen_width / 2, quad_segs=5) for s in strokes(way)]) if way else None
        for part in getattr(shape, "geoms", [shape] if shape else []):
            part = part.simplify(0.12)
            for ring, clockwise in [(part.exterior, True), *[(h, False) for h in part.interiors]]:
                points = list(ring.coords)[:-1]
                if ring.is_ccw == clockwise:
                    points.reverse()
                pen.moveTo((round(points[0][0] * 10 + 75), round(points[0][1] * 10)))
                for x, y in points[1:]:
                    pen.lineTo((round(x * 10 + 75), round(y * 10)))
                pen.closePath()
        names.append(name)
        cmap[ord(char)] = name
        glyphs[name] = pen.glyph()
        metrics[name] = ((wide + 15) * 10, 0)
    cmap[0xA0] = cmap[32]
    font = FontBuilder(1000, isTTF=True)
    font.setupGlyphOrder(names)
    font.setupCharacterMap(cmap)
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics({n: (w, getattr(font.font["glyf"][n], "xMin", 0) or 0) for n, (w, _) in metrics.items()})
    font.setupHorizontalHeader(ascent=930, descent=-270)
    font.setupNameTable({"familyName": "ChaOS", "styleName": style})
    font.setupOS2(sTypoAscender=930, sTypoDescender=-270, usWinAscent=930, usWinDescent=270, usWeightClass=weight, sxHeight=500, sCapHeight=700)
    font.setupPost()
    font.font.flavor = "woff2"
    out = ROOT / f"web/public/chaos-{weight}.woff2"
    out.parent.mkdir(parents=True, exist_ok=True)
    font.save(out)
    print(out.name, len(names), "letters,", out.stat().st_size, "bytes")


build(400, "Regular", 8.2)
build(600, "Medium", 11)
