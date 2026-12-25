#!/usr/bin/env python3
# Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT
"""Rebuild CXVolkolak's interface catalogs, as Detect It Easy's.

Runs xxwidgets' tools/translations.py for CXVolkolak: collects the strings of
src/ (TR, TRF, N_) and of xxwidgets into translations/cxvolkolak.pot, then
updates translations/cxvolkolak_<code>.po. Existing translations are kept; a
missing one is taken from the XTranslation dictionaries
(https://github.com/horsicq/XTranslation) when one matches.

    python3 translations/update_translations.py --dicts PATH/TO/XTranslation/dicts
    python3 translations/update_translations.py --check
"""
import argparse
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--dicts", help="XTranslation's dicts folder (dict_<code>.po)")
    parser.add_argument("--widgets", help="xxwidgets source tree (default: dep/xxwidgets, else ../_mylibs/xxwidgets)")
    parser.add_argument("--check", action="store_true", help="only compare the catalogs with the sources")
    args = parser.parse_args()
    places = [args.widgets] if args.widgets else [os.path.join(ROOT, "dep", "xxwidgets"), os.path.join(ROOT, "..", "_mylibs", "xxwidgets")]
    tools = [os.path.join(place, "tools", "translations.py") for place in places]
    tool = next((path for path in tools if os.path.isfile(path)), None)
    if not tool:
        parser.error("no xxwidgets source tree; pass --widgets")
    command = [sys.executable, tool, "check" if args.check else "update", "--name", "cxvolkolak", "--project", "CXVolkolak",
               "--prefix", "cxvolkolak_", "--catalogs", os.path.join(ROOT, "translations"), "--source", os.path.join(ROOT, "src")]
    for keyword in ("TR", "TRF", "N_"):
        command += ["--keyword", keyword]
    if args.dicts:
        command += ["--dicts", args.dicts]
    return subprocess.call(command)


if __name__ == "__main__":
    sys.exit(main())
