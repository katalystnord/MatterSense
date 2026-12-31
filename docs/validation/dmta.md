# DMTA: what it was checked against

2026-12-31, release 0.5.

**Glass transition.** Epoxy for wind turbine blades, measured by Mahdi
Tayyebati, Technical University of Denmark (doi:10.11583/DTU.34023324, CC BY).
The readme gives the peaks read from the raw data.

| Frequency | Loss modulus peak, theirs | MatterSense | tan delta peak, theirs | MatterSense |
|---|---|---|---|---|
| 1 Hz | 71.4 °C | 71.6 °C | 77.4 °C | 77.6 °C |
| 10 Hz | 74.1 °C | 74.1 °C | 82.6 °C | 82.4 °C |
| 50 Hz | 75.0 °C | 75.1 °C | 84.8 °C | 84.8 °C |
| 100 Hz | 76.6 °C | 76.8 °C | 87.4 °C | 87.5 °C |

The 1 Hz file is a fixture and is checked by every test run. Inflection and
onset are checked on a made curve whose answers are known (100 °C and 90 °C).
No published inflection or onset for a real file has been found to compare
with yet.

**Files read.** Exports of Mettler Toledo, TA Instruments (Q800, and a newer
one with rad/s), Anton Paar, and four whose maker is not stated:
`tests/fixtures/dmta/SOURCE.md`.

**The card in CalculiX.** A bar of that epoxy, 10 x 10 x 100 mm, pulled with
10 N, by the ccx in FreeCAD 1.1:

| Temperature | CalculiX | By hand, F L / (A E) |
|---|---|---|
| 20 °C | 0.003672420 mm | 0.003672420 mm |
| 85 °C | 0.3635042 mm | 0.3635042 mm |
