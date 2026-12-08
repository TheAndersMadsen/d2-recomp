#!/usr/bin/env python3
"""Validate boot forecast facts; optional private evidence and owned PE checks.

Reads only. Does not execute the game, write exports, or import external modules.
The metadata is a research forecast, not a test of adapter correctness.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[2]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", type=Path)
    parser.add_argument("--evidence", action="store_true")
    args = parser.parse_args()
    facts = tomllib.loads((ROOT / "metadata/boot_forecast/steps.toml").read_text())
    steps = facts["step"]
    assert facts["meta"]["schema_version"] == 1
    assert len(steps) >= 20
    assert len({s["id"] for s in steps}) == len(steps)
    assert [s["order"] for s in steps] == list(range(len(steps)))
    evidence = {e["id"]: e for e in facts["evidence"]}
    roster = (ROOT / "docs/FLEET_WAVE10.md").read_text()
    catalogue = json.loads((ROOT / "metadata/win32-import-contracts.json").read_text())

    def identity(dll: str, symbol: str) -> str:
        return dll.lower().removesuffix(".dll") + "!" + symbol

    contracts = {identity(c["dll"], "#" + str(c["ordinal"]) if c.get("ordinal")
                          else c["symbol"]) for c in catalogue["contracts"]}
    for step in steps:
        for field in ("name", "requires", "exists_today", "predicted_blocker", "acceptance"):
            assert step[field], (step["id"], field)
        assert step["status"] in {"frame_path_passed", "unproven", "conditional"}
        assert step["anchors"] and step["evidence"]
        for owner in step["owners"]:
            assert "**" + owner + "**" in roster, owner
        for key in step["evidence"]:
            assert key in evidence, key
        for path in step["adapter_sources"]:
            assert (ROOT / path).is_file(), path
        for api in step["imports"]:
            dll, symbol = api.split("!", 1)
            assert identity(dll, symbol) in contracts, api
    for registry in facts["registry"]:
        assert registry["name"] and registry["subkey"] and registry["default"]
        assert registry["evidence"] in evidence
    assert [a["name"] for a in facts["archive"][:7]] == [
        "d2data.mpq", "d2sfx.mpq", "d2speech.mpq", "d2delta.mpq", "d2kfixup.mpq",
        "patch_d2.mpq", "d2exp.mpq"]
    assert len(facts["ini_option"]) == 57
    assert all("code" not in e and "listing" not in e for e in facts["evidence"])
    print(f"PASS schema: {len(steps)} steps, {len(facts['registry'])} registry values, "
          f"{len(facts['archive'])} archive entries, {len(facts['ini_option'])} INI rows")
    print("PASS owners, evidence links, adapter source paths and import catalogue identities")

    if args.image:
        sys.path.insert(0, str(ROOT / "tools/recomp"))
        from pe import PEImage
        raw = args.image.read_bytes()
        assert hashlib.sha256(raw).hexdigest() == facts["meta"]["image_sha256"]
        pe = PEImage(raw)
        base = 0x400000
        for n, row in enumerate(facts["ini_option"]):
            assert row["address"] == 0x706000 + n * 0x5C
            b = pe.read(row["address"] - base, 0x5C)
            for key, start in (("section", 0), ("key", 0x1B), ("switch", 0x36)):
                assert b[start:start + 0x1B].split(b"\0")[0].decode("ascii") == row[key]
            assert b[0x51] == row["type"]
            assert struct.unpack_from("<I", b, 0x54)[0] == row["offset"]
            assert struct.unpack_from("<I", b, 0x58)[0] == row["default"]
        for word in facts["word_fact"]:
            assert struct.unpack("<I", pe.read(word["address"] - base, 4))[0] == word["value"], word
        for string in facts["string_fact"]:
            n = len(string["value"].encode("ascii")) + 1
            assert pe.read(string["address"] - base, n).rstrip(b"\0").decode("ascii") == string["value"]
        print(f"PASS 1.14b image hash, 57 INI rows, {len(facts['word_fact'])} pointer/default facts, "
              f"{len(facts['string_fact'])} name facts")

    if args.evidence:
        for e in evidence.values():
            for artifact in e["artifacts"]:
                assert (ROOT / artifact).is_file(), artifact
        stdout = (ROOT / facts["meta"]["binding_snapshot"]).read_text()
        bound = {identity(dll, symbol) for dll, symbol in re.findall(
            r"^IMPORT ([^!\s]+)!([^\s]+) shim ", stdout, re.MULTILINE)}
        for s in steps:
            for api in s["imports"]:
                dll, symbol = api.split("!", 1)
                present = identity(dll, symbol) in bound
                assert present == (api not in s["unbound_at_snapshot"]), (s["id"], api)
        report = json.loads((ROOT / facts["meta"]["native_probe_report"]).read_text())
        run = report["runs"][0]
        assert report["tree_stable"]
        assert run["parsed"]["blocker"]["kind"] == "timeout"
        assert run["parsed"]["exit"] is None
        assert run["parsed"]["frame"] == facts["meta"]["native_frame_record"]
        assert int(run["parsed"]["stats"]["unresolved"]) == 0
        print(f"PASS private evidence exists; {len(bound)}/334 imports bound in frozen native probe")
        print("PASS native probe: stable inputs, timeout in loop, 239 presents, 800x600; "
              "this check does not prove menu interaction")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
