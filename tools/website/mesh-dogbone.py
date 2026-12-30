#!/usr/bin/env python3
"""Draws docs/assets/mesh-dogbone.svg, the website's background: one end of an
ISO 527-2 type 1A test piece, meshed by gmsh and seen from above.

    tools/website/mesh-dogbone.py       (needs gmsh and numpy)
"""
import math, pathlib, subprocess, tempfile
import numpy as np

OUT = pathlib.Path(__file__).resolve().parents[2] / "docs/assets/mesh-dogbone.svg"
# mm: half widths of waist and grip, shoulder radius, thickness, drawn lengths
WAIST, GRIP, RADIUS, THICK, GAUGE, END = 5.0, 10.0, 24.0, 4.0, 40.0, 33.0
RUN = math.sqrt(RADIUS**2 - (RADIUS - (GRIP - WAIST))**2)

GEO = f"""
SetFactory("OpenCASCADE");
Point(1)={{-{GAUGE},-{WAIST},0}}; Point(2)={{0,-{WAIST},0}}; Point(3)={{0,-{WAIST + RADIUS},0}};
Point(4)={{{RUN},-{GRIP},0}}; Point(5)={{{RUN + END},-{GRIP},0}}; Point(6)={{{RUN + END},{GRIP},0}};
Point(7)={{{RUN},{GRIP},0}}; Point(8)={{0,{WAIST + RADIUS},0}}; Point(9)={{0,{WAIST},0}}; Point(10)={{-{GAUGE},{WAIST},0}};
Line(1)={{1,2}}; Circle(2)={{2,3,4}}; Line(3)={{4,5}}; Line(4)={{5,6}}; Line(5)={{6,7}};
Circle(6)={{7,8,9}}; Line(7)={{9,10}}; Line(8)={{10,1}};
Curve Loop(1)={{1,2,3,4,5,6,7,8}}; Plane Surface(1)={{1}}; Extrude {{0,0,{THICK}}} {{ Surface{{1}}; }}
Field[1]=MathEval; Field[1].F="1.0+0.055*Max(0,x)"; Background Field=1;
Mesh.MeshSizeExtendFromBoundary=0; Mesh.MeshSizeFromPoints=0; Mesh.Algorithm=6;
"""


def mesh():
    with tempfile.TemporaryDirectory() as d:
        d = pathlib.Path(d)
        (d / "a.geo").write_text(GEO)
        subprocess.run(["gmsh", "-2", "-format", "msh22", "-o", d / "a.msh", d / "a.geo"],
                       check=True, stdout=subprocess.DEVNULL)
        text = (d / "a.msh").read_text().split("\n")
    i, j = text.index("$Nodes"), text.index("$Elements")
    nodes = {int(a[0]): [float(v) for v in a[1:4]]
             for a in (l.split() for l in text[i + 2:i + 2 + int(text[i + 1])])}
    rows = (l.split() for l in text[j + 2:j + 2 + int(text[j + 1])])
    return nodes, [[int(v) for v in a[-3:]] for a in rows if a[1] == "2"]


def main():
    nodes, triangles = mesh()
    center = np.array([RUN / 2, 0, THICK / 2])
    eye = np.array([-6.0, -62.0, 62.0])
    ahead = (center - eye) / np.linalg.norm(center - eye)
    right = np.cross(ahead, [0, 0, 1]); right /= np.linalg.norm(right)
    up = np.cross(right, ahead)
    turn = math.radians(16)          # the piece climbs to the right
    points = {}
    for n, p in nodes.items():
        q = np.array(p) - eye
        x, y = q @ right / (q @ ahead), q @ up / (q @ ahead)
        points[n] = (x * math.cos(turn) - y * math.sin(turn), x * math.sin(turn) + y * math.cos(turn))
    middle = np.mean(list(nodes.values()), axis=0)
    edges = set()
    for t in triangles:
        a, b, c = (np.array(nodes[k]) for k in t)
        normal, face = np.cross(b - a, c - a), (a + b + c) / 3
        flat = abs(normal[2]) > .5 * np.linalg.norm(normal)
        out = np.array([0, 0, face[2] - THICK / 2]) if flat else np.array([0, face[1], 0])
        if not flat and abs(normal[0]) > .999 * np.linalg.norm(normal):
            out = np.array([face[0] - middle[0], 0, 0])
        if normal @ out < 0:
            normal = -normal
        if normal @ (eye - face) > 0:
            edges |= {tuple(sorted(e)) for e in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0]))}
    used = {n for e in edges for n in e}
    xs, ys = [points[n][0] for n in used], [points[n][1] for n in used]
    k = 2000 / (max(xs) - min(xs))
    at = {n: (round((points[n][0] - min(xs)) * k), round((max(ys) - points[n][1]) * k)) for n in used}
    path = "".join(f"M{at[a][0]} {at[a][1]}L{at[b][0]} {at[b][1]}" for a, b in sorted(edges))
    height = round((max(ys) - min(ys)) * k)
    OUT.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 2000 {height}" width="2000" height="{height}">'
                   f'<path d="{path}" fill="none" stroke="#8fd6b8" stroke-width="1.6"/></svg>\n')
    print(len(edges), "edges,", height, "high,", OUT.stat().st_size, "bytes")


main()
