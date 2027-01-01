# MatterSense series, version 1

**Status: DRAFT, 2027-01-01, for David's approval. Nothing is built from it
yet.** The questions to settle are in section 8.

Several tests of one thing, worked out the same way: a table with one row per
specimen, the mean and spread, what was reported beside it, and everything a
reader needs to do it again. results-v1, section 4, promised it; it is the
"whole dataset at once" of release 0.6.

## 1. Principles

1. **A series points at tests, it does not copy them.** Each specimen is a test
   record (test-record-v1) with its own results. The series says which, with
   their SHA-256, so a changed one is noticed.
2. **One procedure for all.** Every record in a series is analyzed by the same
   profile, the same version. Without that, a mean means nothing.
3. **Nothing is dropped without a word.** A specimen that stands out is flagged
   and stays in. Only a person leaves one out, with a reason, and it is still
   shown in the table, outside the mean.
4. **A missing result is missing.** The mean says how many values it is made
   of, and which specimens gave none.

## 2. What the user does

1. **Series > New from files**: choose all the machine's files at once.
2. Set the first one up as now: procedure, columns, units, specimen. The same
   columns and units are used for the others. A file they do not fit is
   listed with the reason, and the rest go on.
3. Fill in a table with one row per file: specimen id, its dimensions, and the
   reported values if there are any. It can be pasted from a spreadsheet, or
   read from a CSV file (section 3). What the files state is filled in.
4. See every curve in one chart, the table, and the statistics. Choosing a row
   shows that test as today.
5. Save: one folder with the series file and a record for each test.

From a script: `ms-analyze --series specimens.csv --profile <id> --out <folder>`.

## 3. The specimen table

A CSV file, one row per specimen. Only `file` is required. Lengths are in mm
and areas in mm2 unless the column says otherwise, as in `width [in]`.

```
file,id,width,thickness,area,gauge_length,reported E,reported Rm
Zx1.csv,Zx1,,,120.636,50,194,514
Zx2.csv,Zx2,,,120.444,50,199,504
```

`reported <id>` is a reported value as in results-v1, section 8, in the unit
the procedure reports in, or with its own unit in the cell.

## 4. The folder

```
s355/
  series.msseries        the series file, JSON
  specimens.csv          section 3, as used
  records/Zx1/ ...       one test record each, unchanged from test-record-v1
  results/series.csv     section 6
  README.txt             what this folder is and how to run it again
```

This folder is also the package for a data archive: raw files, settings,
results and how to repeat them, readable without MatterSense.

## 5. `series.msseries`

The numbers are MatterSense's for BAM's ten S355 strips
(tests/fixtures/bam-s355), shortened to two members.

```json
{
  "format": "mattersense-series",
  "version": "1.0",
  "created": "2027-01-01T10:00:00Z",
  "application": { "name": "MatterSense", "version": "0.6.0", "build": "<git sha>" },
  "title": "S355 steel sheet",
  "profile": { "id": "iso-6892-1-2019", "profile_version": "0.1.0", "sha256": "..." },
  "reported_from": "BAM, doi:10.5281/zenodo.6778336",
  "members": [
    { "record": "records/Zx1", "manifest_sha256": "...", "specimen": "Zx1", "included": true },
    { "record": "records/Zd3", "manifest_sha256": "...", "specimen": "Zd3", "included": true }
  ],
  "statistics": [
    { "result": "E", "unit": "Pa", "n": 10, "missing": [],
      "mean": 198.87e9, "sd": 15.59e9, "median": 200.50e9,
      "confidence": 0.95, "ci": [187.72e9, 210.02e9],
      "reported": { "n": 10, "mean": 202.5e9, "sd": 7.23e9 },
      "flagged": [ { "specimen": "Zd3", "test": "grubbs", "g": 2.58, "critical": 2.29 } ] }
  ]
}
```

- `included: false` takes a `reason`, which is required.
- `manifest_sha256` covers the whole record, results included, since the
  manifest lists every file with its own.
- `statistics` are derived. Opening a series works them out again and says if
  they differ, as a record does today.
- Mean, sample standard deviation, median and the confidence interval of the
  mean (ISO 2602, Student's t) are what `ms_analysis` has now.
- `weibull` (`shape`, `scale`) only for strengths.

## 6. `results/series.csv`

One row per specimen and, below an empty row, one per statistic. For each
result three columns: value, reported value, difference in %. In the CSV style
of File > Options.

## 7. What stands out, and why: the example

Strip Zd3 has E = 158.7 GPa where the other nine lie between 194 and 214.
Grubbs' test flags it: 2.58 against a limit of 2.29 for ten values at 5 %. BAM
reports 195 GPa. The comparison of release 0.6 then says what explains it: a
line over the first 0.05 % of strain gives 194.7 GPa. The recording starts
with a kink, and the procedure's window runs across it.

So the series shows the strip that stands out, the comparison says why, and
the person decides. The mean is 198.9 GPa with it and 203.3 without.

## 8. To settle

1. **The name of the file**, `series.msseries`. Proposed to match
   `manifest.msrec`.
2. **Records always, or only on saving?** Proposed: a series is worked out in
   memory and written as records when saved, so trying something leaves nothing
   behind.
3. **What flags a value.** Proposed: Grubbs' test at 5 %, for three values or
   more, one value at a time. It is new in `ms_analysis`, and the standard it is
   to be named after has not been checked.
4. **When to give Weibull's parameters.** Proposed: from ten specimens, since
   few values give an unreliable shape.
5. **A mean over records of different procedures**: refused, as proposed in
   section 1, or allowed with a warning?
6. **DMTA** (one file is already many temperatures): proposed for later, not in
   version 1.

## 9. Done when

- BAM's ten strips go through as one series, with the statistics above checked
  by a calculation that is not MatterSense's.
- TU Braunschweig's 25 bending specimens, with the results testXpert printed
  for each, go through from their raw files and one specimen table, and every
  difference is explained or reported.
- The folder is run again on another computer and gives the same numbers.
