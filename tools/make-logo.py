#!/usr/bin/env python3
"""MatterSense's logo: a tensile specimen, lying, cut across into pieces.

In the family of SurView's, GridForge's and PatternFab's (David,
2027-01-01): their colors, the isometric view, two shades to a solid, even
gaps that let the background through. The ends, where the machine grips, are
cool; the waist, where the specimen stretches and breaks, is hot.

Writes packaging/mattersense.svg and packaging/mattersense-small.svg, the
same specimen in three pieces with a sturdier waist, for 20 pixels and less;
and packaging/mattersense-on-dark.svg, the logo with lighter blues and teal,
for dark backgrounds of our own (the website, the Mac disk image).
Then run tools/make-icons.py. Needs shapely.
"""

import math
import pathlib

from shapely import affinity
from shapely.geometry import Polygon
from shapely.ops import unary_union

PACKAGING = pathlib.Path(__file__).resolve().parent.parent / "packaging"
NAVY, BLUE, DARK_TEAL, GREEN = "#0a437a", "#0e5f8f", "#188178", "#5fb55c"
ORANGE, RED = "#e46b3f", "#c94149"
ON_DARK = {NAVY: "#2374b5", BLUE: "#3fa0dc", DARK_TEAL: "#25a598"}
STEPS = 60


def quad(*points):
    """A face, given in x (along the specimen), y (across it) and z (up)."""
    c = math.cos(math.pi / 6)
    return Polygon([(c * (x - y), 0.5 * (x + y) - z) for x, y, z in points]).buffer(0)


def specimen(grip, waist, length, straight, shoulder, thick, cuts, colors):
    """Faces in drawing order: (shape, color). Half widths and half length;
    the waist is straight to `straight` and full width from `shoulder`."""
    def w(x):
        t = min(1, max(0, (abs(x) - straight) / (shoulder - straight)))
        return waist + (grip - waist) * t * t * (3 - 2 * t)

    tops, sides = [], []
    for p, q, (top, side) in zip(cuts, cuts[1:], colors):
        xs = [p + (q - p) * i / STEPS for i in range(STEPS + 1)]
        tops.append((quad(*[(x, w(x), 0) for x in xs], *[(x, -w(x), 0) for x in reversed(xs)]), top))
        seen = []
        for u, v in zip(xs, xs[1:]):
            wider = w(v) - w(u)
            # the near edge, and the far one where a shoulder turns it to the eye
            for s, faces_eye in ((1, wider < v - u), (-1, -wider > v - u)):
                if faces_eye:
                    seen.append(quad((u, s * w(u), 0), (v, s * w(v), 0), (v, s * w(v), -thick), (u, s * w(u), -thick)))
        sides.append((unary_union([f.buffer(0.002) for f in seen]), side))
    end = quad((length, -grip, 0), (length, grip, 0), (length, grip, -thick), (length, -grip, -thick))
    return sides + [(end, NAVY)] + tops


def write(path, faces, across, gap, note):
    """Each face less what lies over it, drawn `across` wide on 256 with
    `gap` between neighbors."""
    shown, above = [], Polygon()
    for shape, color in reversed(faces):
        shown.append((shape.difference(above), color))
        above = above.union(shape)
    x0, y0, x1, y1 = above.bounds
    k = across / max(x1 - x0, y1 - y0)
    place = [k, 0, 0, k, 128 - k * (x0 + x1) / 2, 128 - k * (y0 + y1) / 2]
    lines = []
    for shape, color in reversed(shown):
        shape = affinity.affine_transform(shape, place).buffer(-gap / 2, join_style=2)
        d = ""
        for part in getattr(shape, "geoms", [shape]):
            if part.area < 14:
                continue
            for ring in [part.exterior, *part.interiors]:
                points = list(ring.simplify(0.04).coords)[:-1]
                d += "M" + " ".join(f"{x:.1f} {y:.1f}" for x, y in points) + "Z"
        lines.append(f'  <path fill="{color}" d="{d}"/>')
    path.write_text('<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256" viewBox="0 0 256 256">\n'
                    f"  <!-- {note} Made by tools/make-logo.py. -->\n" + "\n".join(lines) + "\n</svg>\n")


if __name__ == "__main__":
    cold, mild, hot = (BLUE, NAVY), (GREEN, DARK_TEAL), (ORANGE, RED)
    logo = specimen(0.76, 0.27, 1.16, 0.30, 0.74, 0.56, [-1.16, -0.76, -0.29, 0.29, 0.76, 1.16],
                    [cold, mild, hot, mild, cold])
    write(PACKAGING / "mattersense.svg", logo,
          224, 5.4, "MatterSense's logo: a tensile specimen, hot where it breaks.")
    write(PACKAGING / "mattersense-on-dark.svg", [(shape, ON_DARK.get(color, color)) for shape, color in logo],
          224, 5.4, "MatterSense's logo for dark backgrounds.")
    write(PACKAGING / "mattersense-small.svg",
          specimen(0.86, 0.40, 1.16, 0.44, 0.56, 0.62, [-1.16, -0.5, 0.5, 1.16], [cold, hot, cold]),
          250, 9, "MatterSense's logo for 20 pixels and less.")
