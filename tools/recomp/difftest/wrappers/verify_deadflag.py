#!/usr/bin/env python3
"""verify_deadflag.py — dead-flag comparator evidence driver (lane
glm2-deadflag-comparator-rule, wave-44 bench #29).

Runs tools/recomp/difftest/run.py UNMODIFIED with the exact round recipe,
with compare.prefix_check wrapped to select the "verified" dead-flag
policy (docs/fleet/DEADFLAG_COMPARATOR.md). The fork-based worker pool
inherits the patch. Every witness the verified policy accepts is appended
to <workdir>/witness_data.jsonl: the exact dead_flag_data() datum (flag
image offsets/bits, interval indices, constant images) plus the oracle
trace's first pc and prefix length, so each upgraded seed's live-state
evidence is frozen as data.

Usage:
  build/venv/bin/python \
      build/glm2-deadflag-comparator-rule/verify_deadflag.py \
      <run.py argv after --workdir, with --workdir REQUIRED>

run.py itself is untouched (flag-policy lane owns it); the policy is a
runtime argument its comparator already accepts.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
sys.path.insert(0, str(ROOT / "tools/recomp"))

import compare  # noqa: E402

_orig = compare.prefix_check
_witness_path: Path | None = None


def _verified(er, lr, ops, mnem=lambda pc: "", **kw):
    oc, why, tri = _orig(er, lr, ops, mnem, deadflag="verified", **kw)
    if isinstance(tri, dict) and tri.get("deadflag"):
        rec = {"trace_pc0": (er.trace[0][0] if er.trace else None),
               "outcome": oc, "why": why, "deadflag": tri["deadflag"]}
        with open(_witness_path, "a", encoding="utf-8") as fh:
            fh.write(json.dumps(rec) + "\n")
    return oc, why, tri


def main(argv: list[str]) -> int:
    global _witness_path
    if "--workdir" not in argv:
        raise SystemExit("verify_deadflag.py: --workdir is required")
    wd = Path(argv[argv.index("--workdir") + 1])
    if not wd.is_absolute():
        wd = ROOT / wd
    _witness_path = wd / "witness_data.jsonl"
    compare.prefix_check = _verified
    import run  # noqa: E402  (after the patch; fork inherits it)
    return run.main(argv)


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
