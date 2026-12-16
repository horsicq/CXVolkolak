#!/usr/bin/env python3
# Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT
"""Rebuild CXVolkolak's interface catalogs, as Detect It Easy's.

Collects the translatable strings of CXVolkolak (TR, TRF, N_ in src/) and of
xxwidgets (XXW_TR, XXW_N_ in its sources) into translations/cxvolkolak.pot,
then writes translations/cxvolkolak_<code>.po for Detect It Easy's languages.
A translation already in a catalog is kept; a missing one is taken from the
XTranslation dictionaries (https://github.com/horsicq/XTranslation, the same
dictionaries Detect It Easy uses) when one matches; the rest stay empty, so
those strings show in English.

    python3 translations/update_translations.py --dicts PATH/TO/XTranslation/dicts
"""
import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# Detect It Easy's languages (DIE-engine translations/die_<code>.ts) and the
# XTranslation dictionary of each.
LANGUAGES = {
    "ar": "ar", "bn": "bn", "de": "de", "es": "es", "fa": "fa", "fr": "fr", "he": "he", "hy": "hy_am",
    "id": "id", "it": "it", "ja": "ja", "ko": "ko", "pl": "pl", "pt_BR": "pt-BR", "pt_PT": "pt-PT",
    "ru": "ru", "sq": "sq", "sv": "sv", "tr": "tr", "uk": "uk", "vi": "vi", "zh": "zh", "zh_TW": "zh-TW",
}
LITERAL = r'"(?:[^"\\\n]|\\.)*"'
LITERALS = r'(' + LITERAL + r'(?:\s*' + LITERAL + r')*)'
SOURCES = [
    ("src", (".c",), [r'\bTRF?\(\s*' + LITERALS, r'\bN_\(\s*' + LITERALS]),
    ("dep/xxwidgets/src", (".c", ".m"), [r'\bXXW_TR\([^,()]*(?:\([^()]*\))?[^,()]*,\s*' + LITERALS, r'\bXXW_N_\(\s*' + LITERALS,
                                          r'\bxxwidgets_app_gettext\([^,()]*,\s*' + LITERALS]),
]
FORMAT = re.compile(r'%(?:%|[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|L|q|j|z|t)?[diouxXeEfFgGaAcspn@])')


def unescape(literal):
    text = literal[1:-1]
    out, i = [], 0
    while i < len(text):
        c = text[i]
        if c != "\\":
            out.append(c)
            i += 1
            continue
        n = text[i + 1]
        if n in "uU":
            width = 4 if n == "u" else 8
            out.append(chr(int(text[i + 2:i + 2 + width], 16)))
            i += 2 + width
        elif n == "x":
            m = re.match(r'[0-9a-fA-F]+', text[i + 2:])
            out.append(chr(int(m.group(0), 16)))
            i += 2 + len(m.group(0))
        else:
            out.append({"n": "\n", "t": "\t", "r": "\r", '"': '"', "\\": "\\", "'": "'", "0": "\0"}.get(n, n))
            i += 2
    return "".join(out)


def joined(literals):
    return "".join(unescape(m) for m in re.findall(LITERAL, literals))


def extract():
    """The msgids in source order, with their first file:line."""
    seen = {}
    for folder, suffixes, patterns in SOURCES:
        base = os.path.join(ROOT, folder)
        for directory, _, files in sorted(os.walk(base)):
            for name in sorted(files):
                if not name.endswith(suffixes):
                    continue
                path = os.path.join(directory, name)
                text = open(path, encoding="utf-8").read()
                for pattern in patterns:
                    for match in re.finditer(pattern, text):
                        msgid = joined(match.group(1))
                        if msgid and msgid not in seen:
                            line = text.count("\n", 0, match.start()) + 1
                            seen[msgid] = "%s:%d" % (os.path.relpath(path, ROOT), line)
    return seen


def quote(text):
    text = text.replace("\\", "\\\\").replace('"', '\\"').replace("\t", "\\t").replace("\r", "\\r")
    if "\n" not in text[:-1]:
        return '"%s"' % text.replace("\n", "\\n")
    parts = text.split("\n")
    lines = ['""'] + ['"%s\\n"' % p for p in parts[:-1]]
    if parts[-1]:
        lines.append('"%s"' % parts[-1])
    return "\n".join(lines)


def parse_po(path):
    """{msgid: msgstr} and the header text of a PO file (no plurals needed)."""
    entries, header = {}, ""
    if not os.path.exists(path):
        return entries, header
    msgid = msgstr = None
    target = None
    fuzzy = False

    def flush():
        nonlocal header
        if msgid is None:
            return
        if msgid == "":
            header = msgstr
        elif not fuzzy:
            entries[msgid] = msgstr

    for raw in open(path, encoding="utf-8"):
        line = raw.strip()
        if line.startswith("#,") and "fuzzy" in line:
            fuzzy = True
        elif line.startswith("msgid "):
            flush()
            msgid, msgstr, target, fuzzy = unescape(line[6:]), "", "id", fuzzy
        elif line.startswith("msgstr "):
            msgstr, target = unescape(line[7:]), "str"
        elif line.startswith('"') and target:
            if target == "id":
                msgid += unescape(line)
            else:
                msgstr += unescape(line)
        elif not line:
            flush()
            msgid, target, fuzzy = None, None, False
    flush()
    return entries, header


def shape(text):
    return FORMAT.findall(text)


def trailer(text):
    for suffix in ("...", "\u2026", ":", "."):
        if text.endswith(suffix):
            return text[: -len(suffix)], suffix
    return text, ""


def lookup(dictionary, folded, msgid):
    """A dictionary translation of msgid: exact, else ignoring case and a
    trailing ':' '.' or '...' (put back on the translation)."""
    if dictionary.get(msgid):
        return dictionary[msgid]
    stem, suffix = trailer(msgid)
    found = dictionary.get(stem) or folded.get(stem.lower())
    if not found:
        return ""
    if suffix and not found.endswith(suffix):
        found = trailer(found)[0] + suffix
    if stem[:1].isupper() and found[:1].islower():
        found = found[:1].upper() + found[1:]
    return found


def header_for(code, plural):
    return ("Project-Id-Version: CXVolkolak\n"
            "Language: %s\n"
            "MIME-Version: 1.0\n"
            "Content-Type: text/plain; charset=UTF-8\n"
            "Content-Transfer-Encoding: 8bit\n"
            "Plural-Forms: %s\n" % (code, plural))


def write_catalog(path, header, messages, translations):
    with open(path, "w", encoding="utf-8", newline="\n") as out:
        out.write("msgid \"\"\nmsgstr %s\n" % quote(header))
        for msgid, where in messages.items():
            out.write("\n#: %s\n" % where)
            if shape(msgid):
                out.write("#, c-format\n")
            out.write("msgid %s\nmsgstr %s\n" % (quote(msgid), quote(translations.get(msgid, ""))))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--dicts", help="XTranslation's dicts folder (dict_<code>.po)")
    args = parser.parse_args()
    messages = extract()
    folder = os.path.join(ROOT, "translations")
    write_catalog(os.path.join(folder, "cxvolkolak.pot"), header_for("", "nplurals=2; plural=(n != 1);"), messages, {})
    for code, dict_name in LANGUAGES.items():
        path = os.path.join(folder, "cxvolkolak_%s.po" % code)
        kept, old_header = parse_po(path)
        dictionary, dict_header = parse_po(os.path.join(args.dicts, "dict_%s.po" % dict_name)) if args.dicts else ({}, "")
        folded = {k.lower(): v for k, v in dictionary.items() if v}
        plural = re.search(r"Plural-Forms:\s*([^\n]*)", dict_header or old_header)
        translations, filled = {}, 0
        for msgid in messages:
            text = kept.get(msgid) or lookup(dictionary, folded, msgid)
            if text and shape(text) != shape(msgid):
                text = ""
            if text:
                translations[msgid] = text
                filled += 1
        write_catalog(path, header_for(code, plural.group(1) if plural else "nplurals=2; plural=(n != 1);"), messages, translations)
        print("%-6s %4d of %d translated" % (code, filled, len(messages)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
