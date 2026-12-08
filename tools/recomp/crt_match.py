#!/usr/bin/env python3
"""Facts-only CRT inventory from a private PE and existing Ghidra exports.

No bytes, strings, disassembly, or decompiled bodies are emitted. FID library
comments are evidence, not a guarantee: conflicting names remain unresolved.
The main CRT range is a coverage boundary, never proof of a function name.
"""
from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[2]
IMAGE_SHA256 = "0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178"
CRT_START, CRT_END = 0x684A4A, 0x6B1420
RICH_PRODUCTS = {
    0: "unknown", 1: "Import", 4: "Linker/older objects",
    93: "Import/Windows Server 2003 DDK", 96: "Utc1310_CPP",
    109: "Utc1400_C", 110: "Utc1400_CPP", 120: "Linker800",
    122: "Export800", 124: "Cvtres800", 125: "Masm800", 126: "VS2005-era object (exact product unresolved)",
}
# Semantic identifications established by the private analysis in CRT.md.
# Each value is a name plus an independent description of observable behavior.
MANUAL = {
    0x686600: ("_recalloc", "Checked count*width; realloc then clear the newly grown range."),
    0x686B2A: ("_fclose_nolock", "Flush, free buffer, close descriptor, then clear FILE flags."),
    0x6871D7: ("fread", "Wrapper around fread_s with unbounded destination size."),
    0x689A87: ("srand", "Updates the per-thread holdrand field consumed by rand at 0x00689a94."),
    0x68B19D: ("_decode_pointer", "Resolves DecodePointer using GetProcAddress and TLS cache."),
    0x68B376: ("_getptd_noexit", "TLS-backed CRT thread data allocator preserving LastError."),
    0x68B9D8: ("_unlock", "LeaveCriticalSection using the CRT lock table at 0x007458b0."),
    0x68BC37: ("_invalid_parameter", "Decoded handler at 0x00965eb0; otherwise calls __invoke_watson."),
    0x68BC6B: ("_invalid_parameter_noinfo", "Tail alias of 0x0068bc37; noinfo name is a candidate, no argument normalization."),
    0x68BC74: ("_get_errno_from_oserr", "OS error lookup table at 0x007459d0 plus range defaults."),
    0x68BCAF: ("_errno", "Returns CRT thread-data+8; fallback global at 0x00745b38."),
    0x68BCC2: ("__doserrno", "Returns CRT thread-data+12; fallback global at 0x00745b3c."),
    0x68BCD5: ("_dosmaperr", "Updates guest DOS error and mapped errno through the two accessors."),
    0x69351B: ("__iob_func", "Returns the static FILE array at 0x00746250."),
    0x6935F2: ("_lock_file", "FILE array lock index or embedded critical section at FILE+32."),
    0x69365C: ("_unlock_file", "Clears FILE lock bit and releases matching static or embedded lock."),
}
STARTUP_NAMES = {
    "___tmainCRTStartup", "entry", "___security_init_cookie", "__security_init_cookie",
    "__cinit", "__init_pointers", "__initterm_e", "__setargv", "__setenvp", "__ioinit",
    "__heap_init", "___heap_select", "__mtinit", "__mtinitlocks", "__wincmdln",
    "parse_cmdline", "check_managed_app", "__setdefaultprecision", "__fpmath",
    "__cfltcvt_init", "__RTC_Initialize", "__initp_misc_cfltcvt_tab", "__initp_eh_hooks",
    "__initp_misc_winsig", "___crtGetEnvironmentStringsA",
}
CLASSIFICATIONS = {"replace-native", "keep-lifted", "startup-only"}


def u32(data: bytes, offset: int) -> int:
    if offset < 0 or offset + 4 > len(data):
        raise ValueError("truncated PE/Rich data")
    return struct.unpack_from("<I", data, offset)[0]


def rich_header(data: bytes) -> dict:
    if data[:2] != b"MZ":
        raise ValueError("not a DOS/PE image")
    pe = u32(data, 0x3C)
    if pe < 64 or data[pe:pe + 4] != b"PE\0\0" or pe + 28 > len(data):
        raise ValueError("invalid PE header")
    result = {"linker_major": data[pe + 26], "linker_minor": data[pe + 27], "records": []}
    marker = data.rfind(b"Rich", 64, pe)
    if marker < 0:
        return result
    if marker % 4 or marker + 8 > pe:
        raise ValueError("misaligned/truncated Rich marker")
    key = u32(data, marker + 4)
    start = next((p for p in range(marker - 16, 63, -4)
                  if u32(data, p) ^ key == 0x536E6144), None)
    if start is None or (marker - start - 16) % 8:
        raise ValueError("invalid Rich entry layout")
    if any(u32(data, start + n) ^ key for n in (4, 8, 12)):
        raise ValueError("invalid Rich reserved fields")
    for p in range(start + 16, marker, 8):
        compid, count = u32(data, p) ^ key, u32(data, p + 4) ^ key
        product, build = compid >> 16, compid & 0xFFFF
        result["records"].append({"product": product, "build": build, "count": count,
                                  "name": RICH_PRODUCTS.get(product, "unknown")})
    result["offset"] = start
    return result


def evidence_files(directory: Path | None) -> dict[int, dict]:
    result = {}
    if directory is None:
        return result
    for path in sorted(directory.glob("*.json")):
        for f in json.loads(path.read_text()).get("result", []):
            match = re.search(r"-([0-9a-fA-F]{8})$", f.get("name", ""))
            if not match or f.get("error"):
                continue
            addr = int(match[1], 16)
            code = f.get("code", "")
            libs = sorted(set(re.findall(r"Visual Studio \d{4} (?:Debug|Release)", code)))
            comment = re.search(r"/\* Library Function - (.*?)\*/", code, re.S)
            names = f["name"].rsplit("-", 1)[0]
            item = {"name": names, "libraries": libs,
                    "fid": bool(comment), "single": bool(comment and "Single Match" in comment[1]),
                    "file": str(path.relative_to(ROOT)) if path.is_relative_to(ROOT) else path.name}
            # Prefer explicit FID evidence when repeated queries differ.
            if addr not in result or item["fid"]:
                result[addr] = item
    return result


def native_entries(path: Path) -> dict[int, dict]:
    """Read the authored address table, never binary-derived implementations."""
    entries = {}
    for va, name, operation, argc in re.findall(
            r'\{(0x[0-9a-fA-F]+),\s*"([^"\n]+)",\s*(D2R_CRT_\w+),\s*(\d+)\}',
            path.read_text()):
        address = int(va, 16)
        if address in entries:
            raise ValueError("duplicate native address")
        entries[address] = dict(name=name, operation=operation, stack_args=int(argc))
    if not entries:
        raise ValueError("empty native override table")
    return entries


def overrides_from_source(path: Path) -> dict[int, str]:
    return {address: row["name"] for address, row in native_entries(path).items()}


def validate_overrides(rows: list, source: Path, header: Path, inv: dict) -> None:
    """Check the reviewed proposal against runtime predicates and catalogue.

    This validates consistency, not execution evidence or root acceptance.
    `enabled` expresses the proposed lifter selection, not installed dispatch.
    """
    if not isinstance(rows, list) or not rows:
        raise ValueError("override proposal must be a nonempty array")
    validate(inv)
    if inv["image_sha256"] != IMAGE_SHA256:
        raise ValueError("catalogue image mismatch")
    entries = native_entries(source)
    wrappers = dict(re.findall(
        r'int (d2r_crtn_\w+)\(d2r_cpu \*c\)\s*\{\s*return '
        r'd2r_crt_native_call\(c, (D2R_CRT_\w+), NULL\);\s*\}', source.read_text()))
    declarations = set(re.findall(r'int (d2r_crtn_\w+)\(d2r_cpu \*c\);', header.read_text()))
    catalog = {f["address"]: f for f in inv["functions"]}
    seen, symbols = set(), set()
    for row in rows:
        va = row["va"]
        if not isinstance(va, str) or not re.fullmatch(r"0x[0-9a-f]{8}", va):
            raise ValueError("invalid override VA")
        address = int(va, 16)
        if address in seen or address not in entries:
            raise ValueError("duplicate/unknown override VA")
        seen.add(address)
        native = entries[address]
        if any(row[key] != native[key] for key in ("name", "operation", "stack_args")):
            raise ValueError("override ABI/table mismatch")
        if (row["image_sha256"] != IMAGE_SHA256 or row["abi"] != "cdecl" or
                row["review_status"] != "candidate-tested" or
                not isinstance(row["enabled"], bool) or not row["fallback"] or not row["guard"]):
            raise ValueError("invalid override review contract")
        fact = catalog.get(address)
        if not fact or not fact["identified"] or fact["confidence"] == "low" or fact["classification"] != "replace-native":
            raise ValueError("override lacks identified catalogue candidate")
        symbol = row["try_symbol"]
        if native["operation"] == "D2R_CRT_BSEARCH":
            if symbol is not None or row["enabled"] or row["services"] != ["call_guest"]:
                raise ValueError("bsearch requires service-aware integration")
        elif (not isinstance(symbol, str) or symbol in symbols or
              wrappers.get(symbol) != native["operation"] or symbol not in declarations or row["services"]):
            raise ValueError("missing/duplicate/mismatched predicate wrapper")
        else:
            symbols.add(symbol)
    if seen != set(entries):
        raise ValueError("override proposal does not cover runtime table")
    if {a for a, f in catalog.items() if f["classification"] == "replace-native"} != seen:
        raise ValueError("catalogue/native candidate coverage mismatch")
    if list(int(row["va"], 16) for row in rows) != sorted(seen):
        raise ValueError("override proposal must be sorted")


def pcode_facts(path: Path | None) -> dict[int, dict]:
    if path is None:
        return {}
    result = {}
    with path.open() as stream:
        for line in stream:
            f = json.loads(line)
            result[f["entry"]] = {"ops": f.get("op_count", len(f.get("ops", []))),
                                   "calls": sorted(set(f.get("calls", [])))}
    return result


def inventory(data: bytes, meta: dict, evidence: dict, overrides: dict,
              pcode: dict | None = None) -> dict:
    digest = hashlib.sha256(data).hexdigest()
    if digest != IMAGE_SHA256:
        raise ValueError("CRT addresses apply only to the identified Game.exe 1.14b SHA256")
    pcode = pcode or {}
    incoming: Counter = Counter()
    for f in pcode.values():
        incoming.update(f["calls"])
    functions = []
    for f in sorted(meta["functions"], key=lambda x: x["entry"]):
        addr, name = f["entry"], f["name"]
        ev = evidence.get(addr, {})
        # Outside the range, include only explicit library identifications.
        if not CRT_START <= addr < CRT_END and not ev.get("fid"):
            continue
        if f.get("is_thunk") and addr not in overrides:
            continue
        proof, confidence, identified = [], "low", False
        if ev.get("fid"):
            name = ev["name"]
            if ev["single"] and not name.startswith("FID_conflict"):
                confidence, identified = "high", True
                proof.append("Ghidra FID single-name match; library versions can share this function.")
            else:
                confidence = "low"
                proof.append("Ghidra FID conflicting names: identity unresolved; never auto-override.")
            proof.append("Compatible FID libraries: " + ", ".join(ev["libraries"]))
        elif not name.startswith(("FUN_", "FID_conflict", "thunk_")):
            confidence, identified = "medium", True
            proof.append("Ghidra analysis symbol; no private single-name FID evidence captured.")
        else:
            proof.append("Recovered entry in the main CRT region; precise identity unresolved.")
        if addr in MANUAL:
            name, fact = MANUAL[addr]
            proof.append(fact)
            confidence, identified = ("medium" if addr == 0x68BC6B else "high"), True
        classification = "startup-only" if name in STARTUP_NAMES else "keep-lifted"
        if addr in overrides:
            classification = "replace-native"
            proof.append("Guest ABI and observable effects compared by crt_native_test.c; see CRT.md for guarded fallbacks.")
        if addr in pcode:
            proof.append(f"P-code call graph: {incoming[addr]} distinct caller/target edges, "
                         f"{len(pcode[addr]['calls'])} outgoing targets, {pcode[addr]['ops']} operations.")
        functions.append({"address": addr, "name": name, "confidence": confidence,
                          "identified": identified, "classification": classification,
                          "size": f["size"], "evidence": proof,
                          "direct_callers": incoming[addr], "pcode_ops": pcode.get(addr, {}).get("ops", 0)})
    return {"schema_version": 1, "image_sha256": digest, "crt_start": CRT_START,
            "crt_end_exclusive": CRT_END, "complete_identification": False,
            "scope": "Every recovered main-region entry plus captured out-of-region FID matches; inlined STL is not enumerated.",
            "toolchain": rich_header(data), "functions": functions}


def toml_text(inv: dict) -> str:
    lines = ["# Facts only. Generated by tools/recomp/crt_match.py; no binary-derived code."]
    def val(v):
        if isinstance(v, bool): return str(v).lower()
        if isinstance(v, int): return str(v)
        return json.dumps(v, ensure_ascii=True)
    for key in ("schema_version", "image_sha256", "crt_start", "crt_end_exclusive",
                "complete_identification", "scope"):
        lines.append(f"{key} = {val(inv[key])}")
    lines += ["", "[toolchain]"]
    for key in ("linker_major", "linker_minor", "offset"):
        if key in inv["toolchain"]: lines.append(f"{key} = {val(inv['toolchain'][key])}")
    lines += ['family = "Visual C++ 2005 / VC8 / compiler 14.00 / build 50727"',
              'service_pack = "unknown: RTM and SP1 can share Rich identifiers"']
    for record in inv["toolchain"]["records"]:
        lines += ["", "[[toolchain.records]]"]
        lines += [f"{k} = {val(v)}" for k, v in record.items()]
    for f in inv["functions"]:
        lines += ["", "[[functions]]", f"address = 0x{f['address']:08x}"]
        lines += [f"{k} = {val(v)}" for k, v in f.items() if k != "address"]
    return "\n".join(lines) + "\n"


def validate(inv: dict) -> None:
    seen = set()
    for f in inv["functions"]:
        addr = f["address"]
        if not isinstance(addr, int) or not 0 <= addr < 2**32 or addr in seen:
            raise ValueError("invalid/duplicate address")
        seen.add(addr)
        if f["classification"] not in CLASSIFICATIONS or f["confidence"] not in {"low", "medium", "high"}:
            raise ValueError("invalid classification/confidence")
        if not f["name"] or not f["evidence"]:
            raise ValueError("missing name/evidence")
        if f["classification"] == "replace-native" and not f["identified"]:
            raise ValueError("unidentified function cannot be overridden")
        if f["name"] in {"_rand", "rand", "srand"} and f["classification"] != "keep-lifted":
            raise ValueError("PRNG must remain lifted without bit-equivalence proof")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", type=Path, default=ROOT / "priv/game/1.14b/PC/Game.exe")
    parser.add_argument("--meta", type=Path, default=ROOT / "build/ghidra/game114b_meta.json")
    parser.add_argument("--evidence", type=Path)
    parser.add_argument("--pcode", type=Path)
    parser.add_argument("--native", type=Path, default=ROOT / "runtime/src/crt_native.c")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--check-overrides", type=Path, help="validate reviewed JSON proposal with --check catalogue")
    parser.add_argument("--header", type=Path, default=ROOT / "runtime/include/d2r/crt_native.h")
    parser.add_argument("--check", type=Path, help="validate committed catalogue without private inputs")
    args = parser.parse_args(argv)
    if args.check_overrides and not args.check:
        parser.error("--check-overrides requires --check")
    try:
        if args.check:
            inv = tomllib.loads(args.check.read_text()); validate(inv)
        else:
            data = args.image.read_bytes()
            if not args.out:
                print(json.dumps(rich_header(data), indent=2)); return 0
            inv = inventory(data, json.loads(args.meta.read_text()), evidence_files(args.evidence),
                            overrides_from_source(args.native), pcode_facts(args.pcode))
            validate(inv)
            args.out.parent.mkdir(parents=True, exist_ok=True)
            args.out.write_text(toml_text(inv))
        if args.check_overrides:
            rows = json.loads(args.check_overrides.read_text())
            validate_overrides(rows, args.native, args.header, inv)
            print(f"crt overrides: {len(rows)} reviewed candidates; {sum(r['enabled'] for r in rows)} predicate selections; dispatch integration unverified")
        fs = inv["functions"]; counts = Counter(f["classification"] for f in fs)
        print(f"crt_match: {len(fs)} entries; {sum(f['identified'] for f in fs)} identified; "
              f"{sum(not f['identified'] for f in fs)} unresolved; "
              + ", ".join(f"{k}={v}" for k, v in sorted(counts.items())))
        print("complete_identification=false (unresolved entries and inlined STL remain)")
        return 0
    except (OSError, ValueError, KeyError, TypeError) as exc:
        print(f"crt_match: {exc}", file=sys.stderr); return 1


if __name__ == "__main__":
    raise SystemExit(main())
