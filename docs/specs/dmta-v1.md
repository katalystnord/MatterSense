# DMTA tests, version 1

**Status: DRAFT, for David's review.**

What MatterSense reads from a DMTA (DMA) instrument's export, what it works
out, and what it puts on a material card.

## 1. The file

A text or CSV file with, for each sample, a column of temperature, one of
storage modulus, and one of loss modulus or tan delta. A frequency column is
used when there is one. Excel workbooks are not read: save the sheet as CSV.

| In the file | Read as |
|---|---|
| Columns named, in any order; other columns ignored | the sample's temperature, never the program's set point |
| Units in the name, in a row under it, or as the name itself (`[°C]`, `E'[MPa]`) | °C, K, °F; Pa to GPa, psi, dyn/cm2; Hz, rad/s |
| Several temperature columns side by side | one sample each, named by the row above |
| The header again further down | the next step of the same test |
| TA Instruments' `Sig1`, `Sig2` ... `StartOfData` | the columns' names |
| `G'`, `G''`, or "shear" in the name | a shear test |
| Several files opened together | one test: one file for each temperature or frequency |

**A unit the file does not give is asked for, never guessed.** Without a
loss modulus it is tan delta times the storage modulus. Rows with no loss or
a storage modulus of zero or less are left out and counted.

## 2. The curve

Points of one frequency (within 1 %), by rising temperature. The usual one is
the nearest to 1 Hz. A run that heats and cools is not one curve: the longest
stretch in one direction is kept, and that is said. So is the end of a
melted sample, from where it carries less than a ten-thousandth of its
greatest stiffness.

Values between the points come from a quadratic fitted over 4 °C to each side
(more where points are sparse), on the logarithm for the storage modulus.
Where temperatures are more than 2 °C apart, a value is read between its two
neighbors instead.

## 3. The glass transition

The four readings that ISO 6721-11:2012, clause 3, names (read in the
publisher's public preview):

| Result | Where |
|---|---|
| `Tg` | the inflection of the storage modulus: its steepest fall |
| `Tonset` | where the tangent before the fall meets the tangent at the inflection |
| `Tloss` | the peak of the loss modulus |
| `Ttan` | the peak of tan delta |

- A peak must stand a tenth above the curve on both sides.
- With a tan delta peak, the others are looked for in the 50 °C below it, so
  that they are of the same transition.
- The first tangent is a straight line fitted over the 15 °C before the slope
  begins to steepen.
- With more than one transition, choose between which temperatures to look.
- What is not there is said, with the reason.

The standard extrapolates `Tg` to a heating rate of zero from runs at several
rates. MatterSense reports the run it was given, and the report says so.

## 4. On the card

| Card | From |
|---|---|
| Stiffness | the storage modulus at the chosen temperature, 23 °C unless changed |
| Damping ratio | half of tan delta there: what a vibration at resonance sees |
| Glass transition | `Tg` |
| Stiffness by temperature | every 10 °C, and every 2 °C where it changes by more than a tenth |

A shear test gives the shear modulus, and with Poisson's ratio v on the card
the stiffness `E = 2 (1 + v) G'`. Every value's source names the frequency,
the temperature and the file.
