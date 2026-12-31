# MatterSense material card, version 1

**Status: DRAFT, for David's review.**

A card is a FreeCAD material file, `<name>.FCMat`, that any program reading
FreeCAD's materials can use. MatterSense adds where each value came from, and
the few values FreeCAD has no field for, as comment lines it reads back.

## 1. Principles

1. **Nothing is required.** A value nobody gave is left out, never guessed.
2. **A value is kept as it was typed**, number and unit: 210 GPa stays
   210 GPa. Two exceptions, for FreeCAD: temperatures are written in
   kelvin, and mPa*s as g/m/s, which is the same number.
3. **Every value can say where it came from**: `measured`, `datasheet`,
   `handbook` or `note`, and a line of text.
4. **What MatterSense does not know, it keeps.** Models, fields, tags and
   appearance in a card made elsewhere are still there after saving. A value
   whose unit it cannot read is shown as it stands and left alone. Comments
   at the top of the file are kept; comments between its lines are not.

## 2. Files

| File | For | When |
|---|---|---|
| `<name>.FCMat` | FreeCAD, GridForge | always |
| `<name>-plastic.inp` | GridForge, CalculiX | with a plastic curve |
| `<name>-yieldpoints.txt` | FreeCAD FEM's yield points | with a plastic curve |
| `<name>-material.inp` | CalculiX, PrePoMax, Abaqus | with stiffness and Poisson's ratio |

`-material.inp` is in mm, N, s, tonnes and kelvin, and says so. Layouts of
the two plastic files: exports-v1.md.

## 3. The comment block

At the top of the file, after `---`:

```
# MatterSense material card, version 1
#   YoungsModulus: measured; E by ISO 6892-1:2019 (aligned), from Zx2.csv
#   PoissonRatio: handbook; steel
#   FlexuralStrength = 174 MPa: measured; sigma_fM by ISO 14125:1998
#   Damping = 0.002
```

- First line fixed; the lines that follow with `#` and three spaces belong
  to it.
- `Key: kind; text` is the source of a value written in the card.
- `Key = value unit: kind; text` is a value FreeCAD has no field for:
  `FlexuralStrength`, `Damping` (the damping ratio) and `GlassTransition`.
- `PlasticCurve` and `ElasticProperties` name the plastic curve and the
  stiffness by temperature.

## 4. Values

FreeCAD's own names, in FreeCAD's own models. The list, with each value's
units and limits, is `cardProperties()` in `src/core/MaterialCard.cpp`.
Strains and elongations are in percent, as in FreeCAD's library. Stiffness by
temperature is FreeCAD's `IsotropicLinearElasticArrays`.

A value found in more than one model of an opened card (density, in a solid
and a fluid) is changed in all of them.

## 5. Taken from a test

| Test | Value on the card |
|---|---|
| Tension | stiffness, yield (ReL, or the smallest proof strength), tensile strength, strength and elongation at break, plastic curve |
| Compression | stiffness, compressive strength |
| Bending | stiffness, bending strength |

Values are as reported. A result that was not determined is not offered.

**Bending stiffness.** The standards' formula leaves out the part of the
deflection that is shear, so it reads low on a short thick beam. For ISO 178
the card's value is `E = Ef (1 + r)` with `r = 2.4 (1 + v) (h/L)^2`, once
Poisson's ratio v is on the card; h is the thickness and L the span
(Timoshenko beam, shear coefficient 5/6). Without Poisson's ratio
the value is taken as measured and the source says so. Fiber composites
(ISO 14125) are not corrected: their shear stiffness does not follow from E
and v. Their source says the value belongs to that layup and direction.

## 6. Density by weighing

`density = m_air * density_water / (m_air - m_water)`, the immersion method;
the water's density from its temperature (Tanaka and others, Metrologia 38,
2001, 301).
