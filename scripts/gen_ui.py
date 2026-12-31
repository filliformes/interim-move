#!/usr/bin/env python3
"""Writes module.json, src/module.json and src/dsp/ui_tables.h from the
parameter table (IN_PARAMS) in src/engine/interim.h.

    python -I scripts/gen_ui.py          (write)
    python -I scripts/gen_ui.py --check  (fail if stale)

Do not edit the generated files by hand.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = "0.3.0"
MIN_HOST = "1.12.0"   # same value in the Schwung catalog
DESCRIPTION = "Bucket-brigade reverb: a circuit model of three analog delay lines feeding each other"

# (level key, page name, keys): 8 knobs each, the first page is root
PAGES = [
    ("root", "Interim", "size ratio decay tone mix flip drive volume"),
    ("play", "Play", "depth type hicut channels bypass trails limit randomize"),
    ("trims", "Trims", "matrix noise filter mod_trim bias"),
]
SHORT = dict(limit="LIMIT", size="SIZE", ratio="RATIO", decay="DECAY", tone="TONE", mix="MIX", depth="DEPTH",
             type="TYPE", hicut="HICUT", volume="VOL", drive="DRIVE", flip="FLIP",
             channels="CHAN", bypass="BYP", trails="TRAIL", matrix="MATRX", noise="NOISE",
             filter="FILT", mod_trim="MTRIM", bias="BIAS")
# the host formats held knobs and menus from these; without a unit 0.45 shows as "0.45"
UNITS = dict(volume="dB", drive="dB", limit="dB", filter="Hz", noise="x", mod_trim="x",
             **{k: "%" for k in "size ratio decay tone mix flip bias".split()})
# at most 5 characters, for the enum square on the knob page; the full names show everywhere else
SHORT_OPTIONS = dict(depth=["NONE", "SLGT", "MORE"], type=["RAND", "BOTH", "CYCL"],
                     channels=["MONO", "ST"], matrix=["HSHLD", "OTHR"])
SWITCHES = ("bypass", "trails")
# a button, not a value: two options and access "write" make every Schwung screen fire it on a turn or a push
BUTTON = dict(id="BUTTON", key="randomize", json=dict(
    key="randomize", name="Randomize", short_name="RAND", type="enum", options=["-", "Go!"], default="-", access="write"))


def number(text):
    v = float(text.strip().rstrip("fF"))
    return int(v) if v == int(v) else v


def read_params():
    src = (ROOT / "src/engine/interim.h").read_text(encoding="utf-8")
    m = re.search(r"#define IN_PARAMS\(X\)(.*?[^\\])\n", src, flags=re.S)
    if not m:
        sys.exit("gen_ui: IN_PARAMS not found")
    body = m.group(1)
    row = re.compile(r'X\(\s*(\w+)\s*,\s*"(\w+)"\s*,\s*"([^"\\]*)"\s*,([^,]+),([^,]+),([^,]+),([^,]+),'
                     r'\s*("[^"\\]*"|0)\s*\)')
    rows = row.findall(body)
    if not rows or len(rows) != len(re.findall(r"X\(", body)):
        sys.exit("gen_ui: cannot read every IN_PARAMS row")
    out = []
    for ident, key, label, lo, hi, de, step, names in rows:
        out.append(dict(id=ident, key=key, label=label, min=number(lo), max=number(hi),
                        default=number(de), step=number(step),
                        options=None if names == "0" else names[1:-1].split("|")))
    return out


def chain_entry(p):
    if p is BUTTON:
        return p["json"]
    j = dict(key=p["key"], name=p["label"], short_name=SHORT[p["key"]])
    if p["options"]:
        j.update(type="enum", options=p["options"], default=p["options"][int(p["default"])])
        if p["key"] in SHORT_OPTIONS:
            assert len(SHORT_OPTIONS[p["key"]]) == len(p["options"]), p["key"]
            j["short_options"] = SHORT_OPTIONS[p["key"]]
        if p["key"] in SWITCHES:
            j["viz"] = {"kind": "switch"}
        return j
    j.update(type="int" if p["step"] >= 1 else "float", min=p["min"], max=p["max"],
             step=p["step"], default=p["default"])
    if p["key"] in UNITS:
        j["unit"] = UNITS[p["key"]]
    return j


def hierarchy():
    levels = {}
    for key, name, keys in PAGES:
        levels[key] = {"name": name, "knobs": keys.split(), "params": keys.split()}
    levels["root"]["params"] = levels["root"]["params"] + [
        {"level": k, "label": n} for k, n, _ in PAGES[1:]]
    return {"modes": None, "levels": levels}


def compact(obj):
    return json.dumps(obj, separators=(",", ":"))


def build():
    params = read_params() + [BUTTON]
    by_key = {p["key"]: p for p in params}
    paged = [k for _, _, keys in PAGES for k in keys.split()]
    if sorted(paged) != sorted(by_key):
        sys.exit("gen_ui: pages and IN_PARAMS differ: %s" % sorted(set(paged) ^ set(by_key)))
    chain = [chain_entry(p) for p in params]

    module = {
        "id": "interim", "name": "Interim", "abbrev": "INTRIM", "version": VERSION,
        "description": DESCRIPTION, "author": "Filliformes", "license": "MIT",
        "dsp": "interim.so", "api_version": 2, "min_host_version": MIN_HOST,
        "component_type": "audio_fx",
        "capabilities": {"chainable": True, "audio_in": True, "component_type": "audio_fx",
                         "ui_hierarchy": hierarchy(), "chain_params": chain},
    }
    text = json.dumps(module, indent=2) + "\n"

    h = ["/* GENERATED by scripts/gen_ui.py - do not edit. */",
         "#ifndef INTERIM_UI_TABLES_H", "#define INTERIM_UI_TABLES_H", "",
         "#define UI_PAGES %d" % len(PAGES),
         "#define UI_PARAM_COUNT %d" % (len(params) - 1),
         "#define IN_BUTTON IN_COUNT          /* the Randomize knob: no parameter behind it */", "",
         "static const char *const UI_PAGE_KEY[UI_PAGES] = {%s};" %
         ", ".join(json.dumps(k) for k, _, _ in PAGES),
         "static const char *const UI_PAGE_NAME[UI_PAGES] = {%s};" %
         ", ".join(json.dumps(n) for _, n, _ in PAGES), "",
         "/* knob 1..8 of each page; -1 = empty */",
         "static const int UI_KNOBS[UI_PAGES][8] = {"]
    for _, _, keys in PAGES:
        ids = ["IN_" + by_key[k]["id"] for k in keys.split()]
        h.append("    {%s}," % ", ".join(ids + ["-1"] * (8 - len(ids))))
    h += ["};", "", "static const char CHAIN_PARAMS[] =", '    "["']
    for i, c in enumerate(chain):
        h.append("    " + json.dumps(compact(c) + ("," if i < len(chain) - 1 else "")))
    h += ['    "]";', "", "#endif", ""]

    return {ROOT / "module.json": text, ROOT / "src/module.json": text,
            ROOT / "src/dsp/ui_tables.h": "\n".join(h)}


def main():
    check = "--check" in sys.argv[1:]
    stale = []
    for path, text in build().items():
        if check:
            if not path.exists() or path.read_text(encoding="utf-8") != text:
                stale.append(path.relative_to(ROOT).as_posix())
        else:
            path.write_text(text, encoding="utf-8", newline="\n")
            print("wrote", path.relative_to(ROOT).as_posix())
    if stale:
        sys.exit("gen_ui: stale, re-run scripts/gen_ui.py: " + ", ".join(stale))


if __name__ == "__main__":
    main()
