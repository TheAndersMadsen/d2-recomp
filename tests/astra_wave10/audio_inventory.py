#!/usr/bin/env python3
"""Reproduce audio import/GUID/call-site facts from the private PE/P-code export.

Emits facts only; raw bytes, disassembly and decompiled source are never written.
Indirect slots are candidates from local def-use chains, not whole-program
interface type inference. No binary is executed.
"""
from __future__ import annotations
import argparse
import json
from pathlib import Path
import sys
import tomllib
import uuid

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.recomp.pe import PEImage

IIDS = {
    "IDirectSound": "279afa83-4981-11ce-a521-0020af0be560",
    "IDirectSoundBuffer": "279afa85-4981-11ce-a521-0020af0be560",
    "IDirectSound3DBuffer": "279afa86-4981-11ce-a521-0020af0be560",
    "IDirectSound3DListener": "279afa84-4981-11ce-a521-0020af0be560",
    "IDirectSoundNotify": "b0210783-89cd-11d0-af08-00a0c925cd16",
    "IKsPropertySet": "31efac30-515c-11d0-a9aa-00aa0061be93",
}


def key(node: dict) -> tuple:
    return node.get("space"), node.get("offset"), node.get("size")


def definition(ops: list, before: int, node: dict) -> tuple | None:
    for i in range(before - 1, max(-1, before - 100), -1):
        if any(key(o) == key(node) for o in ops[i].get("out", [])):
            return i, ops[i]
    return None


def method_offset(ops: list, before: int, node: dict, depth: int = 0) -> int | None:
    if depth > 12:
        return None
    found = definition(ops, before, node)
    if not found:
        return None
    i, op = found
    inputs = op.get("inputs", [])
    if op["op"] == "COPY":
        return method_offset(ops, i, inputs[0], depth + 1)
    if op["op"] != "LOAD":
        return None
    address = definition(ops, i, inputs[-1])
    if address and address[1]["op"] == "INT_ADD":
        for n in address[1]["inputs"]:
            if n["space"] == "const" and n["offset"] <= 0x58:
                return n["offset"]
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--pe", type=Path, default=ROOT / "priv/game/1.14b/PC/Game.exe")
    ap.add_argument("--pcode", type=Path, default=ROOT / "build/ghidra/game114b_pcode.jsonl")
    args = ap.parse_args()
    pe = PEImage.from_file(str(args.pe))
    imports = {i.dll: i.thunks for i in pe.imports()
               if i.dll.lower() in ("dsound.dll", "winmm.dll", "binkw32.dll")}
    guid_facts = {}
    for name, guid in IIDS.items():
        value = uuid.UUID(guid).bytes_le
        addresses = []
        for section in pe.sections:
            raw = pe.data[section.rawptr:section.rawptr + section.rawsize]
            start = 0
            while (at := raw.find(value, start)) >= 0:
                addresses.append(f"0x{pe.image_base + section.vaddr + at:08x}")
                start = at + 1
        guid_facts[name] = addresses
    functions = []
    iid_refs = {name: [] for name in IIDS}
    iid_addresses = {int(a, 16): name for name, values in guid_facts.items() for a in values}
    with args.pcode.open() as stream:
        for line in stream:
            f = json.loads(line)
            entry = f.get("entry", 0)
            for op in f.get("ops", []):
                for node in op.get("inputs", []):
                    if node.get("space") == "const" and node.get("offset") in iid_addresses:
                        row = {"entry": f"0x{entry:08x}", "pc": f"0x{op['pc']:08x}"}
                        found = iid_refs[iid_addresses[node["offset"]]]
                        if row not in found:
                            found.append(row)
            if not (0x511BA0 <= entry < 0x514F00 or
                    0x415F00 <= entry < 0x417000 or
                    entry in (0x50DF40, 0x511950, 0x6BD3D0)):
                continue
            methods, imported = [], []
            ops = f.get("ops", [])
            for i, op in enumerate(ops):
                if op["op"] == "CALLIND":
                    offset = method_offset(ops, i, op["inputs"][0])
                    if offset is not None:
                        methods.append({"pc": f"0x{op['pc']:08x}",
                                        "vtable_offset_candidate": f"0x{offset:02x}"})
                elif op["op"] == "CALL":
                    target = op["inputs"][0].get("offset")
                    if target in (0x6B2684, 0x6B268A):
                        imported.append({"pc": f"0x{op['pc']:08x}",
                                         "target": f"0x{target:08x}"})
            if methods or imported:
                functions.append({"entry": f"0x{entry:08x}", "methods": methods,
                                  "dsound_import_calls": imported})
    names = list((ROOT / "metadata/names").glob("*"))
    named = []
    name_path = ROOT / "metadata/names/game114b_names.toml"
    if name_path.exists():
        catalog = tomllib.loads(name_path.read_text())
        for entry in catalog.get("name", []):
            if entry.get("address") in (0x511950, 0x5126e0, 0x5129f0):
                named.append({k: entry[k] for k in ("address", "name", "confidence", "aliases") if k in entry})
    print(json.dumps({"imports": imports, "interface_guid_addresses": guid_facts,
                      "interface_immediate_references": iid_refs, "selected_names": named,
                      "names_metadata_files": [str(p.relative_to(ROOT)) for p in names],
                      "functions": functions}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
