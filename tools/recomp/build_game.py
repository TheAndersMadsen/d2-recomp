#!/usr/bin/env python3
"""build_game.py — lift, compile and archive the WHOLE Game.exe (M1).

    python3 tools/recomp/build_game.py                 # lift + compile + ar
    python3 tools/recomp/build_game.py --proof         # ... + M1 proof run
    python3 tools/recomp/build_game.py --lift-only     # just the C shards

Pipeline (docs/reversing/LIFTER.md §8):

  1. load the Ghidra raw P-code JSONL (every recovered non-thunk function)
     and give the lifter a code view of the PE so NOP padding between
     listed instructions is proven, not guessed;
  2. synthesize the Ghidra *thunk* functions the exporter skips (127 in
     1.14b: `jmp [IAT]` import stubs and `jmp rel32` forwarders) from the
     image bytes — direct CALLs to them must resolve like any function;
  3. lift every function with tools/recomp/pcodelift.py into sharded TUs
     (build/game/src/game_NNN.c, --per-tu functions each) sharing one
     prototype header, plus targets.c — the sorted {address -> fn} table
     d2r_dispatch() binary-searches — and game_thunks.c;
  4. compile every TU in parallel with -O1 -fno-strict-aliasing (release
     flags, ARCHITECTURE §8) and archive build/game/libgame114b.a;
  5. report lift coverage, compile time, errors and warnings
     (build/game/build_report.json).

Unchanged shards are not recompiled (compiler, flags and content hashes,
with recorded include dependencies), so iterating on the lifter only
rebuilds what changed. Generated destinations must resolve under this
worktree's ignored build/ (FLEET rule 3).

--proof builds and runs the M1 proof (`run_proof`): a generated harness
loads the real Game.exe with d2r_pe_load, runs chains of real lifted
functions natively with IAT calls landing in deterministic shim doubles, and diffs
printed GPRs and changed image/scratch bytes against a Unicorn run of the original
x86 (requires build/venv with Unicorn) plus independent semantic checks.

Stdlib only.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import multiprocessing as mp
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))

import pcodelift as pl                                       # noqa: E402
from pe import PEImage                                       # noqa: E402
from import_contracts import load_catalogue                  # noqa: E402

# Canonical export = build/ghidra/game114b_* — since 2026-10-07 the
# validated relocation-seeded export (BOOT.md §0, tools/ghidra/
# seed_functions.py: 13,226 functions, 3,582,720 ops). The pre-promotion
# stock export missed 63/65 C++ static initializers, WndProc and launcher
# callbacks, so dispatch trapped on the first static constructor. The
# build/boot/seeded_* copy is the fallback when the canonical files are absent.
CANON_PCODE = ROOT / "build/ghidra/game114b_pcode.jsonl"
CANON_META = ROOT / "build/ghidra/game114b_meta.json"
# decode-only gap supplement (recover_boot_targets.py gaps), merged by default
# into the canonical export when present
CANON_GAPS = ROOT / "build/ghidra/game114b_gaps.jsonl"
SEEDED_PCODE = ROOT / "build/boot/seeded_pcode.jsonl"
SEEDED_META = ROOT / "build/boot/seeded_meta.json"
CONTRACTS = ROOT / "metadata/win32-import-contracts.json"
DEF_IMAGE = ROOT / "priv/game/1.14b/PC/Game.exe"
DEF_OUT = ROOT / "build/game"
LIBNAME = "libgame114b.a"

CFLAGS = ["-std=c11", "-O1", "-fno-strict-aliasing", "-Wall", "-Wextra",
          "-Wno-unused-parameter"]

PROTO_HEADER = "game_protos.h"
# Link-visible names of the image being built (tools/recomp/pcodelift.py
# image_symbols): the default set is the game's historical one; --image-name
# selects another for a second translated image (ADR-004).
DEFAULT_SYMBOLS = pl.image_symbols()

# W76 / 60335ed: one exact image and one compiler, never a replacement registry.
EXCEL_IMAGE_SHA256 = "0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178"
EXCEL_ENTRY = 0x006BEE20
EXCEL_ORIGINAL = "d2r_excel_original_006bee20"
EXCEL_WRAPPER = "d2r_excel_game_compile"


def excel_routing_inputs(module, thunks, image, wrapper):
    """Validate a source-generation candidate; no certificate/admission grant."""
    if module.cooperative_exit:
        raise ValueError("Excel wrapper/fallback cooperative certificate closure is unsupported")
    if module.crt_overrides:
        raise ValueError("Excel routing cannot compose with CRT replacements")
    if image is None:
        raise ValueError("Excel routing requires the exact W76 image")
    require_files((image, wrapper))
    if file_sha256(image) != EXCEL_IMAGE_SHA256:
        raise ValueError("Excel routing requires the exact W76 1.14b image SHA256")
    if EXCEL_ENTRY not in module.functions or EXCEL_ENTRY in thunks:
        raise ValueError("Excel routing requires a unique lifted compiler body")
    if EXCEL_ENTRY in module.alt_owner or module.alt_entries_of(EXCEL_ENTRY):
        raise ValueError("Excel routing cannot expose alternate compiler entries")
    # Copy exactly the bytes whose identity is recorded; do not reopen the input.
    source = wrapper.read_bytes()
    source.decode("utf-8")
    return source


# Host hook points (runtime/include/d2r/cpu.h, d2r_guest_hook_*): the lifted
# body of a hooked entry is emitted as f_ENTRY__lifted and the public symbol
# becomes a wrapper that offers the call to the host first. Lifted callers bind
# the public symbol directly, so this is the only way to stand in front of a
# function the game calls itself. The wrappers live in one generated source
# whose world_* name is what the Apple source bundle already carries.
GUEST_HOOK_SOURCE = "world_hooks.c"
GUEST_HOOK_MARK = "/* Generated by tools/recomp/build_game.py --guest-hook"
GUEST_HOOK_MAX = 8                  # D2R_GUEST_HOOK_MAX


def guest_hook_original(module, entry: int) -> str:
    return f"{module.cname_of(entry)}__lifted"


def parse_guest_hook(text: str) -> int:
    try:
        value = int(text, 16)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not a hexadecimal address: {text!r}") from None
    if not 0 < value <= 0xFFFFFFFF:
        raise argparse.ArgumentTypeError(f"not a 32-bit address: {text!r}")
    return value


def validate_guest_hooks(module, thunks, hooks) -> tuple[int, ...]:
    hooks = tuple(sorted(set(hooks)))
    if len(hooks) > GUEST_HOOK_MAX:
        raise ValueError(f"at most {GUEST_HOOK_MAX} guest hooks fit the runtime table")
    if hooks and module.cooperative_exit:
        raise ValueError("guest hooks have no cooperative certificate")
    for entry in hooks:
        if (entry not in module.functions or entry in thunks
                or entry in module.alt_owner or entry in module.crt_overrides):
            raise ValueError(f"guest hook {entry:#010x} is not a plain lifted function entry")
    return hooks


def guest_hook_source(module, hooks, symbols=DEFAULT_SYMBOLS) -> str:
    lines = [GUEST_HOOK_MARK + " — do not edit.",
             "   Host hook points: each public symbol offers the call to",
             "   d2r_guest_hook_run() and otherwise runs the lifted body. */",
             f'#include "{symbols.proto_header}"', "",
             f"_Static_assert(D2R_GUEST_HOOK_MAX >= {len(hooks)}u, "
             '"more hook points than the runtime table holds");', ""]
    for entry in hooks:
        lines += [f"void {module.cname_of(entry)}(d2r_cpu *c) {{",
                  "    if (d2r_guest_stopped(c)) return;",
                  f"    if (d2r_guest_hook_run({entry:#010x}u, c)) return;",
                  f"    {guest_hook_original(module, entry)}(c);",
                  "}", ""]
    return "\n".join(lines)


def private_destination(path: Path) -> Path:
    """Resolve traversal and existing symlinks before any generated write."""
    resolved = path.resolve()
    if not resolved.is_relative_to(ROOT / "build"):
        raise ValueError(f"generated destination {path} resolves to {resolved}; "
                         "use --out inside this worktree's ignored build/")
    return resolved


def validate_destinations(paths) -> None:
    for path in paths:
        private_destination(path)


def file_sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def compiler_command(cc: str) -> str:
    found = shutil.which(cc)
    if not found:
        raise ValueError(f"C compiler {cc!r} is unavailable; install it or set CC")
    # Keep the invocation name (some compiler drivers use argv[0]), but make
    # it independent of the subprocess working directory.
    return str(Path(found).absolute())


def compiler_identity(cc: str) -> dict:
    command = compiler_command(cc)
    binary = Path(command).resolve()
    probes = {}
    for option in ("--version", "-dumpmachine", "-print-search-dirs"):
        result = subprocess.run([command, option], cwd=ROOT, text=True,
                                capture_output=True, timeout=30)
        probes[option] = {"rc": result.returncode, "stdout": result.stdout,
                          "stderr": result.stderr}
    return {"command": command, "executable": str(binary),
            "sha256": file_sha256(binary), "probes": probes}


def require_files(paths) -> None:
    missing = [str(path) for path in paths if not path.is_file()]
    if missing:
        raise ValueError("required input missing or not a regular file: "
                         + ", ".join(missing))


def file_provenance(paths) -> list[dict]:
    return [{"path": str(p.absolute()), "resolved_path": str(p.resolve()),
             "sha256": file_sha256(p)}
            for p in paths]


def json_key(value) -> str:
    return hashlib.sha256(json.dumps(value, sort_keys=True,
                                     separators=(",", ":")).encode()).hexdigest()


# --------------------------------------------------------------------------
# inputs
# --------------------------------------------------------------------------

def load_inputs(pcode: Path, meta: Path, image: Path, supplements=()):
    t0 = time.time()
    module = pl.load_module(str(pcode), [str(p) for p in supplements])
    pe = PEImage.from_file(str(image))
    base = pe.image_base

    def reader(addr: int, n: int) -> bytes | None:
        rva = addr - base
        if rva < 0 or n <= 0:
            return None
        try:
            data = pe.read(rva, n)
        except Exception:                                  # noqa: BLE001
            return None
        return data if len(data) == n else None

    module.code_reader = reader
    meta_doc = json.loads(meta.read_text())
    print(f"load: {len(module.functions)} functions from {pcode.name}"
          + "".join(f" + {p.name}" for p in supplements)
          + f" in {time.time() - t0:.1f}s")
    return module, pe, reader, meta_doc


def load_manifest_inputs(manifest: Path, pcode: Path, meta: Path,
                         image: Path, outdir: Path):
    """Freeze and validate explicit inputs before the lifter sees any bytes.

    This opt-in mode intentionally does not inherit the mutable gaps default.
    Identical files deduplicate by digest; overlapping nonidentical exports
    remain errors under the existing lifter merge contract.
    """
    def unique_object(pairs):
        obj = {}
        for key, value in pairs:
            if key in obj:
                raise ValueError(f"duplicate JSON key: {key}")
            obj[key] = value
        return obj

    try:
        raw = manifest.read_bytes()
        doc = json.loads(raw, object_pairs_hook=unique_object)
        if type(doc.get("schema_version")) is not int or doc["schema_version"] != 1:
            raise ValueError("unsupported supplement manifest schema_version")
        rows = doc["supplements"]
        if not isinstance(rows, list):
            raise ValueError("manifest supplements must be a list")
        records = []
        outdir = private_destination(outdir)
        outdir.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="manifest-", dir=outdir) as tmp:
            def freeze(path, expected):
                if (not isinstance(expected, str) or len(expected) != 64
                        or any(c not in "0123456789abcdef" for c in expected)):
                    raise ValueError(f"invalid SHA256 for {path}")
                path = path.absolute()
                require_files([path])
                target = Path(tmp) / str(len(records))
                # Verify the copy, and consume that same copy, not a reopened
                # mutable source. Every repeated row is checked before dedupe.
                shutil.copyfile(path, target)
                if file_sha256(target) != expected:
                    raise ValueError(f"SHA256 mismatch: {path}")
                records.append({"path": str(path), "resolved_path": str(path.resolve()),
                                "sha256": expected})
                return target

            base = freeze(pcode, doc["pcode_sha256"])
            metadata = freeze(meta, doc["meta_sha256"])
            executable = freeze(image, doc["image"]["sha256"])
            pe = PEImage.from_file(str(executable))
            for key, actual in (("image_base", pe.image_base), ("machine", pe.machine)):
                if type(doc["image"][key]) is not int or doc["image"][key] != actual:
                    raise ValueError(f"image identity mismatch: {key}")
            supplements, seen, accepted = [], set(), []
            for row in rows:
                source = manifest.parent / row["path"]
                frozen = freeze(source, row["sha256"])
                evidence = row["provenance"]
                if not isinstance(evidence["description"], str) or not evidence["description"].strip():
                    raise ValueError("supplement provenance description is required")
                freeze(manifest.parent / evidence["path"], evidence["sha256"])
                entries = row["entries"]
                if (not isinstance(entries, list)
                        or any(type(e) is not int or not 0 <= e <= 0xffffffff for e in entries)
                        or len(set(entries)) != len(entries)):
                    raise ValueError("supplement entries must be unique uint32 integers")
                # Reject repeated entries within a single export too: the
                # legacy loader otherwise silently keeps the last record.
                text = frozen.read_text()
                try:
                    data = json.loads(text, object_pairs_hook=unique_object)
                    docs = [data]
                except json.JSONDecodeError:
                    docs = [json.loads(line, object_pairs_hook=unique_object)
                            for line in text.splitlines()
                            if line.strip() and not line.lstrip().startswith("//")]
                functions = [f for d in docs for f in
                             ([d] if "ops" in d else d.get("functions", []))]
                actual = [f["entry"] for f in functions]
                if (any(type(e) is not int for e in actual)
                        or len(set(actual)) != len(actual)):
                    raise ValueError("duplicate or invalid supplement function entry")
                if sorted(actual) != sorted(entries):
                    raise ValueError(f"supplement entry inventory mismatch: {source}")
                duplicate = row["sha256"] in seen
                accepted.append({**row, "deduplicated": duplicate})
                if not duplicate:
                    supplements.append(frozen)
                    seen.add(row["sha256"])
            result = load_inputs(base, metadata, executable, supplements)
            module = result[0]
            for row in rows:
                if not set(row["entries"]) <= module.functions.keys():
                    raise ValueError("supplement entries missing after merge")
        provenance = {"manifest": {"path": str(manifest.absolute()),
                      "resolved_path": str(manifest.resolve()),
                      "sha256": hashlib.sha256(raw).hexdigest()},
                      "inputs": records, "supplements": accepted,
                      "unique_supplements": len(supplements)}
        return result, provenance
    except (KeyError, TypeError, AttributeError, pl.LiftError) as exc:
        raise ValueError(f"invalid supplement manifest/input: {exc}") from exc


def synthesize_thunks(module, reader, meta_doc) -> dict[int, str]:
    """C bodies for Ghidra thunk functions absent from the P-code export."""
    out: dict[int, str] = {}
    for f in meta_doc.get("functions", []):
        if not f.get("is_thunk") or f["entry"] in module.functions:
            continue
        e = f["entry"]
        b = reader(e, 6) or b""
        name = module.cname_of(e)
        if len(b) >= 6 and b[0] == 0xFF and b[1] == 0x25:     # jmp [abs32]
            slot = int.from_bytes(b[2:6], "little")
            body = (f"    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, "
                    f"{slot:#010x}u, 4u, {e:#010x}u), {e:#010x}u);")
            kind = f"jmp [{slot:#x}]"
        elif (len(b) >= 5 and b[0] == 0xE9) or (len(b) >= 2 and b[0] == 0xEB):
            insn_len = 5 if b[0] == 0xE9 else 2
            rel = int.from_bytes(b[1:insn_len], "little", signed=True)
            tgt = (e + insn_len + rel) & 0xFFFFFFFF
            if tgt in module.functions or tgt in module.alt_owner:
                body = f"    {module.cname_of(tgt)}(c);"
            else:
                body = f"    d2r_dispatch(c, {tgt:#010x}u, {e:#010x}u);"
            kind = f"jmp {tgt:#x}"
        else:
            body = (f'    d2r_trap("thunk {f.get("name", "?")} not '
                    f'decodable", {e:#010x}u);')
            kind = "undecoded"
        out[e] = (f"/* thunk {f.get('name', '?')} @ {e:#010x}: {kind} */\n"
                  f"void {name}(d2r_cpu *c) {{\n{body}\n}}\n")
    return out


# --------------------------------------------------------------------------
# lifting (forked workers share the loaded module copy-on-write)
# --------------------------------------------------------------------------

_W: dict = {}


# Certificate syntax is intentionally tied to the completed ABI-1 emitter.
# An emitter format/version change requires review, never inferred upgrading.
COOPERATIVE_ABI = 1
_CERTIFICATE = re.compile(
    r"const d2r_guest_certificate (d2r_coop_\w+) = "
    r"\{ (\w+), ([0-9]+)u \};")


def collect_cooperative_certificates(module, entries, texts):
    """Validate exact coverage of freshly emitted source, not legacy objects."""
    expected = {"d2r_coop_" + module.cname_of(e): module.cname_of(e)
                for e in entries}
    if not expected or len(expected) != len(entries):
        raise ValueError("empty or duplicate cooperative targets")
    found = {}
    for text in texts:
        rows = _CERTIFICATE.findall(text)
        if text.count("const d2r_guest_certificate ") != len(rows):
            raise ValueError("malformed cooperative certificate")
        for symbol, fn, abi in rows:
            if symbol in found:
                raise ValueError(f"duplicate cooperative certificate: {symbol}")
            if expected.get(symbol) != fn or int(abi) != COOPERATIVE_ABI:
                raise ValueError(f"mismatched cooperative certificate: {symbol}")
            found[symbol] = fn
    if set(found) != set(expected):
        raise ValueError("missing cooperative certificates: " +
                         ", ".join(sorted(set(expected) - set(found))))
    return list(expected)


def audited_native_certificates(module, thunks, manifest):
    """Explicit source-pinned audits for build-owned native thunk bodies only.

    This declaration records an external human audit; it does not perform one.
    CRT predicates and arbitrary link-time replacements are not supported.
    """
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError(f"duplicate native audit JSON key: {key}")
            result[key] = value
        return result

    doc = ({"schema_version": 1, "abi": 1, "overrides": []} if manifest is None
           else json.loads(Path(manifest).read_text(), object_pairs_hook=unique))
    if (not isinstance(doc, dict) or set(doc) != {"schema_version", "abi", "overrides"}
            or type(doc["schema_version"]) is not int or doc["schema_version"] != 1
            or type(doc["abi"]) is not int or doc["abi"] != COOPERATIVE_ABI
            or not isinstance(doc["overrides"], list)):
        raise ValueError("unsupported native audit schema/ABI")
    rows = {}
    for row in doc["overrides"]:
        if (not isinstance(row, dict) or set(row) != {
                "entry", "symbol", "source_sha256", "audit"}
                or type(row["entry"]) is not int
                or not isinstance(row["audit"], str) or not row["audit"].strip()):
            raise ValueError("invalid native audit declaration")
        e = row["entry"]
        if e in rows:
            raise ValueError("duplicate native audit entry")
        if (e not in thunks or row["symbol"] != module.cname_of(e)
                or row["source_sha256"] != hashlib.sha256(
                    thunks[e].encode()).hexdigest()):
            raise ValueError("native audit target/source mismatch")
        rows[e] = row
    if set(rows) != set(thunks):
        raise ValueError("missing explicitly audited native thunk declarations")
    return [rows[e] for e in sorted(rows)]


def cooperative_catalogue(module, entries, symbols, names=DEFAULT_SYMBOLS):
    """Runtime revalidation catches mismatched linked certificates/targets too.
    `symbols` are the certificate names, `names` the image's link names."""
    lines = [f'#include "{names.proto_header}"',
             '_Static_assert(D2R_COOPERATIVE_ABI == 1u, "regenerate certificates");']
    lines += [f"extern const d2r_guest_certificate {s};" for s in symbols]
    lines += [f"extern const d2r_target {names.targets}[];",
              f"extern const uint32_t {names.target_count};",
              f"const d2r_guest_certificate *const {names.certificates}[] = {{"]
    lines += [f"    &{s}," for s in symbols]
    lines += ["};",
              f"const uint32_t {names.certificate_count} = {len(symbols)}u;",
              f"int {names.validate_certificates}(void) {{",
              f"    if ({names.target_count} != {len(entries)}u) return 0;"]
    for i, e in enumerate(entries):
        lines += [f"    if ({names.targets}[{i}].addr != {e:#010x}u ||",
                  f"        {names.targets}[{i}].fn != {module.cname_of(e)} ||",
                  f"        {symbols[i]}.fn != {module.cname_of(e)} ||",
                  f"        {symbols[i]}.abi != 1u) return 0;"]
    lines += ["    return 1;", "}",
              f"d2r_guest_session *{names.create_guest_session}(void) {{",
              f"    if (!{names.validate_certificates}()) return NULL;",
              f"    return d2r_guest_session_create({names.certificates},",
              f"                                    {names.certificate_count});",
              "}", ""]
    return "\n".join(lines)


def _lift_shard(args):
    idx, entries = args
    module, selected = _W["module"], _W["selected"]
    symbols = _W["symbols"]
    bodies, stats = [], []
    uses_float = False
    wide: set[str] = set()            # d2rw_* helpers the shard's bodies used
    cooperative = module.cooperative_exit
    lifters = ({e: pl.FuncLifter(module.functions[e], module, selected) for e in entries}
               if cooperative else {})
    # emit_tu owns certificate issuance and all conservative rejection gates.
    certified_text = pl.emit_tu(module, selected, lifters) if cooperative else None
    for e in entries:
        lf = lifters[e] if cooperative else pl.FuncLifter(module.functions[e], module, selected)
        try:
            body = "" if cooperative else lf.emit()
        except pl.LiftError as exc:
            body = (f"void {module.cname_of(e)}(d2r_cpu *c) {{\n"
                    f'    d2r_trap("lift error: {str(exc)[:60]}", '
                    f"{e:#010x}u);\n}}\n")
            lf.trapped["lift-error"] += 1
        if _W.get("excel_routing") and e == EXCEL_ENTRY:
            if lf.trapped or lf.fallouts:
                raise ValueError("Excel original body must lift without traps or fallout edges")
            definition = f"void {module.cname_of(e)}(d2r_cpu *c) {{"
            if body.count(definition) != 1:
                raise ValueError("Excel original definition shape is unsupported")
            # Rename only the definition. All calls (including real recursion)
            # keep the public symbol; the adapter invokes the original directly.
            body = body.replace(definition, f"void {EXCEL_ORIGINAL}(d2r_cpu *c) {{", 1)
        if e in _W.get("guest_hooks", ()):
            if lf.trapped.get("lift-error"):
                raise ValueError(f"guest hook {e:#010x} did not lift")
            definition = f"void {module.cname_of(e)}(d2r_cpu *c) {{"
            if body.count(definition) != 1:
                raise ValueError(f"guest hook {e:#010x}: definition shape is unsupported")
            # Rename only the definition: every caller keeps the public symbol,
            # which the generated wrapper now owns.
            body = body.replace(
                definition, f"void {guest_hook_original(module, e)}(d2r_cpu *c) {{", 1)
        uses_float |= lf.uses_float
        wide |= lf.wide_helpers
        bodies.append(body)
        stats.append({
            "entry": e, "name": lf.f.get("name", "?"), "ops": len(lf.ops),
            "lifted": lf.lifted, "hooked": lf.hooked,
            "trapped": len(lf.ops) - lf.lifted - lf.hooked,
            "trap_reasons": dict(lf.trapped),
            "fallouts": sorted(set(lf.fallouts)),
            "hist": dict(lf.op_hist),
            "reloc_hits": sorted(lf.reloc_hits),
        })
    head = [
        "/* Generated by tools/recomp/build_game.py (pcodelift) — do not edit.",
        f"   Shard {idx:03d}: {len(entries)} functions of {module.binary}. */",
        f'#include "{symbols.proto_header}"',
    ]
    if uses_float:
        head.append("#include <math.h>")
    preamble = pl.wide_preamble(wide)
    if preamble:                     # only shards that lowered wide varnodes
        head.append(preamble.rstrip("\n"))
    return idx, (certified_text if cooperative else
                 "\n".join(head) + "\n\n" + "\n".join(bodies)), stats


def source_name(names: pl.ImageSymbols, base: str) -> str:
    """Generated source file of `base` ("targets.c", "thunks.c", "001.c"):
    the game's historical names; a second image prefixes its own name, so
    two generated src/ directories can share one include path."""
    return base if names.name == "game" else f"{names.name}_{base}"


def lift_all(module, thunks: dict[int, str], outdir: Path, per_tu: int,
             jobs: int, native_audits: Path | None = None, *,
             excel_wrapper: Path | None = None,
             image: Path | None = None,
             libname: str = LIBNAME,
             guest_hooks=(),
             names: pl.ImageSymbols = DEFAULT_SYMBOLS) -> tuple[list[Path], list[dict]]:
    """Lift the whole module into shards under `outdir/src`. `names` is the
    image's set of link-visible names (pcodelift.image_symbols)."""
    if per_tu < 1 or jobs < 1:
        raise ValueError("per_tu and jobs must be positive")
    if native_audits is not None and not module.cooperative_exit:
        raise ValueError("native audits require cooperative certificates")
    if module.cooperative_exit and module.crt_overrides:
        raise ValueError("cooperative CRT replacements remain unaudited")
    if set(module.functions) & set(thunks) or set(module.alt_owner) & set(thunks):
        raise ValueError("duplicate generated/native target")
    wrapper_bytes = (excel_routing_inputs(module, thunks, image, excel_wrapper)
                     if excel_wrapper is not None else None)
    guest_hooks = validate_guest_hooks(module, thunks, guest_hooks)
    if guest_hooks and wrapper_bytes is not None:
        raise ValueError("guest hooks cannot be combined with Excel routing")
    audits = (audited_native_certificates(module, thunks, native_audits)
              if module.cooperative_exit else [])
    outdir = private_destination(outdir)
    src = private_destination(outdir / "src")
    if wrapper_bytes is not None and outdir.exists() and any(outdir.iterdir()):
        raise ValueError("Excel routing requires a fresh output directory")
    if wrapper_bytes is None and (outdir / "excel_routing.json").exists():
        raise ValueError("default build cannot reuse an Excel routing output directory")
    if module.cooperative_exit and (src.exists() or (outdir / libname).exists()):
        raise ValueError("cooperative generation requires a fresh output directory")
    src.mkdir(parents=True, exist_ok=True)
    entries = sorted(module.functions)
    selected = set(entries) | set(thunks)
    # + cross-body alt entries (pcodelift Module.compute_alt_entries)
    all_entries = module.entry_names(selected)

    hdr = ["/* Generated by tools/recomp/build_game.py — do not edit. */",
           f"#ifndef {names.proto_guard}", f"#define {names.proto_guard}",
           '#include "d2r/cpu.h"', "#include <string.h>", ""]
    hdr += [f"void {module.cname_of(e)}(d2r_cpu *c);" for e in all_entries]
    if wrapper_bytes is not None:
        hdr += [f"void {EXCEL_ORIGINAL}(d2r_cpu *c);",
                f"void {EXCEL_WRAPPER}(d2r_cpu *c);"]
    hdr += [f"void {guest_hook_original(module, e)}(d2r_cpu *c);" for e in guest_hooks]
    if module.cooperative_exit:
        hdr += [f"extern const d2r_guest_certificate *const {names.certificates}[];",
                f"extern const uint32_t {names.certificate_count};",
                f"int {names.validate_certificates}(void);",
                f"d2r_guest_session *{names.create_guest_session}(void);"]
    hdr += ["", "#endif", ""]
    write_if_changed(src / names.proto_header, "\n".join(hdr))

    shards = [(i, entries[s:s + per_tu])
              for i, s in enumerate(range(0, len(entries), per_tu))]
    t0 = time.time()
    _W["module"], _W["selected"], _W["symbols"] = module, selected, names
    _W["excel_routing"] = wrapper_bytes is not None
    _W["guest_hooks"] = frozenset(guest_hooks)
    ctx = mp.get_context("fork")
    with ctx.Pool(jobs) as pool:
        results = pool.map(_lift_shard, shards, chunksize=1)
    paths: list[Path] = []
    stats: list[dict] = []
    for idx, text, st in sorted(results):
        p = src / f"{names.name}_{idx:03d}.c"
        write_if_changed(p, text)
        paths.append(p)
        stats.extend(st)

    native_text = "\n".join(thunks[e] for e in sorted(thunks))
    if module.cooperative_exit:
        native_text += '\n_Static_assert(D2R_COOPERATIVE_ABI == 1u, "regenerate native audits");\n'
        native_text += "\n".join(
            f"const d2r_guest_certificate d2r_coop_{row['symbol']} = "
            f"{{ {row['symbol']}, 1u }};" for row in audits)
        symbols = collect_cooperative_certificates(
            module, all_entries, [text for _, text, _ in results] + [native_text])
        cp = src / "cooperative_certificates.c"
        write_if_changed(cp, cooperative_catalogue(module, all_entries, symbols,
                                                   names))
        paths.append(cp)
        write_if_changed(outdir / "cooperative_certificates.json", json.dumps({
            "schema_version": 1, "abi": COOPERATIVE_ABI,
            "scope": "generated target coverage only; not launch authorization",
            "entries": all_entries, "symbols": symbols, "native_audits": audits,
        }, indent=2) + "\n")
    tp = src / f"{names.name}_thunks.c"
    write_if_changed(tp, "/* Generated by tools/recomp/build_game.py — "
                     "do not edit.\n   Ghidra thunk functions (not in the "
                     "P-code export), synthesized from the image. */\n"
                     f'#include "{names.proto_header}"\n\n'
                     + native_text)
    paths.append(tp)

    tg = ["/* Generated by tools/recomp/build_game.py — do not edit.",
          "   Dispatch table: every lifted entry + synthesized thunk, sorted",
          "   by address for d2r_find_target(). */",
          f'#include "{names.proto_header}"', "",
          f"const d2r_target {names.targets}[] = {{"]
    tg += [f"    {{ {e:#010x}u, {module.cname_of(e)} }}," for e in all_entries]
    tg += ["};", f"const uint32_t {names.target_count} = {len(all_entries)}u;",
           ""]
    tpath = src / source_name(names, "targets.c")
    write_if_changed(tpath, "\n".join(tg))
    paths.append(tpath)
    cpath = src / source_name(names, "contracts.c")
    write_if_changed(cpath, emit_contracts(names))
    paths.append(cpath)
    hook_path = private_destination(src / GUEST_HOOK_SOURCE)
    if guest_hooks:
        write_if_changed(hook_path, guest_hook_source(module, guest_hooks, names))
        paths.append(hook_path)
    elif hook_path.exists():
        # A wrapper left by an earlier hooked build would define the public
        # symbol a second time for anything that globs this directory.
        if not hook_path.read_text(encoding="utf-8", errors="replace").startswith(
                GUEST_HOOK_MARK):
            raise ValueError(f"{hook_path} is not a generated hook source")
        hook_path.unlink()
    if wrapper_bytes is not None:
        wrapper_path = src / "excel_wrapper.c"
        # write_if_changed is text-oriented; bytes preserve CRLF/source identity.
        private_destination(wrapper_path).write_bytes(wrapper_bytes)
        route_path = src / "excel_routing.c"
        write_if_changed(route_path, f'#include "{names.proto_header}"\n'
                         f'void {module.cname_of(EXCEL_ENTRY)}(d2r_cpu *c) {{\n'
                         '    if (d2r_guest_stopped(c)) return;\n'
                         '    if (c->session) {\n'
                         '        d2r_trap("Excel routing has no cooperative certificate", '
                         f'{EXCEL_ENTRY:#010x}u);\n'
                         '        return;\n    }\n'
                         f'    {EXCEL_WRAPPER}(c);\n}}\n')
        paths += [wrapper_path, route_path]
        write_if_changed(outdir / "excel_routing.json", json.dumps({
            "schema_version": 1, "image_sha256": EXCEL_IMAGE_SHA256,
            "entry": EXCEL_ENTRY, "public_symbol": module.cname_of(EXCEL_ENTRY),
            "wrapper_symbol": EXCEL_WRAPPER, "original_symbol": EXCEL_ORIGINAL,
            "scope": "source-generation candidate only; no runtime admission or proof",
            "sources": {p.name: file_sha256(p) for p in
                        sorted([*paths, src / names.proto_header])},
        }, indent=2, sort_keys=True) + "\n")
    all_reloc_hits = {r for st in stats for r in st.get("reloc_hits", ())}
    module.verify_relocs(set(entries), all_reloc_hits)
    print(f"lift: {len(entries)} functions + {len(thunks)} thunks + "
          f"{len(all_entries) - len(selected)} cross-body entries -> "
          f"{len(shards)} shards ({per_tu}/TU) in {time.time() - t0:.1f}s")
    return paths, stats


def emit_contracts(names: pl.ImageSymbols = DEFAULT_SYMBOLS) -> str:
    """{names.contracts}[] from the import ABI catalogue
    (docs/reversing/IMPORT_CONTRACTS.md): identity, convention and fixed
    stack bytes only — what d2r_dispatch_set_contracts() enforces."""
    doc = load_catalogue(CONTRACTS).data
    conv = {"stdcall": "D2R_CONTRACT_STDCALL", "cdecl": "D2R_CONTRACT_CDECL"}
    rows = []
    for k in doc["contracts"]:
        name = f'"{k["symbol"]}"' if k.get("symbol") else "NULL"
        sb = k.get("stack_bytes")
        rows.append(f'    {{ "{k["dll"]}", {name}, {k.get("ordinal") or 0}u, '
                    f'{conv.get(k.get("calling_convention"), "D2R_CONTRACT_UNKNOWN")}, '
                    f'{sb if isinstance(sb, int) else -1} }},')
    return "\n".join([
        "/* Generated by tools/recomp/build_game.py from",
        "   metadata/win32-import-contracts.json — do not edit. */",
        '#include "d2r/dispatch.h"', "",
        f"const d2r_import_contract {names.contracts}[] = {{",
        *rows, "};",
        f"const uint32_t {names.contract_count} = {len(rows)}u;", ""])


def write_if_changed(path: Path, text: str) -> None:
    path = private_destination(path)
    if path.exists() and path.read_text(encoding="utf-8") == text:
        return
    path.write_text(text, encoding="utf-8")


# --------------------------------------------------------------------------
# compile + archive
# --------------------------------------------------------------------------

def find_cc() -> str:
    if os.environ.get("CC"):
        return compiler_command(os.environ["CC"])
    for cc in ("clang", "cc", "gcc"):
        if cc and shutil.which(cc):
            return compiler_command(cc)
    raise ValueError("no C compiler found")


def read_dependencies(path: Path) -> list[Path]:
    """Read the compiler's Make dependency rule, including escaped spaces."""
    rule = path.read_text().replace("\\\n", "").replace("\\\r\n", "")
    _, sep, body = rule.partition(":")
    if not sep:
        raise ValueError(f"invalid compiler dependency file: {path}")
    words, word = [], []
    escaped = False
    for char in body:
        if escaped:
            word.append(char)
            escaped = False
        elif char == "\\":
            escaped = True
        elif char.isspace():
            if word:
                words.append("".join(word).replace("$$", "$"))
                word = []
        else:
            word.append(char)
    if escaped:
        raise ValueError(f"unterminated compiler dependency escape: {path}")
    if word:
        words.append("".join(word).replace("$$", "$"))
    if not words:
        raise ValueError(f"empty compiler dependency file: {path}")
    return sorted({(ROOT / w).absolute() for w in words})


def compile_all(cc: str, sources: list[Path], outdir: Path, flags: list[str],
                jobs: int, identity: dict | None = None
                ) -> tuple[list[Path], list[dict], float]:
    outdir = private_destination(outdir)
    sources = [source.resolve() for source in sources]
    objdir = private_destination(outdir / "obj")
    objdir.mkdir(parents=True, exist_ok=True)
    inc = ["-I", str(ROOT / "runtime/include"), "-I", str(outdir / "src")]
    identity = identity or compiler_identity(cc)
    cc = identity["command"]
    environment = {k: os.environ.get(k) for k in
                   ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH",
                    "SDKROOT", "MACOSX_DEPLOYMENT_TARGET", "SOURCE_DATE_EPOCH",
                    "PATH", "GCC_EXEC_PREFIX", "COMPILER_PATH",
                    "LIBRARY_PATH", "CFLAGS", "CPPFLAGS")}
    common = {"compiler": identity, "flags": flags, "include_flags": inc,
              "cwd": str(ROOT), "environment": environment}

    def one(src: Path) -> dict:
        key = json_key({**common, "source": file_provenance([src])[0]})
        stem = src.stem + "." + json_key(str(src))[:12]
        manifest = private_destination(objdir / f"{stem}.json")
        objtmp = private_destination(objdir / f"{stem}.o.tmp")
        depfile = private_destination(objdir / f"{stem}.d")
        res = {"src": str(src), "obj": objtmp, "cached": False,
               "seconds": 0.0, "rc": 0, "stderr": ""}
        if manifest.is_file():
            try:
                cached = json.loads(manifest.read_text())
                obj = private_destination(Path(cached["object"]))
                deps = cached["dependencies"]
                if (cached["key"] == key and obj.is_file() and deps
                        and file_sha256(obj) == cached["object_sha256"]):
                    # Re-scan includes to catch newly added shadowing headers
                    # and symlink retargets, as well as changed header bytes.
                    scan = subprocess.run([cc] + flags + inc + ["-M", "-MF",
                           str(depfile), "-MT", "object", str(src)], cwd=ROOT,
                           capture_output=True, text=True)
                    if scan.returncode == 0 and file_provenance(
                            read_dependencies(depfile)) == deps:
                        res.update(obj=obj, cached=True)
                        return res
            except (OSError, KeyError, TypeError, ValueError):
                pass                    # invalid/incomplete cache -> rebuild
        t0 = time.time()
        p = subprocess.run([cc] + flags + inc + ["-MD", "-MF", str(depfile),
                           "-MT", "object", "-c", str(src), "-o", str(objtmp)],
                           cwd=ROOT, capture_output=True, text=True)
        res["seconds"] = time.time() - t0
        res["rc"], res["stderr"] = p.returncode, p.stderr
        if p.returncode == 0:
            deps = file_provenance(read_dependencies(depfile))
            obj = private_destination(objdir / f"{stem}.{json_key([key, deps])[:20]}.o")
            os.replace(objtmp, obj)
            write_if_changed(manifest, json.dumps({"key": key, "object": str(obj),
                             "object_sha256": file_sha256(obj),
                             "dependencies": deps}, sort_keys=True, indent=1))
            res["obj"] = obj
        return res

    t0 = time.time()
    # biggest TUs first so the tail of the build stays parallel
    order = sorted(sources, key=lambda p: -p.stat().st_size)
    with ThreadPoolExecutor(jobs) as ex:
        results = list(ex.map(one, order))
    wall = time.time() - t0
    objs = [r["obj"] for r in results if r["rc"] == 0]
    return objs, results, wall


def archive(objs: list[Path], lib: Path) -> None:
    lib = private_destination(lib)
    tmp = private_destination(lib.with_suffix(".a.tmp"))
    if tmp.exists():
        tmp.unlink()
    ar = compiler_command(os.environ.get("AR", "ar"))
    objs = [p.resolve() for p in objs]
    subprocess.run([ar, "rcs", str(tmp)] + [str(o) for o in sorted(objs)],
                   cwd=ROOT, check=True)
    os.replace(tmp, lib)


# --------------------------------------------------------------------------
# M1 proof: real lifted Game.exe chains, native vs. Unicorn oracle
# --------------------------------------------------------------------------
#
# Each scenario is a list of guest calls run from a FRESH process state
# (image .data restored, scratch zeroed, main-thread stack/TEB per LOADER.md).
# The same list drives (a) a generated C harness linking libgame114b.a +
# dispatcher + runtime — lifted code, IAT calls through the dispatcher into
# registered native shims — and (b) a Unicorn run of the ORIGINAL x86 bytes
# with identical deterministic import behavior. Every output line (GPRs after
# each call, IAT thunk values, every changed byte of .data and the scratch
# region) must match. Independent semantic checks (expected time_t, MPQ
# crypt table / decryption from tools/mpq.py) run on top.

SCRATCH = 0x10000000               # LOADER.md free arena, 64 KiB
SCRATCH_SIZE = 0x10000
DET = {                             # deterministic import results
    "FILETIME": 133457760000000000,   # 2023-11-30 00:00:00 UTC
    "PID": 0x1234, "TID": 0x5678, "TICK": 0x00C0FFEE,
    "QPC": 0x000000ABCDEF0123,
}
DET_IMPORTS = {                     # name -> (stack dwords, C body)
    "GetSystemTimeAsFileTime": (1, "d2r_store32(c->mem, a[0], {lo}u, 0); "
                                   "d2r_store32(c->mem, a[0] + 4u, {hi}u, 0); "
                                   "return 0;"),
    "GetCurrentProcessId": (0, "return {pid}u;"),
    "GetCurrentThreadId": (0, "return {tid}u;"),
    "GetTickCount": (0, "return {tick}u;"),
    "QueryPerformanceCounter": (1, "d2r_store32(c->mem, a[0], {qlo}u, 0); "
                                   "d2r_store32(c->mem, a[0] + 4u, {qhi}u, 0); "
                                   "return 1;"),
}
MPQ_KEY = 0xC3AF3770                # HashString("(hash table)", 3)


def proof_scenarios() -> list[dict]:
    plain = bytes(range(0x40))
    return [
        {"name": "crt_security_init_cookie",
         "why": "CRT entry's first call (BOOT.md §1): 5 KERNEL32 imports "
                "through the IAT, xor-folds them into the /GS cookie global",
         "calls": [{"entry": 0x68E662}]},
        {"name": "crt_time",
         "why": "time(&t): GetSystemTimeAsFileTime via IAT, then the lifted "
                "64-bit division helper -> time_t in EDX:EAX and *t",
         "calls": [{"entry": 0x687F96, "args": [SCRATCH]}]},
        {"name": "storm_crypt_table_then_decrypt",
         "why": "Storm: build the 0x500-dword MPQ crypt table at the global "
                "table pointer, then decrypt a buffer in place with it",
         "init": [(0x008799C8, (SCRATCH + 0x1000).to_bytes(4, "little")),
                  (SCRATCH + 0x100, plain)],
         "calls": [{"entry": 0x516D70},
                   {"entry": 0x516BC0, "regs": {"EAX": len(plain),
                                                 "EDX": SCRATCH + 0x100,
                                                 "ECX": MPQ_KEY}}]},
    ]


REG_ORDER = ["EAX", "ECX", "EDX", "EBX", "ESP", "EBP", "ESI", "EDI"]


def _cbytes(b: bytes) -> str:
    return ",".join(f"0x{x:02x}" for x in b)


def gen_proof_c(scen: list[dict]) -> str:
    ft, q = DET["FILETIME"], DET["QPC"]
    fmt = {"lo": ft & 0xFFFFFFFF, "hi": ft >> 32, "pid": DET["PID"],
           "tid": DET["TID"], "tick": DET["TICK"], "qlo": q & 0xFFFFFFFF,
           "qhi": q >> 32}
    L = ["/* Generated by tools/recomp/build_game.py --proof — do not edit.",
         "   M1 proof harness: real Game.exe + libgame114b.a + dispatcher. */",
         "#define _POSIX_C_SOURCE 200809L",
         '#include "d2r/dispatch.h"', '#include "d2r/pe_image.h"',
         "#include <stdio.h>", "#include <stdlib.h>", "#include <string.h>", "",
         "extern const d2r_target g_d2r_targets[];",
         "extern const uint32_t g_d2r_target_count;",
         "extern const d2r_import_contract g_d2r_import_contracts[];",
         "extern const uint32_t g_d2r_import_contract_count;", "",
         "#ifdef D2R_PROOF_OWN_TEB",
         "/* Deterministic proof doubles: these TEB accessors mirror",
         "   dispatch_test's fakes; this does not test production winshim. */",
         '#include "d2r/teb.h"',
         "static _Thread_local d2r_teb *g_teb;",
         "d2r_teb *d2r_teb_current(void) { return g_teb; }",
         "d2r_teb *d2r_teb_install(d2r_teb *t) { d2r_teb *p = g_teb; g_teb = t; return p; }",
         "#endif", ""]
    for name, (n, body) in DET_IMPORTS.items():
        L.append(f"static uint32_t det_{name}(d2r_cpu *c, const uint32_t *a) "
                 f"{{ (void)c; (void)a; {body.format(**fmt)} }}")
    L += ["", "static const char *g_scn = \"?\";",
          "static void trap(const char *what, uint32_t pc, void *u) {",
          "    (void)u; printf(\"TRAP %s %08x %s\\n\", g_scn, pc, what);",
          "    fflush(stdout); exit(3);", "}",
          "static void mtrap(const d2r_trap_info *t, void *u) {",
          "    (void)u; printf(\"TRAP %s %08x memory %s at %08x\\n\", g_scn,",
          "           t->pc, t->what ? t->what : \"?\", t->addr);",
          "    fflush(stdout); exit(3);", "}", ""]
    L += ["static void diff(const char *tag, const uint8_t *a, const uint8_t *b,",
          "                 uint32_t base, uint32_t n) {",
          "    for (uint32_t i = 0; i < n;) {",
          "        if (a[i] == b[i]) { i++; continue; }",
          "        uint32_t j = i;",
          "        while (j < n && j - i < 32 && a[j] != b[j]) j++;",
          "        printf(\"DIFF %s %08x \", tag, base + i);",
          "        for (uint32_t k = i; k < j; k++) printf(\"%02x\", b[k]);",
          "        printf(\"\\n\");", "        i = j;", "    }", "}", ""]
    L += ["int main(int argc, char **argv) {",
          "    if (argc < 2) { fprintf(stderr, \"usage: m1_proof Game.exe\\n\"); return 2; }",
          "    FILE *f = fopen(argv[1], \"rb\");",
          "    if (!f) { fprintf(stderr, \"FAIL no %s\\n\", argv[1]); return 2; }",
          "    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);",
          "    uint8_t *file = malloc((size_t)len);",
          "    if (!file || fread(file, 1, (size_t)len, f) != (size_t)len) return 2;",
          "    fclose(f);",
          "    d2r_cpu_set_trap(trap, NULL);",
          "    d2r_memory *mem = d2r_mem_reserve();",
          "    d2r_mem_set_trap(mem, mtrap, NULL);",
          "    d2r_pe_image *img;",
          "    if (d2r_pe_load(mem, file, (uint32_t)len, 0, &img)) {",
          "        printf(\"FAIL load: %s\\n\", d2r_pe_last_error()); return 1; }",
          "    d2r_dispatch_init(mem, g_d2r_targets, g_d2r_target_count);",
          "    d2r_dispatch_add_image(img);",
          "    d2r_dispatch_set_contracts(g_d2r_import_contracts, g_d2r_import_contract_count);"]
    for name, (n, _) in DET_IMPORTS.items():
        L.append(f'    d2r_register_shim("KERNEL32.dll", "{name}", det_{name}, '
                 f"{n}u, D2R_CONV_STDCALL);")
    L += ["    static d2r_cpu cpu;",
          "    if (d2r_thread_setup_main(&cpu, mem)) { printf(\"FAIL setup\\n\"); return 1; }",
          f"    d2r_mem_map(mem, {SCRATCH:#x}u, {SCRATCH_SIZE:#x}u, D2R_PROT_READ | D2R_PROT_WRITE);",
          "    /* snapshot every writable image section */",
          "    uint32_t wbase = 0, wend = 0;",
          "    for (uint32_t i = 0; i < d2r_pe_section_count(img); i++) {",
          "        const d2r_pe_section *s = d2r_pe_section_at(img, i);",
          "        if (!(s->prot & D2R_PROT_WRITE)) continue;",
          "        uint32_t a = d2r_pe_base(img) + s->rva, e = a + ((s->vsize + 0xFFFu) & ~0xFFFu);",
          "        if (!wbase || a < wbase) wbase = a;",
          "        if (e > wend) wend = e;",
          "    }",
          "    printf(\"DATA %08x %08x\\n\", wbase, wend);",
          "    uint8_t *snap = malloc(wend - wbase), *now = malloc(wend - wbase);",
          "    uint8_t *szero = calloc(1, " + f"{SCRATCH_SIZE:#x}" + "), *snow = malloc(" + f"{SCRATCH_SIZE:#x}" + ");",
          "    d2r_loadbuf(mem, wbase, snap, wend - wbase, 0);",
          "    uint32_t r[8];"]
    for imp in DET_IMPORTS:
        L.append(f'    for (uint32_t i = 0; i < d2r_pe_thunk_count(img); i++) '
                 f'{{ const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i); '
                 f'if (!strcmp(t->name, "{imp}")) printf("THUNK %08x %08x {imp}\\n", '
                 f"t->iat_slot, d2r_load32(mem, t->iat_slot, 0)); }}")
    for si, s in enumerate(scen):
        L.append(f'    g_scn = "{s["name"]}";')
        L.append("    d2r_storebuf(mem, wbase, snap, wend - wbase, 0);")
        L.append(f"    d2r_storebuf(mem, {SCRATCH:#x}u, szero, {SCRATCH_SIZE:#x}u, 0);")
        L.append("    d2r_thread_setup_main(&cpu, mem); /* idempotent maps */")
        for ii, (addr, data) in enumerate(s.get("init", [])):
            L.append(f"    {{ static const uint8_t b[] = {{{_cbytes(data)}}}; "
                     f"d2r_storebuf(mem, {addr:#x}u, b, sizeof b, 0); }}")
        for ci, call in enumerate(s["calls"]):
            for rn, rv in call.get("regs", {}).items():
                L.append(f"    d2r_reg_put(&cpu, D2R_REG_{rn}, 4, {rv:#x}u);")
            args = call.get("args", [])
            if args:
                L.append(f"    {{ static const uint32_t a[] = {{{', '.join(f'{x:#x}u' for x in args)}}}; "
                         f"(void)d2r_call_guest(&cpu, {call['entry']:#x}u, a, {len(args)}u); }}")
            else:
                L.append(f"    (void)d2r_call_guest(&cpu, {call['entry']:#x}u, NULL, 0);")
            L.append("    for (int i = 0; i < 8; i++) r[i] = (uint32_t)d2r_reg_get(&cpu, 4u * (uint32_t)i, 4);")
            L.append(f'    printf("REGS {s["name"]} {ci} EAX=%08x ECX=%08x EDX=%08x EBX=%08x '
                     f'EBP=%08x ESI=%08x EDI=%08x\\n", r[0], r[1], r[2], r[3], r[5], r[6], r[7]);')
        L.append("    d2r_loadbuf(mem, wbase, now, wend - wbase, 0);")
        L.append(f'    diff("{s["name"]}", snap, now, wbase, wend - wbase);')
        L.append(f"    d2r_loadbuf(mem, {SCRATCH:#x}u, snow, {SCRATCH_SIZE:#x}u, 0);")
        L.append(f'    diff("{s["name"]}", szero, snow, {SCRATCH:#x}u, {SCRATCH_SIZE:#x}u);')
    L += ["    d2r_dispatch_stats st = d2r_dispatch_get_stats();",
          "    fprintf(stderr, \"native: %llu shim calls, %llu unresolved\\n\",",
          "            (unsigned long long)st.shim_calls, (unsigned long long)st.unresolved);",
          "    printf(\"END\\n\");", "    return 0;", "}", ""]
    return "\n".join(L)


def oracle_run(image: Path, scen: list[dict], contracts: Path) -> str:
    """Unicorn run of the ORIGINAL x86 for the same scenarios (needs the
    `unicorn` module: run under build/venv/bin/python)."""
    import struct
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE, \
        UC_HOOK_MEM_UNMAPPED                          # noqa: F401
    from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_ECX,
                                   UC_X86_REG_EDX, UC_X86_REG_EBX,
                                   UC_X86_REG_ESP, UC_X86_REG_EBP,
                                   UC_X86_REG_ESI, UC_X86_REG_EDI,
                                   UC_X86_REG_EIP)
    R = {"EAX": UC_X86_REG_EAX, "ECX": UC_X86_REG_ECX, "EDX": UC_X86_REG_EDX,
         "EBX": UC_X86_REG_EBX, "ESP": UC_X86_REG_ESP, "EBP": UC_X86_REG_EBP,
         "ESI": UC_X86_REG_ESI, "EDI": UC_X86_REG_EDI}
    pe = PEImage.from_file(str(image))
    data = pe.data
    base = pe.image_base
    u32 = lambda b, o: struct.unpack_from("<I", b, o)[0]
    pe_off = u32(data, 0x3C)
    opt = pe_off + 24
    size_image = u32(data, opt + 56)
    size_hdrs = u32(data, opt + 60)
    nsec = struct.unpack_from("<H", data, pe_off + 6)[0]
    sect = opt + struct.unpack_from("<H", data, pe_off + 20)[0]
    img = bytearray(size_image)
    img[:size_hdrs] = data[:size_hdrs]
    wbase = wend = 0
    for i in range(nsec):
        o = sect + 40 * i
        vsize, rva, rsz, rptr, ch = struct.unpack_from("<IIII", data, o + 8) + \
            (u32(data, o + 36),)
        img[rva:rva + min(rsz, vsize or rsz)] = data[rptr:rptr + min(rsz, vsize or rsz)]
        if ch & 0x80000000:
            a, e = base + rva, base + rva + ((vsize + 0xFFF) & ~0xFFF)
            wbase = a if not wbase or a < wbase else wbase
            wend = max(wend, e)
    # imports: thunk n = 0xFFF00000 + 16n in descriptor/thunk order
    imp_rva = u32(data, opt + 104)
    thunks = {}
    slots = {}
    n = 0
    d = imp_rva
    while True:
        oft, _, _, name_rva, ft = struct.unpack_from("<IIIII", img, d)
        if not (oft or name_rva or ft):
            break
        dll = img[name_rva:img.index(b"\0", name_rva)].decode()
        src = oft or ft
        k = 0
        while True:
            v = u32(img, src + 4 * k)
            if not v:
                break
            if v & 0x80000000:
                ident = ("#", v & 0xFFFF)
            else:
                ident = img[v + 2:img.index(b"\0", v + 2)].decode()
            t = 0xFFF00000 + 16 * n
            thunks[t] = (dll, ident)
            slot = base + ft + 4 * k
            struct.pack_into("<I", img, ft + 4 * k, t)
            slots[ident if isinstance(ident, str) else str(ident)] = (slot, t)
            n += 1
            k += 1
        d += 20
    cdoc = json.loads(contracts.read_text())
    pops = {}
    for k in cdoc["contracts"]:
        key = (k["dll"].lower(), k.get("symbol") or ("#", k.get("ordinal")))
        pops[key] = k.get("stack_bytes") if k.get("calling_convention") == "stdcall" else 0
    ft, q = DET["FILETIME"], DET["QPC"]

    def det(name, uc, esp):
        arg = lambda i: struct.unpack("<I", uc.mem_read(esp + 4 + 4 * i, 4))[0]
        if name == "GetSystemTimeAsFileTime":
            uc.mem_write(arg(0), struct.pack("<Q", ft))
            return 0
        if name == "GetCurrentProcessId":
            return DET["PID"]
        if name == "GetCurrentThreadId":
            return DET["TID"]
        if name == "GetTickCount":
            return DET["TICK"]
        if name == "QueryPerformanceCounter":
            uc.mem_write(arg(0), struct.pack("<Q", q))
            return 1
        raise RuntimeError(f"oracle: import {name} not modelled")

    out = [f"DATA {wbase:08x} {wend:08x}"]
    for imp in DET_IMPORTS:
        slot, t = slots[imp]
        out.append(f"THUNK {slot:08x} {t:08x} {imp}")
    SENT = 0xFFFFFFF8
    for s in scen:
        uc = Uc(UC_ARCH_X86, UC_MODE_32)
        uc.mem_map(base, (size_image + 0xFFF) & ~0xFFF)
        uc.mem_write(base, bytes(img))
        uc.mem_map(0x00200000, 0x100000)
        uc.mem_map(0x7FFDE000, 0x2000)
        uc.mem_map(SCRATCH, SCRATCH_SIZE)
        uc.mem_map(0xFFF00000, 0x100000)       # thunk region + sentinel page
        uc.mem_write(0xFFF00000, b"\xc3" * 0x100000)
        teb = bytearray(0x1000)
        struct.pack_into("<IIIIIII", teb, 0, 0xFFFFFFFF, 0x00300000, 0x00200000,
                         0, 0, 0, 0x7FFDE000)
        struct.pack_into("<I", teb, 0x30, 0x7FFDF000)
        uc.mem_write(0x7FFDE000, bytes(teb))
        snap = bytes(uc.mem_read(wbase, wend - wbase))
        for addr, b in s.get("init", []):
            uc.mem_write(addr, b)
        state = {"err": None}

        def on_thunk(uc_, addr, size, user):
            if addr == SENT or addr not in thunks:
                return
            dll, ident = thunks[addr]
            esp = uc_.reg_read(UC_X86_REG_ESP)
            try:
                ret = det(ident, uc_, esp)
            except Exception as exc:                      # noqa: BLE001
                state["err"] = str(exc)
                uc_.emu_stop()
                return
            pop = pops.get((dll.lower(), ident))
            if pop is None:
                state["err"] = f"no contract for {dll}!{ident}"
                uc_.emu_stop()
                return
            uc_.reg_write(UC_X86_REG_EAX, ret)
            ra = struct.unpack("<I", uc_.mem_read(esp, 4))[0]
            uc_.reg_write(UC_X86_REG_ESP, esp + 4 + pop)
            uc_.reg_write(UC_X86_REG_EIP, ra)

        uc.hook_add(UC_HOOK_CODE, on_thunk, None, 0xFFF00000, 0xFFFFFFFF)
        for reg in R.values():
            uc.reg_write(reg, 0)
        for ci, call in enumerate(s["calls"]):
            esp = 0x002FF000
            for a in reversed(call.get("args", [])):
                esp -= 4
                uc.mem_write(esp, struct.pack("<I", a))
            esp -= 4
            uc.mem_write(esp, struct.pack("<I", SENT))
            uc.reg_write(UC_X86_REG_ESP, esp)
            for rn, rv in call.get("regs", {}).items():
                uc.reg_write(R[rn], rv)
            try:
                uc.emu_start(call["entry"], SENT, count=50_000_000)
            except Exception as exc:                      # noqa: BLE001
                out.append(f"TRAP {s['name']} {uc.reg_read(UC_X86_REG_EIP):08x} "
                           f"oracle {exc}")
                break
            if state["err"]:
                out.append(f"TRAP {s['name']} 00000000 oracle {state['err']}")
                break
            if uc.reg_read(UC_X86_REG_EIP) != SENT:
                out.append(f"TRAP {s['name']} {uc.reg_read(UC_X86_REG_EIP):08x} "
                           "oracle instruction limit reached before return")
                break
            r = {k: uc.reg_read(v) for k, v in R.items()}
            out.append(f"REGS {s['name']} {ci} EAX={r['EAX']:08x} ECX={r['ECX']:08x} "
                       f"EDX={r['EDX']:08x} EBX={r['EBX']:08x} EBP={r['EBP']:08x} "
                       f"ESI={r['ESI']:08x} EDI={r['EDI']:08x}")
            uc.reg_write(UC_X86_REG_ESP, 0x002FF000)
        now = bytes(uc.mem_read(wbase, wend - wbase))
        out += _py_diff(s["name"], snap, now, wbase)
        out += _py_diff(s["name"], bytes(SCRATCH_SIZE),
                        bytes(uc.mem_read(SCRATCH, SCRATCH_SIZE)), SCRATCH)
    out.append("END")
    return "\n".join(out) + "\n"


def _py_diff(tag: str, a: bytes, b: bytes, base: int) -> list[str]:
    out, i, n = [], 0, len(a)
    while i < n:
        if a[i] == b[i]:
            i += 1
            continue
        j = i
        while j < n and j - i < 32 and a[j] != b[j]:
            j += 1
        out.append(f"DIFF {tag} {base + i:08x} {b[i:j].hex()}")
        i = j
    return out


def semantic_checks(native: str) -> list[str]:
    """Independent expectations, not derived from either execution."""
    sys.path.insert(0, str(ROOT / "tools"))
    import mpq                                               # tools/mpq.py
    res = []
    mem: dict[int, int] = {}
    regs: dict[tuple, dict] = {}
    for line in native.splitlines():
        p = line.split()
        if p and p[0] == "DIFF" and p[1] == "storm_crypt_table_then_decrypt":
            a = int(p[2], 16)
            for k, byte in enumerate(bytes.fromhex(p[3])):
                mem[a + k] = byte
        if p and p[0] == "REGS":
            regs[(p[1], int(p[2]))] = dict(kv.split("=") for kv in p[3:])
    want_t = (DET["FILETIME"] - 116444736000000000) // 10_000_000
    got = regs.get(("crt_time", 0), {})
    got_t = int(got.get("EDX", "0"), 16) << 32 | int(got.get("EAX", "0"), 16)
    res.append(("time(): EDX:EAX == (FILETIME - 1601->1970) / 1e7 = "
                f"{want_t}", got_t == want_t))
    table = mpq.crypt_table()
    tab = bytes(mem.get(SCRATCH + 0x1000 + i, 0) for i in range(0x1400))
    res.append(("Storm crypt table (0x500 dwords) == tools/mpq.py crypt_table()",
                tab == b"".join(x.to_bytes(4, "little") for x in table)))
    plain = bytes(range(0x40))
    dec = b"".join(w.to_bytes(4, "little")
                   for w in mpq.decrypt_words(plain, MPQ_KEY))
    buf = bytes(mem.get(SCRATCH + 0x100 + i, plain[i]) for i in range(0x40))
    res.append(("Storm decrypt(buf, key) == tools/mpq.py decrypt_words()",
                buf == dec))
    return [f"{'PASS' if ok else 'FAIL'}  {what}" for what, ok in res]


def run_proof(cc: str, outdir: Path, lib: Path, image: Path) -> int:
    outdir = private_destination(outdir)
    lib, image = lib.resolve(), image.resolve()
    names = ("m1_proof.c", "m1_proof", "m1_native.txt", "m1_oracle.txt",
             "m1_scenarios.json", "proof_report.json")
    validate_destinations(outdir / n for n in names)
    outdir.mkdir(parents=True, exist_ok=True)
    report = {"status": "fail", "scope": "three selected lifted function chains",
              "shim_mode": "deterministic import and TEB test doubles",
              "excludes": ["production Winshim fidelity", "CRT-to-menu boot",
                           "ESP, flags, x87/SSE state, stack memory"],
              "deterministic_values": DET, "comparison": "not run"}

    def finish(ok: bool, reason: str) -> int:
        report.update(status="pass" if ok else "fail", reason=reason)
        write_if_changed(outdir / "proof_report.json", json.dumps(report, indent=1))
        print(f"proof: {'PASS' if ok else 'FAIL'} ({reason})")
        return 0 if ok else 1

    # Invalidate a previous pass before starting this attempt.
    write_if_changed(outdir / "proof_report.json", json.dumps(report, indent=1))
    try:
        if (outdir / "excel_routing.json").exists():
            return finish(False, "Excel wrapper/fallback proof integration is unsupported")
        require_files((lib, image, CONTRACTS))
        venv_py = ROOT / "build/venv/bin/python"
        require_files((venv_py,))
        identity = compiler_identity(cc)
        cc = identity["command"]
        scen = proof_scenarios()
        csrc, exe = outdir / "m1_proof.c", outdir / "m1_proof"
        write_if_changed(csrc, gen_proof_c(scen))
        runtime = [ROOT / "runtime/src" / n for n in
                   ("dispatch.c", "cpu.c", "address_space.c", "pe_image.c")]
        flags = ["-std=c11", "-O1", "-g", "-fno-strict-aliasing", "-Wall",
                 "-Wextra", "-DD2R_PROOF_OWN_TEB"]
        report["provenance"] = {
            "inputs": file_provenance([lib, image, CONTRACTS]),
            "sources": file_provenance([Path(__file__), HERE / "pcodelift.py",
                        csrc, *runtime,
                        *sorted((ROOT / "runtime/include/d2r").glob("*.h"))]),
            "compiler": identity, "flags": flags,
            "oracle_python": str(venv_py.resolve()),
        }
        link = subprocess.run([cc, *flags, "-I", str(ROOT / "runtime/include"),
                 str(csrc), *map(str, runtime), str(lib), "-lm", "-lpthread",
                 "-o", str(exe)], cwd=ROOT, capture_output=True, text=True)
        report["link_rc"] = link.returncode
        if link.returncode:
            print(link.stderr[-3000:])
            return finish(False, "native proof harness did not link")
        run = subprocess.run([str(exe), str(image)], cwd=ROOT, capture_output=True,
                             text=True, timeout=300)
        native = run.stdout
        report["native_rc"] = run.returncode
        write_if_changed(outdir / "m1_native.txt", native)
        print(f"proof: native rc {run.returncode}; {run.stderr.strip()}")
        if run.returncode or not complete_proof_output(native, scen):
            return finish(False, "native proof failed or output was incomplete")
        spec = outdir / "m1_scenarios.json"
        write_if_changed(spec, json.dumps([{**s, "init": [(a, b.hex()) for a, b in
                                         s.get("init", [])]} for s in scen]))
        oracle_run_result = subprocess.run([str(venv_py), str(Path(__file__).resolve()),
                          "--oracle-run", str(spec), "--image", str(image)],
                          cwd=ROOT, capture_output=True, text=True, timeout=600)
        oracle = oracle_run_result.stdout
        report["oracle_rc"] = oracle_run_result.returncode
        write_if_changed(outdir / "m1_oracle.txt", oracle)
        if oracle_run_result.returncode or not complete_proof_output(oracle, scen):
            print(oracle_run_result.stderr[-800:])
            return finish(False, "Unicorn oracle failed or output was incomplete")
        nl, ol = native.splitlines(), oracle.splitlines()
        same = nl == ol
        report.update(comparison="equal" if same else "different", lines=len(nl),
                      outputs=file_provenance([outdir / "m1_native.txt",
                                               outdir / "m1_oracle.txt"]))
        print(f"{'PASS' if same else 'FAIL'}  native output == Unicorn oracle "
              f"({len(nl)} lines: printed GPRs and changed image/scratch bytes)")
        if not same:
            import difflib
            for d in list(difflib.unified_diff(ol, nl, "oracle", "native",
                                               lineterm="", n=0))[:40]:
                print("    " + d)
        checks = semantic_checks(native)
        report["semantic_checks"] = checks
        for line in checks:
            print(line)
        ok = same and len(checks) == 3 and all(s.startswith("PASS") for s in checks)
        return finish(ok, "comparison and semantic checks completed")
    except (OSError, ValueError, KeyError, IndexError, subprocess.SubprocessError) as exc:
        return finish(False, str(exc))


def complete_proof_output(output: str, scen: list[dict]) -> bool:
    lines = output.splitlines()
    if (not lines or not lines[0].startswith("DATA ") or lines[-1] != "END"
            or lines.count("END") != 1
            or any(s.startswith(("TRAP", "FAIL", "SKIP")) for s in lines)):
        return False
    expected = [(s["name"], str(i)) for s in scen for i in range(len(s["calls"]))]
    actual = [(p[1], p[2]) for s in lines if (p := s.split()) and p[0] == "REGS"
              and len(p) == 10]
    thunks = [p[3] for s in lines if (p := s.split()) and p[0] == "THUNK"
              and len(p) == 4]
    return actual == expected and thunks == list(DET_IMPORTS)


# --------------------------------------------------------------------------
# report
# --------------------------------------------------------------------------

def cross_body_census(module, reader, thunks: dict) -> dict:
    """Out-of-body direct destinations (pcodelift compute_alt_entries):
    alt entries get lifted entries; the rest is classified as a synthesized
    thunk, int3/NOP padding (a "noreturn" call really does not return) or
    code without exported P-code (still a loud dispatcher trap)."""
    unowned = {"thunk": [], "padding": [], "code": []}
    for t, refs in sorted(module.unowned_targets.items()):
        b = reader(t, 1) or b""
        kind = ("thunk" if t in thunks else
                "padding" if b and b[0] in (0xCC, 0x90) else "code")
        unowned[kind].append({"va": f"{t:#010x}", "refs": [
            {"kind": k, "from": f"{src:#010x}", "function": f"{fn:#010x}"}
            for k, src, fn in refs[:4]], "nrefs": len(refs)})
    rep = {"alt_entries": [{"va": f"{a:#010x}", "owner": f"{o:#010x}"}
                           for a, o in sorted(module.alt_owner.items())],
           "unowned": unowned}
    print(f"cross-body: {len(module.alt_owner)} alt entries; unowned "
          f"targets: {len(unowned['thunk'])} thunk, "
          f"{len(unowned['padding'])} padding, {len(unowned['code'])} "
          f"code without P-code")
    return rep


def summarize(stats: list[dict], thunks: dict, results: list[dict],
              wall: float, outdir: Path, lift_s: float,
              provenance: dict | None = None,
              cross: dict | None = None) -> dict:
    tot = Counter()
    reasons = Counter()
    fn_reasons = Counter()
    hist = Counter()
    fallouts = 0
    for s in stats:
        for k in ("ops", "lifted", "hooked", "trapped"):
            tot[k] += s[k]
        for r, n in s["trap_reasons"].items():
            reasons[r] += n
            fn_reasons[r] += 1
        fallouts += len(s["fallouts"])
        hist.update(s["hist"])
    errors = [r for r in results if r["rc"] != 0]
    warned = [r for r in results if r["rc"] == 0 and r["stderr"].strip()]
    nwarn = sum(r["stderr"].count("warning:") for r in results)
    cpu_s = sum(r["seconds"] for r in results)
    rep = {
        "status": "compile-failed" if errors else ("compiled" if results else "lifted"),
        "provenance": provenance or {},
        "functions": len(stats), "thunks": len(thunks),
        "ops": tot["ops"], "lifted": tot["lifted"], "hooked": tot["hooked"],
        "trapped": tot["trapped"],
        "functions_with_traps": sum(1 for s in stats if s["trapped"]),
        "trap_reasons": dict(reasons.most_common()),
        "trap_reason_functions": dict(fn_reasons.most_common()),
        "fallout_edges": fallouts,
        "cross_body": cross or {},
        "tus": len(results),
        "compiled": sum(1 for r in results if not r["cached"]),
        "compile_errors": len(errors), "warnings": nwarn,
        "tus_with_warnings": len(warned),
        "compile_wall_s": round(wall, 1), "compile_cpu_s": round(cpu_s, 1),
        "slowest_tus": sorted(({"src": r["src"], "s": round(r["seconds"], 1)}
                               for r in results), key=lambda r: -r["s"])[:5],
        "lift_wall_s": round(lift_s, 1),
        "opcode_histogram": dict(sorted(hist.items())),
        "per_function": [{k: v for k, v in s.items() if k != "hist"}
                         for s in stats if s["trapped"] or s["fallouts"]],
    }
    write_if_changed(outdir / "build_report.json", json.dumps(rep, indent=1))
    pct = 100.0 * tot["lifted"] / tot["ops"] if tot["ops"] else 100.0
    print(f"coverage: {tot['lifted']}/{tot['ops']} ops lifted ({pct:.3f}%), "
          f"{tot['hooked']} hooked, {tot['trapped']} trapped in "
          f"{rep['functions_with_traps']} functions")
    if reasons:
        print("trap reasons: " + ", ".join(f"{k}={v}"
                                           for k, v in reasons.most_common(8)))
    print(f"fall-through edges leaving a body: {fallouts}")
    print(f"compile: {len(results)} TUs ({rep['compiled']} rebuilt), "
          f"{len(errors)} errors, {nwarn} warnings, wall {wall:.1f}s, "
          f"cpu {cpu_s:.1f}s")
    for r in errors[:5]:
        print(f"--- {r['src']} (rc {r['rc']}):\n{r['stderr'][-1500:]}")
    for r in warned[:3]:
        print(f"--- warnings in {r['src']}:\n{r['stderr'][-1000:]}")
    return rep


def _main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--pcode", type=Path, default=None,
                    help="P-code JSONL (default: canonical build/ghidra "
                         "export, else build/boot/seeded_pcode.jsonl)")
    ap.add_argument("--meta", type=Path, default=None)
    ap.add_argument("--supplement", type=Path, action="append", default=None,
                    help="extra P-code JSONL adding code the export never "
                         "covered (repeatable; default with the canonical "
                         "export: build/ghidra/game114b_gaps.jsonl if present)")
    ap.add_argument("--no-supplement", action="store_true")
    ap.add_argument("--supplement-manifest", type=Path,
                    help="hash-pinned complete supplement list with image identity "
                         "and recovery provenance (no implicit gaps)")
    ap.add_argument("--image", type=Path, default=DEF_IMAGE)
    ap.add_argument("--out", type=Path, default=DEF_OUT)
    ap.add_argument("--libname", default=LIBNAME,
                    help=f"output archive filename inside --out (default: {LIBNAME})")
    ap.add_argument("--image-name", default="game",
                    help="link-visible names of the image being built "
                         "(pcodelift.image_symbols): 'game' is Game.exe's "
                         "historical set; a second translated image (e.g. "
                         "checkrev) gets its own g_d2r_<name>_* tables and "
                         "<name>_protos.h (default: %(default)s)")
    ap.add_argument("--per-tu", type=int, default=200)
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--opt", default="-O1")
    ap.add_argument("--lift-only", action="store_true")
    ap.add_argument("--relocs", type=Path, default=None,
                    help="optional relocation JSON for a VirtualAlloc-relocated module")
    ap.add_argument("--excel-wrapper-source", type=Path,
                    help="W76 image-pinned Excel routing candidate; requires --lift-only; "
                         "external d2r_excel_game_compile implementation, no runtime admission")
    ap.add_argument("--guest-hook", type=parse_guest_hook, action="append", default=[],
                    metavar="HEXADDR",
                    help="lifted function entry the host may answer through "
                         "d2r_guest_hook_set (repeatable); unset hooks run the lifted body")
    ap.add_argument("--cooperative-certificates", action="store_true",
                    help="require fresh versioned certificates for every generated target")
    ap.add_argument("--cooperative-native-audits", type=Path,
                    help="explicit ABI-1 hash-pinned native thunk audit declarations")
    ap.add_argument("--proof", action="store_true",
                    help="build + run the M1 proof harness after the lib")
    ap.add_argument("--proof-only", action="store_true",
                    help="skip lift/compile; reuse build/game/libgame114b.a")
    ap.add_argument("--oracle-run", type=Path, help=argparse.SUPPRESS)
    a = ap.parse_args(argv)
    if a.excel_wrapper_source is not None and (
            not a.lift_only or a.proof or a.proof_only or a.oracle_run
            or a.cooperative_certificates or a.cooperative_native_audits
            or a.supplement_manifest):
        ap.error("Excel routing is lift-only; proof, cooperative certificates/audits and "
                 "supplement manifests need wrapper/fallback closure integration")
    if a.cooperative_native_audits and not a.cooperative_certificates:
        ap.error("--cooperative-native-audits requires --cooperative-certificates")
    if a.guest_hook and (a.cooperative_certificates or a.excel_wrapper_source is not None
                         or a.proof_only or a.oracle_run):
        ap.error("--guest-hook needs a plain lift: no cooperative certificates, "
                 "Excel routing, --proof-only or --oracle-run")
    if a.cooperative_certificates and (a.proof or a.proof_only or a.oracle_run):
        ap.error("cooperative certificates cannot reuse legacy proof/objects")
    if a.jobs < 1 or a.per_tu < 1:
        ap.error("--jobs and --per-tu must be positive")
    if (not a.libname or Path(a.libname).name != a.libname
            or "/" in a.libname or "\\" in a.libname
            or a.libname in (".", "..") or not a.libname.endswith(".a")):
        ap.error("--libname must be a plain .a filename")
    if a.lift_only and (a.proof or a.proof_only):
        ap.error("--lift-only cannot be combined with --proof or --proof-only")
    try:
        names = pl.image_symbols(a.image_name)
    except ValueError as exc:
        ap.error(f"--image-name: {exc}")
    if names.name != "game" and (a.proof or a.proof_only or a.oracle_run
                                 or a.excel_wrapper_source is not None):
        ap.error("--image-name other than 'game' cannot be combined with "
                 "--proof, --proof-only or --excel-wrapper-source: the M1 "
                 "proof and the Excel routing are Game.exe's")
    if a.supplement_manifest and (a.supplement is not None or a.no_supplement
                                  or a.proof_only or a.oracle_run):
        ap.error("--supplement-manifest cannot be combined with --supplement, "
                 "--no-supplement, --proof-only or --oracle-run")
    a.image = a.image.resolve()
    if a.excel_wrapper_source is not None:
        a.excel_wrapper_source = a.excel_wrapper_source.resolve()
        require_files((a.image, a.excel_wrapper_source))
        if file_sha256(a.image) != EXCEL_IMAGE_SHA256:
            raise ValueError("Excel routing requires the exact W76 1.14b image SHA256")
    if a.oracle_run:                     # internal: runs under build/venv
        a.oracle_run = a.oracle_run.resolve()
        require_files((a.oracle_run, a.image, CONTRACTS))
        scen = json.loads(a.oracle_run.read_text())
        for sc in scen:
            sc["init"] = [(x, bytes.fromhex(h)) for x, h in sc.get("init", [])]
        sys.stdout.write(oracle_run(a.image, scen, CONTRACTS))
        return 0
    a.out = private_destination(a.out)
    if (a.out / "excel_routing.json").exists():
        raise ValueError("cannot reuse an Excel routing output directory for build/proof")
    validate_destinations(a.out / n for n in
                          ("src", "obj", a.libname, f"{a.libname}.tmp",
                           "build_report.json", "proof_report.json"))
    if a.proof_only:
        lib = a.out / a.libname
        return run_proof(find_cc(), a.out, lib, a.image)
    if a.pcode is None:
        a.pcode = CANON_PCODE if CANON_PCODE.exists() else SEEDED_PCODE
    a.pcode = a.pcode.resolve()
    if a.meta is None:
        if a.pcode == CANON_PCODE.resolve():
            a.meta = CANON_META
        elif a.pcode == SEEDED_PCODE.resolve():
            a.meta = SEEDED_META
        else:
            raise ValueError("--meta is required with a custom --pcode")
    a.meta = a.meta.resolve()
    if a.no_supplement or a.supplement_manifest:
        a.supplement = []
    elif a.supplement is None:
        a.supplement = [CANON_GAPS] if (a.pcode == CANON_PCODE.resolve()
                                        and CANON_GAPS.exists()) else []
    a.supplement = [p.resolve() for p in a.supplement]
    if a.relocs is not None:
        a.relocs = a.relocs.resolve()
    extra_in = ([a.relocs] if a.relocs is not None else [])
    require_files((a.pcode, a.meta, a.image, CONTRACTS, *a.supplement, *extra_in))
    provenance = {"inputs": file_provenance([a.pcode, a.meta, a.image, CONTRACTS,
                                             *a.supplement, *extra_in]),
                  "tools": file_provenance([Path(__file__), HERE / "pcodelift.py"]),
                  "per_tu": a.per_tu}
    a.out.mkdir(parents=True, exist_ok=True)
    if a.supplement_manifest:
        (module, pe, reader, meta_doc), manifest_provenance = load_manifest_inputs(
            a.supplement_manifest.absolute(), a.pcode, a.meta, a.image, a.out)
        provenance["inputs"] = manifest_provenance["inputs"] + file_provenance([CONTRACTS, *extra_in])
        provenance["supplement_manifest"] = manifest_provenance
    else:
        module, pe, reader, meta_doc = load_inputs(a.pcode, a.meta, a.image,
                                                   a.supplement)
    if a.relocs is not None:
        module.load_relocs(a.relocs)
    module.cooperative_exit = a.cooperative_certificates
    thunks = synthesize_thunks(module, reader, meta_doc)
    cross = cross_body_census(module, reader, thunks)
    t0 = time.time()
    sources, stats = lift_all(module, thunks, a.out, a.per_tu, a.jobs,
                              a.cooperative_native_audits,
                              excel_wrapper=a.excel_wrapper_source, image=a.image,
                              libname=a.libname, guest_hooks=a.guest_hook,
                              names=names)
    if names.name != "game":
        # what a host links and merges for a second image (ADR-004)
        provenance["image"] = {
            "name": names.name, "proto_header": names.proto_header,
            "symbols": {k: v for k, v in names._asdict().items()
                        if k != "name"}}
    if a.guest_hook:
        provenance["guest_hooks"] = [f"{e:#010x}" for e in sorted(set(a.guest_hook))]
    if a.excel_wrapper_source is not None:
        provenance["excel_routing"] = file_provenance([a.out / "excel_routing.json"])[0]
    if a.cooperative_certificates:
        provenance["cooperative_certificates"] = file_provenance(
            [a.out / "cooperative_certificates.json"])[0]
    lift_s = time.time() - t0
    if a.lift_only:
        summarize(stats, thunks, [], 0.0, a.out, lift_s, provenance, cross)
        return 0
    cc = find_cc()
    flags = [f if f != "-O1" else a.opt for f in CFLAGS]
    identity = compiler_identity(cc)
    provenance.update(compiler=identity, flags=flags)
    objs, results, wall = compile_all(cc, sources, a.out, flags, a.jobs, identity)
    rep = summarize(stats, thunks, results, wall, a.out, lift_s, provenance,
                    cross)
    if rep["compile_errors"]:
        print("FAIL: compile errors; library not archived")
        return 1
    lib = a.out / a.libname
    archive(objs, lib)
    rep.update(status="archived", library=file_provenance([lib])[0])
    write_if_changed(a.out / "build_report.json", json.dumps(rep, indent=1))
    print(f"archive: {lib.relative_to(ROOT)} "
          f"({lib.stat().st_size / 1e6:.1f} MB, {len(objs)} objects)")
    if a.proof:
        rc = run_proof(cc, a.out, lib, a.image)
        rep.update(status="proved" if rc == 0 else "proof-failed",
                   proof=file_provenance([a.out / "proof_report.json"])[0])
        write_if_changed(a.out / "build_report.json", json.dumps(rep, indent=1))
        return rc
    return 0


def main(argv=None) -> int:
    try:
        return _main(argv)
    except (OSError, ValueError, pl.LiftError, subprocess.SubprocessError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
