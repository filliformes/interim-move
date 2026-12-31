#!/usr/bin/env python3
"""The chain_params served by the adapter against module.json, plus the pages
and help.  Usage: python -I tests/check_ui.py <dump_dir>"""
import json
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
dump = Path(sys.argv[1])
module = json.loads((root / "src/module.json").read_text(encoding="utf-8"))
chain = json.loads((dump / "chain_params.json").read_text(encoding="utf-8"))
caps = module["capabilities"]
hier = caps["ui_hierarchy"]
errors = []

if chain != caps["chain_params"]:
    errors.append("chain_params differ from module.json")
if (root / "module.json").read_bytes() != (root / "src/module.json").read_bytes():
    errors.append("the two module.json differ")
keys = [p["key"] for p in chain]
if len(keys) != len(set(keys)):
    errors.append("duplicate keys")
for name, level in hier["levels"].items():
    used = level["knobs"] + [p for p in level["params"] if isinstance(p, str)]
    errors += ["%s: unknown key %s" % (name, k) for k in used if k not in keys]
    errors += ["%s: unknown level %s" % (name, p["level"]) for p in level["params"]
               if isinstance(p, dict) and p["level"] not in hier["levels"]]
    if len(level["knobs"]) > 8:
        errors.append("%s: more than 8 knobs" % name)
errors += ["short_name > 5: " + p["key"] for p in chain if len(p["short_name"]) > 5]
help_json = json.loads((root / "src/help.json").read_text(encoding="utf-8"))
errors += ["help line > 20: " + line for c in help_json["children"]
           for line in c["lines"] if len(line) > 20]
text = json.dumps([module, help_json]).lower()
errors += ["brand name in module.json or help.json" for w in ("fairfield", "placeholder") if w in text]
if subprocess.run([sys.executable, "-I", str(root / "scripts/gen_ui.py"), "--check"]).returncode:
    errors.append("generated files are stale")

# Schwung 1.12 conventions (docs/MODULES.md, /move-review)
if not 3 <= len(module["abbrev"]) <= 6:
    errors.append("abbrev is not 3 to 6 characters")
if module.get("min_host_version") is None or module["api_version"] != 2 or module["component_type"] != "audio_fx" \
        or caps["component_type"] != "audio_fx" or caps.get("audio_in") is not True or module["dsp"] != module["id"] + ".so":
    errors.append("module.json: a required field is missing or wrong")
triggers = [p["key"] for p in chain if p.get("access") == "write"]
if triggers != ["randomize"]:
    errors.append("randomize must be the only button: %s" % triggers)
for p in chain:
    if p["type"] != "enum" and "unit" not in p:
        errors.append("no unit, the host would show a bare number: " + p["key"])
    if any(len(o) > 5 for o in p.get("short_options", p.get("options", []))) or \
            len(p.get("short_options", p.get("options", []))) != len(p.get("options", [])):
        errors.append("options too long for the enum square: " + p["key"])
errors += ["help is not ASCII: " + line for c in help_json["children"] for line in c["lines"] if not line.isascii()]

for e in errors:
    print("FAIL", e)
print("check_ui: %d params, %d levels, %d errors" % (len(chain), len(hier["levels"]), len(errors)))
sys.exit(1 if errors else 0)
