# Runs inside FreeCAD (FreeCADCmd): MatterSense's typed material cards, as
# FreeCAD and CalculiX themselves read them.
#
#   MS_CARDS=<folder written by test_material_card with MS_CARD_OUT>
#   MS_OUT=<result.json>  FREECAD_USER_HOME=<an empty folder>
#
# 1. units-0..5.FCMat hold every property in every unit offered. FreeCAD
#    must load each card and give every quantity the SI value written beside
#    it: a unit misspelled, or of another size, fails here.
# 2. FreeCAD's cantilever example is given the typed card and solved.
# 3. <name>-material.inp goes into CalculiX as it is, on a bar of one
#    element pulled along x. The answers are worked out by hand:
#      100 MPa on 210 GPa over 100 mm:           0.0476190 mm
#      400 MPa, yield 355, 155 MPa over 0.15:    4.54532 mm
#      1 MPa on 20.5 MPa by direction:           4.87805 mm

import glob
import json
import os
import re
import shutil
import subprocess
import traceback

import FreeCAD

out = {"ok": False, "wrong": []}
SI = {"Density": "kg/m^3", "ThermalConductivity": "W/m/K", "SpecificHeat": "J/kg/K",
      "ThermalExpansionCoefficient": "m/m/K", "ThermalExpansionReferenceTemperature": "K",
      "ElectricalConductivity": "S/m", "DynamicViscosity": "Pa*s", "KinematicViscosity": "m^2/s",
      "ImpactCharpy": "J", "AngleOfFriction": "deg"}
PERCENT = {"Elongation", "YieldStrain", "UltimateStrain", "ReductionOfArea"}

BAR = """*NODE, NSET=ALL
1, 0, 0, 0
2, 100, 0, 0
3, 100, 10, 0
4, 0, 10, 0
5, 0, 0, 10
6, 100, 0, 10
7, 100, 10, 10
8, 0, 10, 10
*ELEMENT, TYPE=C3D8, ELSET=BAR
1, 1, 2, 3, 4, 5, 6, 7, 8
*INCLUDE, INPUT=%(material)s
*SOLID SECTION, ELSET=BAR, MATERIAL=%(name)s
*NSET, NSET=END
2, 3, 6, 7
*BOUNDARY
1, 1, 3
4, 1, 1
4, 3, 3
5, 1, 2
8, 1, 1
*STEP, INC=1000
*STATIC
0.1, 1.
*CLOAD
END, 1, %(force)s
*NODE PRINT, NSET=END
U
*END STEP
"""


def pull(folder, material, stress):
    name = re.search(r"\*MATERIAL, NAME=(\S+)", open(os.path.join(folder, material)).read()).group(1)
    job = "bar-%s-%s" % (material.split("-material")[0], stress)
    with open(os.path.join(folder, job + ".inp"), "w") as f:
        f.write(BAR % {"material": material, "name": name, "force": stress * 100.0 / 4})
    r = subprocess.run(["ccx", job], cwd=folder, capture_output=True, text=True, timeout=60)
    dat = open(os.path.join(folder, job + ".dat")).read()
    rows = [l.split() for l in dat.splitlines() if re.match(r"\s*[2367]\s", l)]
    if not rows:
        raise RuntimeError(r.stdout[-1500:])
    return sum(float(x[1]) for x in rows[-4:]) / 4


try:
    import Materials

    cards = os.environ["MS_CARDS"]
    home = os.environ["FREECAD_USER_HOME"]
    if not os.path.realpath(FreeCAD.getUserAppDataDir()).startswith(os.path.realpath(home)):
        raise RuntimeError("refusing to run outside the throwaway FREECAD_USER_HOME")
    lib = os.path.join(home, "Material", "MatterSense")
    os.makedirs(lib, exist_ok=True)
    for c in glob.glob(cards + "/*.FCMat"):
        shutil.copy(c, lib)
    manager = Materials.MaterialManager()
    manager.refresh()

    def load(name):
        text = open(os.path.join(cards, name + ".FCMat"), encoding="utf-8").read()
        return manager.getMaterial(re.search(r'UUID: "([0-9a-f-]{36})"', text).group(1))

    compared = 0
    for k in range(6):
        want = json.load(open(cards + "/units-%d.json" % k))
        props = load("units-%d" % k).PhysicalProperties
        for key, si in want.items():
            text = props.get(key)
            if text is None:
                out["wrong"].append("units-%d %s: not in FreeCAD's card" % (k, key))
                continue
            q = FreeCAD.Units.Quantity(text)
            unit = SI.get(key)
            if key in PERCENT:
                got = q.Value / 100
            elif key == "FractureToughness":
                got = q.Value * 1e6
            elif unit or "Strength" in key or "Modulus" in key:
                one = FreeCAD.Units.Quantity("1 " + (unit or "Pa"))
                if one.Unit != q.Unit:
                    out["wrong"].append("units-%d %s: %r is a %s in FreeCAD" % (k, key, text, q.Unit))
                    continue
                got = q.Value / one.Value
            else:
                got = q.Value
            compared += 1
            if abs(got - si) > 1e-5 * abs(si):  # FreeCAD gives six digits
                out["wrong"].append("units-%d %s: %r is %r in FreeCAD, %r here" % (k, key, text, got, si))
    out["compared"] = compared
    mat = load("units-0")
    rows = mat.getPhysicalValue("ElasticProperties")
    out["elastic_by_temperature"] = [str(x) for x in rows.Array[0]] if hasattr(rows, "Array") else str(rows)

    # FreeCAD's own cantilever, of the typed steel.
    from femexamples import ccx_cantilever_faceload as example
    from femtools import ccxtools

    typed = load("typed").PhysicalProperties
    doc = example.setup()
    obj = next(o for o in doc.Objects if o.isDerivedFrom("App::MaterialObjectPython"))
    m = obj.Material
    for key in ("YoungsModulus", "PoissonRatio", "Density"):
        m[key] = typed[key]
    obj.Material = m
    doc.recompute()
    work = os.path.join(os.path.dirname(os.environ["MS_OUT"]), "ccx")
    os.makedirs(work, exist_ok=True)
    solver = next(o for o in doc.Objects if o.isDerivedFrom("Fem::FemSolverObjectPython"))
    solver.WorkingDir = work
    fea = ccxtools.FemToolsCcx(doc.getObject("Analysis"), solver)
    fea.update_objects()
    fea.setup_working_dir(work)
    fea.setup_ccx()
    out["prerequisites"] = fea.check_prerequisites()
    fea.write_inp_file()
    inp = open(fea.inp_file_name).read()
    out["freecad_elastic"] = re.search(r"\*ELASTIC\n(.*)\n", inp).group(1)
    fea.ccx_run()
    fea.load_results()
    result = next(o for o in doc.Objects if o.isDerivedFrom("Fem::FemResultObject"))
    out["cantilever_mm"] = max(result.DisplacementLengths)

    out["bars"] = {"elastic": pull(cards, "typed-material.inp", 100), "plastic": pull(cards, "typed-material.inp", 400),
                   "direction": pull(cards, "units-1-material.inp", 1)}
    hand = {"elastic": 0.0476190, "plastic": 4.54532, "direction": 4.87805}
    for key, v in hand.items():
        if abs(out["bars"][key] - v) > 1e-4 * v:
            out["wrong"].append("%s bar: %r mm, by hand %r" % (key, out["bars"][key], v))
    e = [float(x) for x in out["freecad_elastic"].split(",")]
    if abs(e[0] - 210000) > 1 or abs(e[1] - 0.3) > 1e-6:
        out["wrong"].append("FreeCAD wrote %s" % e)
    out["ok"] = not out["wrong"] and compared > 200
except Exception:
    out["error"] = traceback.format_exc()

with open(os.environ["MS_OUT"], "w") as f:
    json.dump(out, f, indent=2)
print(json.dumps(out, indent=2))
