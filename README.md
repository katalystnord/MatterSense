# MatterSense

From testing to material card. Open software for materials testing, for any
universal testing machine, and for the card your simulation needs.

- **Make a material card.** Type what you know, in the unit you have it in;
  nothing is required, and each value can say where it came from. It opens in
  FreeCAD and GridForge, and as a CalculiX material in PrePoMax and Abaqus.
- **Take the values from a test.** Tension, compression and bending, by named
  ISO procedures, and DMTA: stiffness, yield, strength, the plastic curve,
  damping and stiffness by temperature go onto the card with the test and the
  method beside them.

**Status: release 0.5, material cards typed or from tests; tension, compression,
bending and DMTA from any machine's export, with exports for FreeCAD, CalculiX, spreadsheets (CSV),
VTK tools and Platform MaterialDigital.** Choose the procedure, open a CSV, follow the
next step at the bottom of the window, read the results with the curve, export a PDF or HTML
report, save the test as an open record. Procedures: ISO 6892-1 (metals)
and ISO 527-1 (plastics) in tension, ISO 604 (plastics) and ISO 844 (rigid
foams) in compression, ISO 178 (plastics, three-point) and ISO 14125
(fibre composites, three- and four-point) in bending. Validated against
NPL's TENSTAND dataset, BAM's S355 tests and, for bending, ZwickRoell
testXpert III's own evaluation of TU Braunschweig's four-point tests; the
glass transition against DTU's epoxy tests (see
[Validation](#validation)). The manual: [docs/manual/](docs/manual/).
What comes next: [ROADMAP.md](ROADMAP.md).

![MatterSense with a four-point bending test analysed](docs/manual/images/bend-analysed.png)

## What it is for

- **Any machine.** One driver layer for DIY rigs (Klipper first),
  open-protocol devices and retrofitted frames; or no machine at all, by
  analysing a file another machine wrote.
- **Named standards, honestly reported.** Results computed by the
  procedures of ISO 6892-1, ISO 527, ISO 604, ISO 844, ISO 178, ISO 14125
  and more, each labelled as either to the standard or only aligned with
  it, with calibration class and uncertainty.
- **A pristine record.** Raw counts and device timestamps kept, nothing
  resampled behind your back, provenance with every file.
- **Not tied to one program at either end.** Any machine's CSV comes in.
  The curve goes out as CSV, for any spreadsheet, script or simulation
  program that takes a table, and as `.vtp` for VTK tools (GridForge,
  PyVista). FreeCAD and CalculiX have exports in their own formats too;
  they are the first, not the only ones meant.

## Works alongside, never requires

MatterSense interoperates with [SurView](https://github.com/katalystnord/SurView)
(digital image correlation) and [OpenCorr](https://github.com/vincentjzy/OpenCorr)
through open, documented files, and with any other tool that reads or
writes them. None of them is needed to use MatterSense, and MatterSense is not
needed to use them.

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

## Building

Linux, Ubuntu 26.04 or later:

```bash
sudo apt install cmake ninja-build g++ qt6-base-dev qt6-base-dev-tools qt6-svg-dev \
    libvtk9-dev libvtk9-qt-dev libgl1-mesa-dev libeigen3-dev libyaml-cpp-dev xvfb
cmake -S . -B build-ninja -G Ninja
cmake --build build-ninja
tools/run-tests.sh
build-ninja/src/MatterSense          # the window
```

`tools/make-appimage.sh` and `tools/make-deb.sh` make the Linux packages;
Windows's and macOS's are made on GitHub (`.github/workflows/ports.yml`).

## Analysing a file

In the window: choose the **Procedure**, then do what the next step in
the status bar says; the Test tree marks what is done and what is missing.
The [manual](docs/manual/) walks through it.

From the command line:

```bash
ms-analyze --list-profiles
ms-analyze --profile iso-6892-1-2019 --area "120.6 mm2" --gauge-length "50 mm" export.csv
ms-analyze --profile iso-527-1-2019 --area "40 mm2" --json results.json export.csv
ms-analyze --profile iso-178-2019 --width "10 mm" --thickness "4 mm" --span "64 mm" export.csv
ms-analyze --profile iso-14125-1998-four-point --loading-span "15 mm" \
           --deflection-at loading-points zwick-export.csv
ms-analyze --profile iso-844-2021 --width "50 mm" --thickness "50 mm" --gauge-length "50 mm" \
           --compliance machine.csv foam.csv
```

Columns are found by name (force, load, Kraft; extensometer, then
extension, deflection, deformation, strain and their German and French
names, then crosshead or position) unless given with `--force` and
`--extension`; width, thickness and span are taken from a file header that
states them (ZwickRoell testXpert writes them); units come from the file's
units row or column names, or `--force-unit` and `--extension-unit`.
Comma, semicolon and tab files with a decimal point or comma are read as
they are. Every result says how it was made, or why it could not be.

**Every result is currently "aligned", not "to the standard".** The
profiles' parameters are entered from public sources and stay marked
unconfirmed until checked against the purchased standards, and calibration
certificates cannot be recorded yet. The results say so, with
each reason.

## Validation

- **NPL TENSTAND** (15 files with agreed values, NPL Report DEPC MPE 015):
  Rp0.2, ReH, ReL, Rm and A for all 15 files within the proof-of-confidence
  limits of EN 10002-1 Annex A.5; Rp0.1, Fm, At, Ag and Agt within
  MatterSense's own tighter bands. E falls inside the agreed range for 13 of
  15 files. The data is fetched when the tests run.
- **BAM S355** (10 specimens, raw exports and BAM's evaluated results):
  ReH within 0.7 MPa, Rm within 0.5 MPa and Fm within 0.1 % of BAM's
  values; E within 1 GPa for 9 of 10.

- **TU Braunschweig ISO 14125** (23 four-point bending specimens of hemp
  fibre laminate, raw testXpert III exports and testXpert's printed
  results): Ef, the stresses at both ends of the modulus window, R2,
  sigma_fM and eps_fM all within half a unit of the last digit testXpert
  printed, and the same number of samples in every modulus regression
  (161 comparisons, none failed). The data is fetched when the tests run.

Details: [docs/validation/phase-1.md](docs/validation/phase-1.md) (tension)
and [docs/validation/phase-3.md](docs/validation/phase-3.md) (compression
and bending, with what is not yet validated).

## Contributing

A file your machine wrote that MatterSense cannot read, or a number you do not
agree with, helps as much as code: [CONTRIBUTING.md](CONTRIBUTING.md).

## Built with

[Qt 6](https://www.qt.io/) (LGPL-3.0), [VTK](https://vtk.org/)
(BSD-3-Clause), [Eigen](https://eigen.tuxfamily.org/) (MPL-2.0).

## How to cite

If you use MatterSense in work you publish, please cite it with the version you
used. GitHub's *Cite this repository* button gives the reference, from
[CITATION.cff](CITATION.cff):

> Sandquist, D. (2027). *MatterSense* (version 0.5.0) [Computer software].
> Katalyst Nord AB. https://github.com/katalystnord/MatterSense

Please cite the standard you followed as well, and the authors of any data you
did not measure yourself.

## Data credits

- BAM S355 tensile tests: Schilling, M., Glaubitz, S., Matzak, K.,
  Rehmer, B., Skrotzki, B. (2022), [doi:10.5281/zenodo.6778336](https://doi.org/10.5281/zenodo.6778336),
  CC BY 4.0. Included unchanged in `tests/fixtures/bam-s355/`.
- NPL TENSTAND Premium Quality ASCII datafiles and agreed values: National
  Physical Laboratory, TENSTAND project (EU G6RD-CT-2000-00412), NPL Report
  DEPC MPE 015 (2005). The datafiles are fetched from npl.co.uk when the
  tests run, not included.
- TU Braunschweig four-point bending tests: Osten, A., Steinmetz, J.,
  Charif, S., Voelkerink, O. (2025), [doi:10.5281/zenodo.17611621](https://doi.org/10.5281/zenodo.17611621),
  CC BY 4.0. One export included unchanged in
  `tests/fixtures/braunschweig-14125/`; the rest fetched when the tests run.
- Aged PU foam compression tests: Pires da Silva, E. H. (2023),
  [doi:10.17632/2sp8fyvhfm.3](https://doi.org/10.17632/2sp8fyvhfm.3),
  CC BY 4.0. One test and its dimensions included unchanged in
  `tests/fixtures/puf-d1621/`.
- Instron exports, one per dialect, included unchanged in
  `tests/fixtures/instron/` (sources, licences and MIT notices in its
  `SOURCE.md`): UML Applied Solid Mechanics Lab (LGPL-2.1); Aryan Senthil,
  Javier Linero and henryflushman (MIT); Signorini, C., Nobili, A.,
  Sola, A., Messori, M. (2019), [doi:10.17632/kbg7dz3yhx.3](https://doi.org/10.17632/kbg7dz3yhx.3),
  CC BY 4.0; Hong, C. (2020), [doi:10.6084/m9.figshare.13345313.v1](https://doi.org/10.6084/m9.figshare.13345313.v1),
  CC BY 4.0.
- MTS exports (MTS 793 and TestSuite) included unchanged in
  `tests/fixtures/mts/` (sources, licences and MIT notices in its
  `SOURCE.md`): BAM's [LebeDigital](https://github.com/BAMresearch/LebeDigital)
  and evnchn's [ISDN2603-Tensile-Test](https://github.com/evnchn-HKUST-academics/ISDN2603-Tensile-Test)
  (MIT); Peloquin, J. (2023), [doi:10.17632/wj766p2w9t.1](https://doi.org/10.17632/wj766p2w9t.1);
  Ghandour, S., Christie, I., Öhman-Mägi, C., Persson, C. (2023),
  [doi:10.5281/zenodo.8380702](https://doi.org/10.5281/zenodo.8380702);
  Cathelineau, P. (2025), [doi:10.5281/zenodo.15343816](https://doi.org/10.5281/zenodo.15343816);
  all three CC BY 4.0.
- Shimadzu Trapezium exports included unchanged in
  `tests/fixtures/shimadzu/` (sources, licences and the MIT notice in its
  `SOURCE.md`): trtku's [sand-report](https://github.com/trtku/sand-report)
  (MIT); Irving, J., Eluri, H., Zhang, X., Gnanasambandam, R. (2026),
  [doi:10.5281/zenodo.21939238](https://doi.org/10.5281/zenodo.21939238),
  CC BY 4.0.

See [NOTICE](NOTICE).

## Licence

LGPL-2.1-or-later. See [LICENSE](LICENSE).
