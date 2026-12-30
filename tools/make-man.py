#!/usr/bin/env python3
"""ts-analyse's man page, made from what ts-analyse --help says.

Usage: tools/make-man.py TS-ANALYSE [--check]

Writes packaging/man/ts-analyse.1, or with --check says whether it is what
would be written (the test man_pages_say_what_the_program_says).
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAN = ROOT / "packaging/man"
PAGE = MAN / "ts-analyse.1"


def roff(text):
    text = text.replace("\\", "\\e").replace("-", "\\-")
    return "\\&" + text if text[:1] in ".'" else text


def page(said, version):
    options, inside = [], False
    for line in said.splitlines():
        if line.startswith("Options:"):
            inside = True
        elif line.startswith("Arguments:"):
            break
        elif inside and line.startswith("  -"):
            options.append((re.split(r" {2,}", line.strip(), maxsplit=1) + [""])[:2])
        elif inside and line.strip():
            options[-1][1] = (options[-1][1] + " " + line.strip()).strip()
    out = ['.TH TS\\-ANALYSE 1 "" "TenSense %s" "User Commands"' % version, ".SH NAME",
           "ts\\-analyse \\- TenSense, the materials testing software, without a window", ".SH SYNOPSIS",
           ".B ts\\-analyse", ".RI [ options ]", ".I file", ".SH DESCRIPTION",
           "Reads the file a testing machine exported, analyses it by a named", "procedure, and prints the results.",
           ".SH OPTIONS"]
    for name, what in options:
        out += [".TP", ".B " + roff(name), roff(what)]
    out += [".SH EXIT STATUS", "0 when the analysis ran, 2 when an input is missing or not understood.",
            ".SH SEE ALSO", ".BR TenSense (1)"]
    return "\n".join(out) + "\n"


def main():
    said = subprocess.run([sys.argv[1], "--help"], capture_output=True, text=True, check=True).stdout
    version = re.search(r"^project\(TenSense VERSION ([0-9.]+)", (ROOT / "CMakeLists.txt").read_text(), re.M).group(1)
    made = page(said, version)
    if "--check" not in sys.argv:
        PAGE.write_text(made)
        return 0
    if PAGE.read_text() != made:
        print("packaging/man/ts-analyse.1 is not what ts-analyse --help says: run tools/make-man.py TS-ANALYSE")
        return 1
    if '"TenSense %s"' % version not in (MAN / "TenSense.1").read_text():
        print("packaging/man/TenSense.1 is not of version " + version)
        return 1
    print("the man pages say what ts-analyse --help says, version " + version)
    return 0


sys.exit(main())
