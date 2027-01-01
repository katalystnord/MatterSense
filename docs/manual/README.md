# MatterSense manual

For MatterSense 0.5. This manual grows with each release; what is not here
yet is listed under [What 0.5 does not do](#what-05-does-not-do).

1. [Installing](#installing)
2. [Analysing a tensile test](#analysing-a-tensile-test)
3. [Bending tests](#bending-tests)
4. [Compression tests](#compression-tests)
5. [Machine compliance](#machine-compliance)
6. [Reading the results](#reading-the-results)
7. [The chart: regions, labels, notes, the modulus window](#the-chart-regions-labels-notes-the-modulus-window)
8. [Figures and the report](#the-report)
9. [Test records](#test-records)
10. [DMTA tests](#dmta-tests)
11. [The material card](#the-material-card)
12. [Into other tools: spreadsheets, FreeCAD, CalculiX, VTK, PMD](#into-other-tools-spreadsheets-freecad-calculix-vtk-pmd)
13. [Reference curves from PlotTracer](#reference-curves-from-plottracer)
14. [Without a window: ms-analyze](#without-a-window-ms-analyze)
15. [What 0.5 does not do](#what-05-does-not-do)

## Installing

From the [download page](https://github.com/katalystnord/MatterSense/releases/latest):

| | |
|---|---|
| Windows | `MatterSense-0.5.0-Windows-x86_64.exe`, or the `.zip`, which needs no installing |
| macOS 13 or newer | `MatterSense-0.5.0-macOS-arm64.dmg` (M chips) or `-x86_64.dmg` (Intel) |
| Ubuntu 26.04 or newer | `sudo apt install ./mattersense_0.5.0-1_amd64.deb` |
| Other Linux of about that age | `chmod +x MatterSense-0.5.0-x86_64.AppImage`, then run it |

The first time, Windows may say it "protected your PC": choose More info,
then Run anyway. On a Mac, open it once, then press Open Anyway in System
Settings, Privacy & Security.

It carries everything it needs. On Linux the AppImage takes the C library and
the graphics driver from your system; on a system older than Ubuntu 26.04 it
says `GLIBC` and does not start.

To build it yourself, see [Building](../../README.md#building).

## Analysing a tensile test

MatterSense reads the file your testing machine exports: a CSV or text
file of columns, whatever its dialect (comma, semicolon or tab; decimal
point or comma; a block of `key;value` lines above the header; units in a
row of their own or in the column names). Nothing in the file is changed;
MatterSense only reads it.

Exports checked with real files from: **ZwickRoell** testXpert III (and a
French-language Zwick export); **Instron** Bluehill 2 and 3 (also in
Italian), Bluehill Universal and Merlin; **MTS** 793 (MultiPurpose
TestWare `.dat`, in English and German, with its data in blocks of 1024
rows read whole) and TestSuite (in English and French, decimal point or
comma); **Shimadzu** Trapezium (also in Japanese, in Shift-JIS). Column
names are recognised in English, German, French, Italian, Spanish,
Portuguese and Japanese; a controller's set point ("Sollwert",
"Command") is never taken as the force. Where no column fits, or several
do, the window asks which column is which.

**Several specimens in one file.** Trapezium can write a batch's
specimens side by side, each under its title. MatterSense then asks which
one to analyse ("Specimen in the file", under Data; `--specimen`
on the command line) and never picks one by itself. Each specimen is
read with its own rows only. The results and the record say which
specimen it was, and a record opens again on the same one. To analyse
another specimen of the file, choose it and save a record of its own.
When a file has two columns of one name (Trapezium writes "Force" in kN
and again in N), the name means the first, and the notes say so.

**The machine software's own results.** Some exports carry the results
the machine's software computed (Instron Bluehill writes a "Results
Table" above the curve; an MTS 793 file can hold a second, unlabelled
acquisition after the curve). MatterSense shows them under its own results, in
a section of their own, exactly as written: they are the file's, not
MatterSense's, and MatterSense neither checks nor uses them. Side by side they
show where two methods differ: a modulus found by Bluehill's "Automatic
Young's" is not ISO 527-1's fit between 0.05 % and 0.25 % strain. When
the file's own results give the area its software used, MatterSense takes
it; if the file's header gives dimensions that do not match it (Bluehill
can keep a method's default width and thickness there), the notes say so.

## The window

- **Test**, at the left, is the test as a tree and the checklist at the
  same time: the procedure, the data and its columns, the specimen, your
  notes and the results. A green mark is done; an amber one is missing,
  and its tooltip says what.
- **Properties**, under it, holds the fields of the row you choose. It
  moves to the next step by itself once a step is done, and stays where
  you put it while a step is unfinished.
- **The chart** is in the middle. The wheel zooms and dragging pans;
  **Show the whole curve** (View menu, toolbar) brings it all back, and
  **Zoom to the modulus window** shows the start, where the modulus is
  fitted.
- **Results**, **Notes on the curve** and **Messages** are under the
  chart. Messages keeps what the file said about itself, every file
  written and where, and anything that went wrong. A problem also stands
  over the chart.

Panels can be dragged, tabbed, floated and closed; the View menu brings
them back.

The status bar at the bottom always says the **one next step**, and the
field it is about is outlined. Follow it.

![The window on start: the status bar asks for the procedure](images/start.png)

### 1. Procedure

Choose the standard your test follows. It comes first because it decides
what else is asked: a bending test needs a span, a tensile test a gauge
length.

- **ISO 6892-1:2019**, metallic materials in tension: E, Rp0.2, ReH, ReL,
  Fm, Rm, Agt, Ag, At, A.
- **ISO 527-1:2019**, plastics in tension: Et, the stress and strain at
  the maximum and at break.
- **ISO 604:2002**, plastics in compression; **ISO 844:2021**, rigid
  foams in compression (see [Compression tests](#compression-tests)).
- **ISO 178:2019**, plastics in three-point bending; **ISO 14125:1998**,
  fibre composites in three-point (method A) or four-point (method B)
  bending (see [Bending tests](#bending-tests)).

**A profile file...** loads a procedure you wrote yourself in MatterSense's
profile format ([docs/specs/profile-v1.md](../specs/profile-v1.md)).
Results from it are labelled as coming from a user profile.

### 2. Data

Press **Open data...** (or **File > Open data**, Ctrl+O) and choose the
file. MatterSense finds the force column and the extension, deformation or
deflection column by their names (force, load, Kraft; extensometer first,
then extension, deflection, deformation, Verformung, Durchbiegung,
Déformation and others, then a crosshead or position column), and their
units from the file, and says under the fields how it decided each. If it
cannot tell, for example when a file states no units, the status bar asks you to
choose: pick the column or unit from the list.

The extension may be a length (mm, m, in) or a strain (%, mm/mm). A
strain needs no gauge length.

**Time column** is the machine's own clock (Time, Zeit, Laufzeit,
Temps, Tempo and others), in s, ms or min. It is optional and nothing
waits on it: when the file names one column as time and states a unit
MatterSense reads, it is chosen for you; otherwise it stays **None** and the
notes say why. A record keeps it beside every channel, so frames from a
separate camera can later be matched to the force by time (SurView does
this). Choose **None** to leave it out.

![A file opened: the columns and units are found, the status bar asks for the specimen's width and thickness](images/opened.png)

### 3. Specimen

Choose the shape and enter the measured dimensions in millimetres:
rectangular (width and thickness), round (diameter), tube (outer and
inner diameter), or the cross-section S0 directly if that is all you
have. S0 is shown as soon as it can be computed. Then enter the
extensometer gauge length Le.

If the file states S0 (`So`) or Le in its header block, MatterSense fills
them in and says so; check them against your specimen.

The specimen id and material are optional; they appear in the report and
the record.

As soon as nothing is missing, MatterSense analyses the test. Change
anything on the left and the results follow at once.

![Analysed: the curve with the elastic line and each result, the conformity statement and the results](images/analysed.png)

## Bending tests

Choose ISO 178 or ISO 14125. The specimen is a rectangular beam, so the
window asks for its **width** and **thickness**, then the **support span
L**. For four-point bending (ISO 14125 method B) it also asks for the
**loading span** (between the two loading points) and **where the
deflection was measured**:

- **Loading points (crosshead)**: the machine's crosshead travel, which
  is what most machines record. The crosshead moves the loading points,
  not the middle of the beam, and the strain is worked out for that.
- **Mid-span (deflectometer)**: a deflection gauge under the middle of
  the beam.

The two give strains about 15 % apart, so MatterSense asks rather than
assumes. In three-point bending they are the same place and it does not
ask.

![Four-point bending: the status bar asks where the deflection was measured](images/bend-where.png)

If the file's header states the width, thickness and span (ZwickRoell
testXpert writes Probenbreite, Probendicke and Stützweite), they are
filled in and the notes say so; check them against your specimen.

ISO 178's stress at conventional deflection, sigma_fC, is taken at a
deflection of 1.5 times the thickness, as the standard defines it, which
is 3.5 % strain only when the span is 16 times the thickness. The
procedures also check the fixture: ISO 178 that the span is 15 to 17
times the thickness, ISO 14125 method B that the loading span is a third
of the span. A check not met is shown with the results and is a reason
they are not to the standard.

![A real four-point bending test analysed](images/bend-analysed.png)

## Compression tests

Choose ISO 604 (plastics) or ISO 844 (rigid cellular plastics). Enter
the cross-section as for tension, then **L0, the length the deformation
is measured over**: the specimen's height between the platens when the
column is the platens' travel, or the extensometer's gauge length.

Machines often record compression as negative force and travel. MatterSense
takes the test's own direction as positive and says so in the notes; the
file and the record keep its signs.

ISO 844 counts deformation from where the steepest straight part of the
curve meets zero force (the toe of a foam curve is left out), and gives
the compressive strength sigma_m only when the curve has a maximum before
10 % deformation; otherwise it says so, and sigma_10, the stress at 10 %,
is the figure to report. ISO 604 gives the compressive yield stress (the
first maximum the stress then falls below) and the compressive strength
(the largest stress).

## Machine compliance

In compression and bending, the crosshead travel includes the machine's
own deflection. **Machine compliance...** under the data takes a table
of force against that deflection, measured without a specimen (a CSV
with a force column and a displacement column, units stated), and
subtracts it from the travel before strain is worked out. The table must
cover the largest force of the test; MatterSense never extrapolates it and
says so if it does not. **None** removes it. A record keeps the table
with the test.

## Reading the results

**The box beside the results comes first.** It says whether the results are *to the
standard* or only *aligned with* it, and why. In 0.3 every result is
aligned, never to the standard, because:

- the profiles' parameters (fit windows, offsets, rounding) were entered
  from public sources and are marked unconfirmed until checked against
  the purchased text of the standard;
- no calibration certificate for the force or extension measurement can
  be recorded yet (that arrives with calibration, release 0.6).

The results follow the standard's method; the label says what has not
been verified, so nobody mistakes them for certified values.

**The table** gives each result rounded as the procedure states, with its
unit. A result that could not be found says why, for example *"no yield
point: no sustained fall in stress before the maximum"*, or that the
extensometer stopped before fracture. MatterSense never fills a gap with a
guess.

**The chart** shows stress against strain, the elastic line the modulus
was fitted to, and each strength where it was found on the curve.

**Flags** below the box are things to look at even when everything was
determined, such as a peak that was not treated as a yield point and why.

## A second opinion: reported values beside MatterSense's

Has someone already worked the test out: a paper, a laboratory, the
machine's own software? Type their value in the **Reported** column, such as
`205` or `205 GPa`. A number alone is in the unit shown in the row.

![BAM's steel strip with reported values beside MatterSense's](images/second-opinion.png)

**Reported is** then says how it compares: "the same" when the two could be
one value rounded differently, otherwise how much higher or lower. Under
**How, or why not** stands what would explain a difference:

- a unit written wrongly, such as GPa for MPa, or ksi for MPa;
- another result under the wrong name, such as the lower yield strength
  given as the upper;
- another cross-section or gauge length, when two or more values are off by
  the same factor, with the size that would do it;
- strain counted from another zero point;
- the stiffness fitted to another part of the curve, and which part.

Several may fit, and each is what *would* give that value, not proof of what
was done. When none does, MatterSense says so. For stiffness it also gives the
range the usual parts of the curve lead to.

**Reported by** takes the source, such as a paper's DOI. When the machine's
software wrote its own results in the file, **Compare with the file's own**
fills the column. The values and their source go in the report and the
record; they never change a result.

## The chart: regions, labels, notes, the modulus window

The chart shades the stretches of the curve the analysis identified, each
named in the legend: the **modulus fit** (exactly the samples the modulus
was fitted to), the **toe** a foam's zero point leaves out, **uniform
elongation** and **necking** in tension (split at Rm, ending at
fracture), and what came **after the break** in compression and bending.
Each strength is labelled where it was found, as reported ("Rp0.2 = 300
MPa"). Nothing is drawn that the analysis did not determine. The mouse
wheel zooms and dragging pans.

**The modulus window.** Its two edges are the dashed lines with a grip at
the top. Drag either one, or type the window over the chart (From,
To, in % strain as plotted), and the modulus is fitted again at once.
The results then say that the window was yours and which it was, and the
record keeps it. **Use the procedure's window** goes back.

**Notes on the curve** (the tab beside Results): **Add note** puts a note
at one strain, drawn on the curve with its text; **Add span** marks a
stretch of strain with a bracket and text. Type the strains and the text
in the table. Notes are drawn on the chart, in exported figures and in
the report, and kept in the record; they never change a result.

![A tensile curve with its regions, labels, a note and a span](images/annotated.png)

## The report

**File > Export chart...** writes the chart as it is on screen, with its
regions, labels and notes: **SVG** or **PDF** as vector figures (text
stays text, for a drawing program or a journal), or **PNG**, 2400 pixels
wide.

**File > Export report** (Ctrl+E) writes a PDF, or an HTML page if you
name the file `.html`. The chart in either is the same vector figure. The report holds the conformity statement and its
reasons, the specimen, the chart, every result or the reason it is
missing, any flags, and the provenance: the data file's name and SHA-256,
the procedure's version and SHA-256, and the MatterSense version and build.
Anyone holding the same file can check that it is the one analysed.

**File > Methods text for a paper...** says how the test was analyzed, in
sentences to paste: the standard, the specimen, the part of the curve the
stiffness was fitted to, where strain is counted from, what could not be
determined, the data file's SHA-256, and how to cite MatterSense. It describes
your test as it was run, so a modulus window you moved is said to be yours.
Check it against your own text: it knows nothing of how the test itself
was done. From a script: `ms-analyze --methods`.

## Test records

**File > Save record** saves the test as a new folder (a *record*):

```
S355-07/
  manifest.msrec      every file below, with its SHA-256
  test.json           specimen, fixture, procedure, where each channel came from
  channels/           force and extension (or deformation, or deflection),
                      the file's value beside the SI value
  source/             your file, byte for byte, and any compliance table
  results/            results.json and results.csv
```

The format is open and described in
[docs/specs/test-record-v1.md](../specs/test-record-v1.md); any tool can
read it without MatterSense.

**File > Open record** opens a record by its `manifest.msrec`. MatterSense
analyses it again and tells you, above the fields:

- if a file in the record has changed or gone missing since it was saved;
- if a stored result differs from what a fresh analysis gives (for
  instance after the procedure was updated);
- if the folder holds files the manifest does not list, for example a
  script or a DIC analysis you put under `analyses/`. MatterSense never
  adopts them silently: **Add them to the record's manifest** records
  them with their hashes, and changes nothing else.

## DMTA tests

A DMTA (or DMA) test shakes a sample gently while it is heated, and shows how
stiff it is and how much it damps at each temperature.

1. Choose **File > Open DMTA test...**, or **DMTA** in the tree. Open the text
   or CSV export of your instrument. If it wrote one file for each temperature
   or frequency, choose them all at once.
2. If the file leaves out a unit, choose it in Properties. MatterSense does
   not guess.
3. Read the curves and the results.

![A DMTA test of an epoxy](images/dmta.png)

Above: the storage modulus E' (stiffness) and the loss modulus E''. Below: tan
delta, the damping. No procedure and no specimen are needed, because the
instrument has already worked out the moduli.

**The glass transition** is where the material goes from stiff to rubbery. It
is read four ways, because people use all four: where the stiffness falls
fastest (Tg), where that fall begins (Tonset), and the peaks of the loss
modulus and of tan delta. Say which one you quote, and at which frequency:
they can be more than ten degrees apart.

In **Properties**:

- **Frequency**: 1 Hz, or the nearest to it, unless you choose another.
- **Values at**: the temperature of the stiffness and damping reported, 23 °C
  unless you change it.
- **Transition from, to**: where to look, when a sample has several
  transitions or melts.

**Take from this test...** gives the card the stiffness, the damping, the glass
transition and the stiffness by temperature, so a simulation can follow the
material as it warms. The report, the chart and the CSV are in the File menu,
as for every test. The full rules: [docs/specs/dmta-v1.md](../specs/dmta-v1.md).

## The material card

A material card holds what a simulation needs to know about a material. In
MatterSense you can type it, take it from tests, or both. Choose **Material
card** in the tree, or its button in the toolbar; no test is needed.

![A card typed by hand](images/card-typed.png)

**Type what you know.** Choose the unit first or after; the number stays as
you typed it. Beside each value you can say where it came from: measured, a
datasheet, a handbook or a note. What you leave empty is left out of the
card. A value that cannot be, such as a Poisson's ratio of 0.6, is outlined
and said at the top, and the card is saved once it is put right.

**The line under the buttons** says what the card is ready for: "Ready for
strength and vibration. Heat needs conductivity." It never stops you from
saving.

**Curves.** The plastic curve is a row for each point: true stress in MPa and
true plastic strain, starting at strain 0. Type it, paste it from a
spreadsheet, or use **Read from a file...** (two columns, or a CalculiX
`*PLASTIC` block). Stiffness by temperature is typed the same way.

**Take from this test...** lists what the open test measured, next to what is
on the card now. Tick what you want. A value that is there already is left
alone unless you tick it. Open another test and take from it too: one card can
have its stiffness from a tensile test and its compressive strength from a
compression test.

![Choosing what to take from a test](images/card-take.png)

- **Tension** gives stiffness, yield (ReL, or Rp0.2 when there is no yield
  point), tensile strength, elongation and the plastic curve. The curve is
  true stress against true plastic strain, from yield to the maximum force,
  or to where the extensometer was taken off.
- **Compression** gives stiffness and compressive strength.
- **Bending** gives stiffness and bending strength. Put Poisson's ratio on the
  card first: the shear part of the bending is then taken out of the stiffness
  (ISO 178). For a fiber composite the stiffness belongs to that layup and
  direction, and the card says so.
- **DMTA** gives stiffness, damping, the glass transition and the stiffness by
  temperature.

**Density by weighing...** works out the density from two weighings, dry and
hanging in water.

**Save card...** writes these files beside each other:

| File | For |
|---|---|
| `<name>.FCMat` | FreeCAD and GridForge. In FreeCAD, copy it into your user material folder. |
| `<name>-material.inp` | CalculiX, PrePoMax and Abaqus: the whole material in mm, N and s. Written when the card has stiffness and Poisson's ratio. |
| `<name>-plastic.inp` | The plastic curve, for GridForge and CalculiX. |
| `<name>-yieldpoints.txt` | The plastic curve, for the Yield Points of FreeCAD's nonlinear material. |

**Open card...** opens any FreeCAD material card. What MatterSense has no field
for stays in the file when you save it. The full rules:
[docs/specs/material-card-v1.md](../specs/material-card-v1.md).

## Into other tools: spreadsheets, FreeCAD, CalculiX, VTK, PMD

Each export says inside itself where it came from and whether its values
are to the standard or only aligned with it. The record stays the record.
The full rules: [docs/specs/exports-v1.md](../specs/exports-v1.md).

**File > Export curve as CSV...** writes the analysed curve for a
spreadsheet or a script: one row per sample, with columns `strain` (as a
fraction), `stress_Pa` and `force_N` exactly as analysed, `strain_percent`
and `stress_MPa` ready to plot, and `t_source_s`, the machine's own time,
when the file had a time column. A few lines starting with `#` come first
and say where the curve came from and what was found; a spreadsheet shows
them as text above the table, and in Python
`pandas.read_csv(path, comment="#")` skips them. An empty cell is a value
that is not a number, never a zero.

**The CSV style is yours to choose, in File > Options.** MatterSense's own is
a point for decimals and a comma between columns. A spreadsheet set to
Swedish, German, French and many other languages expects a comma for
decimals and a semicolon between columns, and reads anything else into
one column: choose **Decimal mark: Comma (1,5)** there, and the columns
move to semicolons on their own (a comma cannot be both). A tab between
columns is offered too. The choice is kept for the next session, in
`~/.config/MatterSense/preferences.json` on Linux, and the status bar names
the style each time a curve is written. Records are not affected: their
files always keep a point and a comma, as their specification says, so
every program reads every record alike. If the preferences file cannot be
used (damaged, or from a newer MatterSense), the window says so and uses
MatterSense's own until you choose again.

**File > Export curve as VTK (.vtp)...** writes the analysed curve as a
`.vtp` file for VTK tools: GridForge reads it to compare a simulation
with the test, and PyVista reads it in a script
(`tools/recipes/pyvista_curve.py` shows how). Its arrays are SI and the
results travel with it. Every saved record also holds its curve as
`results/curve.vtp`. In ParaView, show it in a **Line Chart View** with X
array `strain_percent` and Y `stress_MPa`; the 3D view scales both axes
alike and squeezes the curve to a sliver.

**File > Export for Platform MaterialDigital (JSON-LD)...** writes the
tensile test as linked data in the PMD Core Ontology and Tensile Test
Ontology, for PMD's knowledge graphs.

## Reference curves from PlotTracer

**File > Add reference curve (PlotTracer)...** draws a curve from
elsewhere, for example a figure from a paper digitized with PlotTracer,
beside your test's own: choose PlotTracer's JSON export, then the curve
(each named with its graph when the file holds several),
which column is strain and which is stress, and their units (PlotTracer
does not record units; MatterSense proposes them where the column names say).
It is drawn dashed and named, appears in exported figures and the report,
is kept in the record with its file, and is never used by the analysis.

## Without a window: ms-analyze

The same analysis from the command line, for scripts:

```bash
ms-analyze --list-profiles
ms-analyze --profile iso-6892-1-2019 --area "120.6 mm2" --gauge-length "50 mm" export.csv
ms-analyze --profile iso-527-1-2019 --area "40 mm2" --json results.json export.csv
ms-analyze --profile iso-178-2019 --width "10 mm" --thickness "4 mm" --span "64 mm" export.csv
ms-analyze --profile iso-14125-1998-four-point --loading-span "15 mm" \
           --deflection-at loading-points --force-unit N --extension-unit mm zwick.csv
ms-analyze --profile iso-604-2002 --width "10 mm" --thickness "4 mm" \
           --gauge-length "10 mm" --compliance machine.csv export.csv
```

```bash
ms-analyze --profile iso-6892-1-2019 --area "120.6 mm2" --card steel.FCMat --freecad s355 export.csv
```

writes a material card. `--card` is optional: that card's values stay, and the
test adds the ones it does not have.

`--curve-csv <file>`, `--freecad <name>`, `--vtp <file>` and
`--pmd <file>` write the exports above; `--csv-decimal comma` with
`--csv-separator semicolon` (or `tab`) writes the curve CSV, and the
results.csv from `--csv`, in the European style. ms-analyze does not read the window's options, so a
script writes the same file on every machine; `--record <folder>` saves the test as a record.
`--reported "E=205 GPa"` compares a value someone reported (once for each
value), and `--reported-from` says whose they are.

A DMTA test needs no profile:

```bash
ms-analyze --dmta epoxy.txt --freecad epoxy
ms-analyze --dmta sweep-*.txt --frequency 10 --temperature 40
```

When something is missing, ms-analyze says what, in the window's words,
with the option that supplies it.

`ms-analyze --help` lists every option.

## What 0.5 does not do

- **Files only.** MatterSense analyzes what another program recorded; it does
  not run a machine yet.
- **Rubber and foam laws** are not on the card yet.
- **DMTA**: no master curves over frequency, no Excel files (save as CSV), and
  no saving as a record yet; the report and the CSV keep the results.
- **One test at a time.** Statistics over a series (mean, standard
  deviation, confidence interval, Weibull) are computed by the engine but
  not yet offered in the window.
- **Aligned, never to the standard**, as explained above.
- **No uncertainty** on the results yet; it arrives with calibration.
- **No large-deflection correction** for three-point bending (ISO 14125
  Annex B), and no specimen classes for ISO 14125.
- **ISO 844's fallback zero** for a curve without a straight part (the
  deformation at 250 Pa) is not implemented; such a curve is refused for
  want of a modulus.
