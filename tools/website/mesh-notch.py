#!/usr/bin/env python3
"""Draws docs/assets/mesh-notch.svg, the background at the top of the website:
a plate with a V-notch and a crack, pulled up and down. The mesh is gmsh's; how
it opens and where the stress gathers is solved here (linear triangles, plane
stress), and the opening is drawn much enlarged.

    tools/website/mesh-notch.py         (needs gmsh, numpy and scipy)
"""
import pathlib, subprocess, tempfile
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.linalg import spsolve

OUT = pathlib.Path(__file__).resolve().parents[2] / "docs/assets/mesh-notch.svg"
# the crack's tip is the origin; units are the picture's own
LEFT, RIGHT, HALF, CRACK, MOUTH, PULL, POISSON = -1150, 520, 760, 70, 170, 0.06, 0.3
COLORS = ["#4f9f84", "#74c2a5", "#a5e3cb", "#f08a52"]   # little stress to much
LIMITS = [0.9, 1.5, 2.6]                                # times the stress far away

GEO = f"""
Point(1)={{0,0,0}}; Point(2)={{{CRACK},.5,0}}; Point(3)={{{RIGHT},{MOUTH},0}}; Point(4)={{{RIGHT},{HALF},0}};
Point(5)={{{LEFT},{HALF},0}}; Point(6)={{{LEFT},-{HALF},0}}; Point(7)={{{RIGHT},-{HALF},0}};
Point(8)={{{RIGHT},-{MOUTH},0}}; Point(9)={{{CRACK},-.5,0}};
Line(1)={{1,2}}; Line(2)={{2,3}}; Line(3)={{3,4}}; Line(4)={{4,5}}; Line(5)={{5,6}}; Line(6)={{6,7}};
Line(7)={{7,8}}; Line(8)={{8,9}}; Line(9)={{9,1}};
Curve Loop(1)={{1,2,3,4,5,6,7,8,9}}; Plane Surface(1)={{1}};
Field[1]=MathEval; Field[1].F="6+0.07*Sqrt(x*x+y*y)"; Background Field=1;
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
    xy = np.array([[float(v) for v in l.split()[1:3]] for l in text[i + 2:i + 2 + int(text[i + 1])]])
    rows = (l.split() for l in text[j + 2:j + 2 + int(text[j + 1])])
    return xy, np.array([[int(v) - 1 for v in a[-3:]] for a in rows if a[1] == "2"])


def solve(xy, tri):
    stiff = np.array([[1, POISSON, 0], [POISSON, 1, 0], [0, 0, (1 - POISSON) / 2]]) / (1 - POISSON**2)
    x, y = xy[tri, 0], xy[tri, 1]
    b = np.stack([y[:, 1] - y[:, 2], y[:, 2] - y[:, 0], y[:, 0] - y[:, 1]], 1)
    c = np.stack([x[:, 2] - x[:, 1], x[:, 0] - x[:, 2], x[:, 1] - x[:, 0]], 1)
    twice = x[:, 0] * b[:, 0] + x[:, 1] * b[:, 1] + x[:, 2] * b[:, 2]
    B = np.zeros((len(tri), 3, 6))
    B[:, 0, 0::2] = b; B[:, 1, 1::2] = c; B[:, 2, 0::2] = c; B[:, 2, 1::2] = b
    B /= twice[:, None, None]
    ke = np.einsum("eki,kl,elj,e->eij", B, stiff, B, np.abs(twice) / 2)
    dof = np.stack([2 * tri, 2 * tri + 1], 2).reshape(len(tri), 6)
    n = 2 * len(xy)
    K = coo_matrix((ke.ravel(), (np.repeat(dof, 6, 1).ravel(), np.tile(dof, (1, 6)).ravel())), (n, n)).tocsr()
    u = np.zeros(n)
    ends = np.flatnonzero(np.abs(np.abs(xy[:, 1]) - HALF) < 1e-6)
    u[2 * ends + 1] = PULL * xy[ends, 1]
    fixed = np.append(2 * ends + 1, 2 * ends)            # held in stiff grips
    free = np.setdiff1d(np.arange(n), fixed)
    u[free] = spsolve(K[free][:, free], -(K[free][:, fixed] @ u[fixed]))
    s = np.einsum("kl,elj,ej->ek", stiff, B, u[dof])
    mises = np.sqrt(s[:, 0]**2 - s[:, 0] * s[:, 1] + s[:, 1]**2 + 3 * s[:, 2]**2)
    return u.reshape(-1, 2), mises / PULL


def main():
    xy, tri = mesh()
    u, stress = solve(xy, tri)
    top = u[np.argmin(np.hypot(xy[:, 0] - RIGHT, xy[:, 1] - MOUTH)), 1]
    assert top > 0 and stress.argmax() == np.hypot(*xy[tri].mean(1).T).argsort()[:6][
        stress[np.hypot(*xy[tri].mean(1).T).argsort()[:6]].argmax()], "the stress peaks at the tip"
    p = xy + u - u[np.argmin(np.hypot(*xy.T))]
    at = np.rint(np.stack([p[:, 0] - LEFT, HALF - p[:, 1]], 1)).astype(int)
    level = {}
    for t, s in zip(tri, stress):
        for e in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            level[tuple(sorted(e))] = max(level.get(tuple(sorted(e)), 0), sum(s > v for v in LIMITS))
    paths = ""
    for k, color in enumerate(COLORS):
        d = "".join(f"M{at[a][0]} {at[a][1]}L{at[b][0]} {at[b][1]}" for (a, b), v in sorted(level.items()) if v == k)
        paths += f'<path d="{d}" stroke="{color}"/>'
    # the notch and the crack: dark inside, a firm edge around
    faces = {}
    for t in tri:
        for e in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            faces[tuple(sorted(e))] = faces.get(tuple(sorted(e)), 0) + 1
    rim = {n for e, k in faces.items() if k == 1 for n in e
           if xy[n, 0] >= 0 and abs(xy[n, 1]) <= MOUTH + 1e-6}
    line = [n for n in sorted(rim, key=lambda n: -xy[n, 0]) if xy[n, 1] > 0]
    line += [n for n in sorted(rim, key=lambda n: xy[n, 0]) if xy[n, 1] <= 0]
    d = "M" + "L".join(f"{at[n][0]} {at[n][1]}" for n in line)
    paths += f'<path d="{d}" fill="#04140e" stroke="#c9f2e2" stroke-width="2.6" stroke-linejoin="round"/>'
    w, h = RIGHT - LEFT, 2 * HALF
    OUT.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}">'
                   f'<g fill="none" stroke-width="1.2">{paths}</g></svg>\n')
    print(len(level), "edges, mouth opens", round(2 * top), "tip at", -LEFT, HALF, OUT.stat().st_size, "bytes")


main()
