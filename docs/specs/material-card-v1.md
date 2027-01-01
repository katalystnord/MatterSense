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

## 7. For later: moisture

**Status: noted 2027-01-01, not approved and not built.** Cardboard, plastic
films, nylon, wood and natural fiber composites change with the water in them.
GridForge wants to model that from the cards MatterSense writes, so the names
and units are agreed for both before either uses them; David decides.

Every field is optional, and none is asked for or assumed:

1. **The state a value was measured in**, kept with the value's source:
   relative humidity, temperature, moisture content, and how the specimen was
   conditioned. The smallest step, and the first. Its simplest form is the one
   plastics data sheets use: dry, or conditioned at 50 % humidity. That suits
   nylon; cardboard and wood need the humidity or moisture content itself.
2. Water held at each relative humidity, as a table; wetting and drying apart
   if known.
3. Stiffness, yield and strength by moisture content, as tables, by direction
   if wanted.
4. Swelling per unit of moisture content: along, across and through the sheet.
5. How fast moisture spreads (diffusion coefficient), by direction, perhaps by
   moisture content.
6. **What moisture content is counted against**, dry mass or total mass: always
   stated where a moisture content is.

**A test case.** The study behind `tests/fixtures/braunschweig-14125` (Zenodo
17611621, CC BY 4.0) soaked hemp laminates in water at 80 °C for up to 44 hours
and weighed them. Means of testXpert's results, without the specimens that had
a sensor inside:

| Specimens | Mass gained | Ef | Strength |
|---|---|---|---|
| Kept dry (4) | -0.3 % | 10.0 GPa | 180 MPa |
| Soaked (7) | 9.6 % | 4.0 GPa | 130 MPa |
| Soaked, then partly dried (7) | 4.3 % | 5.8 GPa | 122 MPa |

- Partly dried specimens are weaker than soaked ones, so strength is not a
  function of moisture content alone here. A value's state needs its history
  (field 1), and a table by moisture content (field 3) must say whether the
  specimens were wetted or dried.
- The study counts mass gained against the mass at the start, a third basis
  beside the two in field 6.
- It has nothing for fields 2 and 4: no humidity steps and no swelling. The mass
  over time may serve field 5, but was still rising at 44 hours.

**Where it would be kept.** In the comment block (section 3), as `Damping` is,
until FreeCAD has a model for it. Its model format has table properties, so a
model of our own may be possible; not tried.

## 8. Proposal: how values are defined, and other formats

**Status: proposed 2027-01-01 with GridForge; the direction is agreed with
David, nothing is built.**

1. **The card stays `.FCMat`**, with FreeCAD's names for the fields.
2. **A value is defined by the standard for its material**, named in its source
   as now. Metals: ISO 6892-1. Plastics: the test standards that ISO 10350-1
   (single values) and ISO 11403 (curves) call for, which the CAMPUS database
   of suppliers' data is built on. Fiber composites: ISO 10350-2. Plastic films
   and sheets under 1 mm: ISO 527-3. Paper and board: not looked into yet.
3. **Bending stiffness gives both numbers.** The card's value is corrected for
   shear (section 5), which is what a simulation needs; the value as tested is
   named in its source, which is what a data sheet gives.
4. **Other formats when someone needs them**, as files read or written, never
   as a dependency. MatML 3.1 first: Ansys Workbench exports and imports it.
   VMAP after that: it carries whole simulation results, material being one of
   its four parts. ISO 10303-235 is not planned.

Known from the standards' published descriptions, not their text. Before any
field is fixed, ISO 10350-1:2025 is to be read for its conditions.
