#!/usr/bin/env python3
"""Checks that the generator and decoder are byte for byte what they were at the freeze (FROZEN.json)."""
import hashlib, json, os, sys
R = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
rec = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "FROZEN.json")))
bad = [f for f, h in rec["files"].items() if hashlib.sha256(open(os.path.join(R, f), "rb").read()).hexdigest() != h]
new = [f for f in os.listdir(os.path.join(R, "tools", "pwnes")) if f.endswith(".py") and "tools/pwnes/" + f not in rec["files"]]
print("frozen at %s: %d files, %d changed%s%s" % (rec["frozen_at"][:7], len(rec["files"]), len(bad),
      ": " + ", ".join(bad) if bad else "", "; new generator files: " + ", ".join(new) if new else ""))
sys.exit(1 if bad or new else 0)
