# Contributing to MatterSense

MatterSense reads what a testing machine recorded and works out material
properties from it by named standard procedures. You can help without writing
any code.

## The most useful things

- **A file from your machine that MatterSense does not read, or reads
  wrongly.** [Open an issue](https://github.com/katalystnord/MatterSense/issues/new),
  attach the file, and say what machine and software wrote it. An export with
  a few rows is often enough. Attach only what you may share: issues are
  public, and the file may become a test.
- **A number you do not agree with.** Give the data file, the procedure, the
  specimen's size, MatterSense's value and yours, and where yours comes from.
  The report (File > Export report) holds most of this.
- **A standard you own.** Most of the procedures' parameters were entered from
  public sources and are marked unconfirmed until someone checks them against
  the standard itself. Tell us the clause and the value; never send the text
  or a scan, which belongs to whoever publishes it.
- **Published test data** with raw curves, the authors' results and a license
  that allows its use.
- **Something on screen that was hard to understand.** That is a defect too.

## Changing the code

[README.md](README.md) says how to build it. Once per clone:

```bash
git config core.hooksPath tools/git-hooks
```

The hook builds and tests each commit that touches the code. `tools/run-tests.sh`
runs everything, on a display of its own, so no window opens on your desktop.

1. **Say what you plan in an issue first** if it is more than a small fix. The
   [roadmap](ROADMAP.md) shows what is already on its way.
2. **Write a failing test first**, named for the case it is about.
3. **Then the code**, and the whole suite.
4. **Show that the test can fail.** Break the code on purpose, see the test
   turn red, and note it in the test file, along with anything it did not
   catch.
5. **Open a pull request** against `main`. GitHub builds and tests it on Linux;
   Windows and macOS are built before a release.

What to keep to:

- `src/analysis` uses no Qt: plain functions over arrays, with Eigen.
- The record is never altered: raw values, times and the machine's file stay as
  they were, and every result says how it was found.
- A result that cannot be found is given with the reason, never as a guess.
- Changes to a file format start in its contract under [docs/specs](docs/specs/).
- Other programs are reached through files only, and MatterSense needs none of
  them.
- Test data needs a source, a license and a property checked by other means
  than MatterSense itself (see any `SOURCE.md` under `tests/fixtures`).
- American spelling, and no em-dashes or en-dashes: the hook refuses them.

MatterSense is written with the help of an AI, Claude, and its commits say so.
You may use such tools too. Say so in the commit, and send only what you have
read, understood and tested yourself.

## License

MatterSense is under the GNU LGPL, version 2.1 or later, and so is what you
contribute. You keep your copyright.
