#!/usr/bin/env python3
"""Bounded source census for the enlarged d2r_cine_bink_metadata struct.

The native Bink-only metadata result grew from 12 to 20 bytes (rate_num and
rate_den appended; see docs/fleet/CINE_RATE.md). It is a host-side source
contract, not a stable binary ABI: every translation unit naming the type or
the getter must be recompiled from the same header, or an old 12-byte caller
object would be overwritten with 20 bytes by the new getter.

This tool enforces a reproducible census contract, deliberately NOT a global
grep gate:

1. Header shape: platform/host/cine.h must define exactly the expected
   five uint32_t fields in order, the three validity bits (1, 2, 4) and the
   getter prototype. The implied source layout is size 20, align 4, offsets
   0/4/8/12/16.
2. Census manifest: only a bounded scan (platform/, runtime/, tests/,
   tools/ code files) looks for the struct tokens. Every file referencing
   them must be registered in CENSUS below; every registered referencing
   file must still reference them. Unknown or stale entries fail with an
   actionable message.
3. Initializer policy: designated initializers are always fine. Positional
   initializers must be either exactly {0} (placeholder; warned because
   mode 0 is a known mode, not the contract unknown UINT32_MAX) or exactly
   the full field count. Partial positional initializers (2..n-1 fields)
   fail — they are how appended fields get silently mis-set.
4. sizeof/memset policy: memset over the struct must use sizeof (no
   hardcoded byte counts), and any sizeof(TYPE) == N assertion must
   assert the current size, never a stale one.
5. Vendor facts separation: the native symbol names must never appear in
   metadata/abi/*.json — those files record Blizzard binary facts, and this
   struct is authored, not recovered.

With --compile (used by tests/astra_wave32/test_cine_metadata_callers.py),
the tool additionally compiles and runs a tiny probe for each available
compiler and checks the real size/align/offsets against the parsed model.

Python stdlib only. Run: python3 tools/check_cine_metadata_callers.py
"""
from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
import time
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER_REL = "platform/host/cine.h"
TYPE = "d2r_cine_bink_metadata"
GETTER = "d2r_cine_get_bink_metadata"
MEMBER = "bink_metadata"
TOKENS = (TYPE, GETTER, "D2R_CINE_BINK_")

# Source-level layout model of the current 20-byte struct.
EXPECTED_FIELDS = [("uint32_t", "valid"),
                   ("uint32_t", "total_frames"),
                   ("uint32_t", "header_dimension_mode"),
                   ("uint32_t", "rate_num"),
                   ("uint32_t", "rate_den")]
EXPECTED_SIZE = 20
EXPECTED_ALIGN = 4
EXPECTED_OFFSETS = (0, 4, 8, 12, 16)
BIT_ENUM = {"D2R_CINE_BINK_EXACT_TOTAL_FRAMES": 1,
            "D2R_CINE_BINK_HEADER_MODE_VERIFIED": 2,
            "D2R_CINE_BINK_EXACT_RATE": 4}

# Bounded scan roots (code only; docs/build/priv are never scanned).
SCAN_ROOTS = ("platform", "runtime", "tests", "tools")
SCAN_SUFFIXES = (".c", ".h", ".py")
SCAN_SKIP = ("__pycache__",)

# The census manifest. role: definition / implementation / consumer /
# test / stub / review-fixture. refs=True files must contain a token.
CENSUS = {
    "platform/host/cine.h": ("definition", True),
    "platform/host/cine_ffmpeg.c": ("implementation", True),
    "platform/host/cine_decoder_bridge.c": ("consumer", True),
    "tests/astra_wave28/cine_metadata_query_test.c": ("test", True),
    "tests/astra_wave31/cine_rate_test.c": ("test", True),
    "tests/astra_wave31/cine_decoder_bridge_test.c": ("stub", True),
    "tests/astra_wave32/cine_rate_review_test.c": ("review-fixture", True),
    "tests/astra_wave21/public_header_verify.py": ("test", True),
    "tests/astra_wave34/cine_playback_binding_test.c": ("stub", True),
    "tests/astra_wave37/cine_playback_provider_test.c": ("stub", True),
    "tests/astra_wave39/cine_surface_provider_bridge_test.c": ("stub", True),
    "tests/astra_wave40/cine_graphics_lock_test.c": ("stub", True),
    "tests/astra_wave42/cine_full_chain_test.c": ("stub", True),
    "tests/astra_wave50/cine_install_test.c": ("stub", True),
    "tools/check_cine_metadata_callers.py": ("checker", True),
    "tests/astra_wave32/test_cine_metadata_callers.py": ("test", True),
}

# metadata/abi/*.json record Blizzard binary facts only. The authored
# native result struct must never be recorded there as vendor ABI.
VENDOR_JSON_DIR = "metadata/abi"

# File that may hold the {0} placeholder initializer (getter overwrites it
# before any field is read; documented in docs/fleet/CINE_METADATA_CALLERS.md).
PLACEHOLDER_OK = ("platform/host/cine_decoder_bridge.c",
                  "tests/astra_wave31/cine_decoder_bridge_test.c")

PROBE_BODY = """#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include "cine.h"

_Static_assert(sizeof({type}) == {size}, "size drift: rebuild native callers");
_Static_assert(_Alignof({type}) == {align}, "alignment drift");
{static_offsets}
int main(void) {{
    printf("{{\\"sizeof\\": %zu, \\"alignof\\": %zu, \\"offsets\\": [%zu, %zu, %zu, %zu, %zu]}}\\n",
           sizeof({type}), _Alignof({type}),
           offsetof({type}, {f0}), offsetof({type}, {f1}),
           offsetof({type}, {f2}), offsetof({type}, {f3}),
           offsetof({type}, {f4}));
    return 0;
}}
"""


def _keep_lines(match: "re.Match") -> str:
    """Blank out the match but preserve its newlines (stable line numbers)."""
    return re.sub(r"[^\n]", " ", match.group(0))


def strip_c(text: str) -> str:
    """Remove comments and string/char literals from C source, keeping
    every newline so reported line numbers match the raw file."""
    text = re.sub(r"/\*.*?\*/", _keep_lines, text, flags=re.S)
    text = re.sub(r"//[^\n]*", _keep_lines, text)
    text = re.sub(r'"(\\.|[^"\\])*"', _keep_lines, text)
    text = re.sub(r"'(\\.|[^'\\])*'", _keep_lines, text)
    return text


def line_of(text: str, pos: int) -> int:
    return text.count("\n", 0, pos) + 1


def match_paren(text: str, open_pos: int) -> int:
    """Index of the paren matching text[open_pos] == '(', or -1."""
    depth = 0
    for i in range(open_pos, len(text)):
        if text[i] == "(":
            depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0:
                return i
    return -1


def match_brace(text: str, open_pos: int) -> int:
    """Index of the brace matching text[open_pos] == '{', or -1."""
    depth = 0
    for i in range(open_pos, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return i
    return -1


def split_top_level(text: str):
    """Split initializer body on commas outside braces/brackets/parens."""
    parts, depth, cur = [], 0, []
    for ch in text:
        if ch in "{[(":
            depth += 1
        elif ch in "}])":
            depth -= 1
        if ch == "," and depth == 0:
            parts.append("".join(cur))
            cur = []
        else:
            cur.append(ch)
    if cur or parts:
        parts.append("".join(cur))
    return parts


def parse_header(text: str, findings):
    """Extract the typedef block; return list of (ctype, name) or None."""
    code = strip_c(text)
    m = re.search(r"typedef\s+struct\s+" + TYPE + r"\s*\{(.*?)\}\s*" +
                  TYPE + r"\s*;", code, re.S)
    if not m:
        findings.append(("error", HEADER_REL, 0,
                         "typedef struct " + TYPE + " {...} not found"))
        return None
    fields = []
    for decl in m.group(1).split(";"):
        decl = decl.strip()
        if not decl:
            continue
        pm = re.match(r"([A-Za-z_]\w*(?:\s+[A-Za-z_]\w*)*)\s+(.+)",
                      decl, re.S)
        if not pm:
            findings.append(("error", HEADER_REL, 0,
                             "unparsed field declaration: %r" % decl))
            continue
        ctype = " ".join(pm.group(1).split())
        for name in pm.group(2).split(","):
            fields.append((ctype, name.strip()))
    return fields


def check_header(text: str, findings) -> None:
    fields = parse_header(text, findings)
    if fields is None:
        return
    if fields != EXPECTED_FIELDS:
        findings.append((
            "error", HEADER_REL, 0,
            "field model drift: got %r, expected %r "
            "(update the census tool and recompile all callers)"
            % (fields, EXPECTED_FIELDS)))
    code = strip_c(text)
    for name, val in BIT_ENUM.items():
        if not re.search(r"\b%s\s*=\s*%du?\b" % (name, val), code):
            findings.append(("error", HEADER_REL, 0,
                             "validity bit %s = %d not found" % (name, val)))
    if not re.search(r"\bint\s+%s\s*\(\s*const\s+d2r_cine\s*\*\s*\w*\s*,\s*" % GETTER
                     + TYPE + r"\s*\*\s*\w*\s*\)\s*;", code):
        findings.append(("error", HEADER_REL, 0,
                         "getter prototype for %s not found" % GETTER))


def check_initializers(rel: str, code: str, findings) -> None:
    """Enforce the positional/designated initializer policy."""
    seen = set()
    patterns = [
        r"\(\s*" + TYPE + r"\s*\)\s*\{",                       # cast compound
        r"\b" + TYPE + r"\s+[A-Za-z_]\w*\s*=\s*\{",            # declaration
    ]
    for pat in patterns:
        for m in re.finditer(pat, code):
            open_pos = m.end() - 1
            close = match_brace(code, open_pos)
            if close < 0:
                findings.append(("error", rel, line_of(code, m.start()),
                                 "unterminated initializer for " + TYPE))
                continue
            body = code[open_pos + 1:close]
            key = (line_of(code, m.start()), body.strip())
            if key in seen:
                continue
            seen.add(key)
            parts = split_top_level(body)
            names = []
            if parts and any(p.strip() for p in parts):
                designated = all(
                    re.match(r"\s*\.\s*[A-Za-z_]\w*\s*=", p) for p in parts)
                if designated:
                    names = [re.match(r"\s*\.\s*([A-Za-z_]\w*)", p).group(1)
                             for p in parts]
                    known = {n for _, n in EXPECTED_FIELDS}
                    unknown = set(names) - known
                    if unknown:
                        findings.append((
                            "error", rel, key[0],
                            "designated initializer names stale fields %r "
                            "(current fields: %r)"
                            % (sorted(unknown),
                               [n for _, n in EXPECTED_FIELDS])))
                    else:
                        findings.append((
                            "info", rel, key[0],
                            "designated initializer: %r" % (names,)))
                    continue
                n = len([p for p in parts if p.strip()])
                if n == 1 and parts[0].strip() in ("0", ""):
                    if rel in PLACEHOLDER_OK:
                        findings.append((
                            "warn", rel, key[0],
                            "positional {0} placeholder: mode becomes 0 (a "
                            "known mode), not the contract unknown "
                            "UINT32_MAX; must be overwritten by %s before "
                            "any field is read" % GETTER))
                    else:
                        findings.append((
                            "error", rel, key[0],
                            "positional {0} on " + TYPE + " outside the "
                            "allowlisted placeholder files; reset must set "
                            "mode to UINT32_MAX (use designated "
                            ".header_dimension_mode = UINT32_MAX)"))
                elif n == len(EXPECTED_FIELDS):
                    findings.append((
                        "info", rel, key[0],
                        "full positional initializer (%d fields)" % n))
                else:
                    findings.append((
                        "error", rel, key[0],
                        "partial positional initializer (%d of %d fields) "
                        "silently zero-fills appended fields; use "
                        "designated initializers or all %d"
                        % (n, len(EXPECTED_FIELDS), len(EXPECTED_FIELDS))))


def check_sizeof_memset(rel: str, code: str, findings) -> None:
    """memset over the struct must use sizeof; size asserts must be current."""
    for m in re.finditer(r"\bmemset\s*\(", code):
        open_pos = m.end() - 1
        close = match_paren(code, open_pos)
        if close < 0:
            continue
        args = split_top_level(code[open_pos + 1:close])
        if len(args) == 3 and MEMBER in args[0]:
            size_arg = args[2].strip()
            if "sizeof" not in size_arg and re.fullmatch(r"\d+", size_arg):
                findings.append((
                    "error", rel, line_of(code, m.start()),
                    "memset over " + MEMBER + " hardcodes %s bytes; use "
                    "sizeof so the 12->20 growth cannot under-clear" % size_arg))
    for m in re.finditer(r"sizeof\s*\(\s*" + TYPE + r"\s*\)\s*==\s*(\d+)", code):
        if int(m.group(1)) != EXPECTED_SIZE:
            findings.append((
                "error", rel, line_of(code, m.start()),
                "stale size assertion sizeof(%s) == %s (current: %d)"
                % (TYPE, m.group(1), EXPECTED_SIZE)))
        else:
            findings.append(("info", rel, line_of(code, m.start()),
                             "size assertion sizeof(%s) == %d holds"
                             % (TYPE, EXPECTED_SIZE)))


def scan_files(root: Path):
    """Yield (relpath, text) for bounded code roots."""
    for base in SCAN_ROOTS:
        base_dir = root / base
        if not base_dir.is_dir():
            continue
        for path in sorted(base_dir.rglob("*")):
            if path.suffix not in SCAN_SUFFIXES:
                continue
            if any(part in SCAN_SKIP for part in path.parts):
                continue
            try:
                text = path.read_text(encoding="utf-8")
            except (UnicodeDecodeError, OSError):
                continue
            yield path.relative_to(root).as_posix(), text


def check_census(root: Path, findings) -> None:
    """Registered manifest must exactly match bounded-token reality."""
    found = {}
    for rel, text in scan_files(root):
        if rel.endswith((".c", ".h")):
            code = strip_c(text)
            hits = [(tok, line_of(code, m.start()))
                    for tok in TOKENS
                    for m in re.finditer(re.escape(tok), code)]
            if TYPE in code:
                check_initializers(rel, code, findings)
                check_sizeof_memset(rel, code, findings)
        else:
            # Python consumers keep the raw text: the symbols appear in
            # string literals/docstrings, which C stripping would erase.
            hits = [(tok, line_of(text, m.start()))
                    for tok in TOKENS
                    for m in re.finditer(re.escape(tok), text)]
        if hits:
            found[rel] = hits
    for rel in sorted(set(found) - set(CENSUS)):
        tok, line = found[rel][0]
        findings.append((
            "error", rel, line,
            "unregistered %s reference: add to CENSUS in "
            "tools/check_cine_metadata_callers.py and to "
            "docs/fleet/CINE_METADATA_CALLERS.md, or remove the reference"
            % tok.rstrip("_")))
    for rel, (_, must_ref) in sorted(CENSUS.items()):
        if must_ref and rel not in found:
            findings.append((
                "error", rel, 0,
                "stale census entry: registered file no longer references "
                "the struct; shrink CENSUS (and the doc census table)"))
    for rel, hits in sorted(found.items()):
        role = CENSUS.get(rel, ("unregistered", False))[0]
        for tok, line in hits:
            findings.append(("info", rel, line,
                             "census[%s]: %s" % (role, tok.rstrip("_"))))


def check_vendor_json(root: Path, findings) -> None:
    jdir = root / VENDOR_JSON_DIR
    if not jdir.is_dir():
        return
    for path in sorted(jdir.glob("*.json")):
        try:
            text = path.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError) as exc:
            findings.append(("error", path.relative_to(root).as_posix(), 0,
                             "unreadable vendor facts: %s" % exc))
            continue
        for tok in (TYPE, GETTER):
            if tok in text:
                findings.append((
                    "error", path.relative_to(root).as_posix(), 0,
                    "authored native symbol %s recorded as vendor ABI; "
                    "metadata/abi/*.json must hold Blizzard binary facts "
                    "only" % tok))


def header_model(root: Path, findings):
    """Parse the real header; return (fields, size, align, offsets) or None."""
    header = root / HEADER_REL
    try:
        text = header.read_text(encoding="utf-8")
    except OSError as exc:
        findings.append(("error", HEADER_REL, 0, "unreadable: %s" % exc))
        return None
    check_header(text, findings)
    fields = parse_header(text, findings)
    if fields is None:
        return None
    n = len(fields)
    size = EXPECTED_SIZE if fields == EXPECTED_FIELDS else None
    offsets = tuple(4 * i for i in range(n))
    return fields, size, EXPECTED_ALIGN, offsets


def compile_probe(root: Path, findings, compilers=("gcc", "clang"),
                  outbase: Path | None = None):
    """Compile and run a layout probe per compiler; verify the real layout."""
    model = header_model(root, findings)
    if model is None or model[1] is None:
        findings.append(("error", HEADER_REL, 0,
                         "compile probe skipped: header model drifted"))
        return None
    fields, size, align, offsets = model
    names = [n for _, n in fields] + ["?"] * 5
    statics = "\n".join(
        '_Static_assert(offsetof(%s, %s) == %d, "offset drift: %s");'
        % (TYPE, names[i], off, names[i])
        for i, off in enumerate(offsets) if names[i] != "?")
    body = PROBE_BODY.format(type=TYPE, size=size,
                             align=align, static_offsets=statics,
                             f0=names[0], f1=names[1], f2=names[2],
                             f3=names[3], f4=names[4])
    outdir = Path(outbase or (root / "build" / "w32-cine-callers")) / (
        "probe-%s-%s" % (time.strftime("%Y%m%d-%H%M%S"),
                         uuid.uuid4().hex[:8]))
    outdir.mkdir(parents=True, exist_ok=True)
    probe_c = outdir / "probe.c"
    probe_c.write_text(body, encoding="utf-8")
    results = {}
    for cc in compilers:
        if not shutil.which(cc):
            findings.append(("warn", "compile-probe", 0,
                             "%s not installed; lane skipped" % cc))
            continue
        exe = outdir / ("probe_%s" % cc)
        cmd = ["nice", "-n", "10", cc, "-std=c11", "-Wall", "-Wextra",
               "-Werror", "-I", str(root / "platform" / "host"),
               str(probe_c), "-o", str(exe)]
        proc = subprocess.run(cmd, capture_output=True, text=True)
        if proc.returncode != 0:
            findings.append(("error", "compile-probe", 0,
                             "%s failed: %s" % (cc, proc.stderr.strip())))
            continue
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        if run.returncode != 0:
            findings.append(("error", "compile-probe", 0,
                             "%s probe failed at runtime: %s"
                             % (cc, run.stderr.strip())))
            continue
        try:
            got = json.loads(run.stdout[run.stdout.index("{"):])
        except ValueError:
            findings.append(("error", "compile-probe", 0,
                             "%s probe printed unparsable output: %r"
                             % (cc, run.stdout)))
            continue
        want = {"sizeof": size, "alignof": align, "offsets": list(offsets)}
        if got != want:
            findings.append((
                "error", "compile-probe", 0,
                "%s layout %r disagrees with header model %r"
                % (cc, got, want)))
        else:
            findings.append((
                "info", "compile-probe", 0,
                "%s: sizeof=%d alignof=%d offsets=%r" % (cc, size, align,
                                                         list(offsets))))
        results[cc] = got
    return {"dir": str(outdir), "results": results}


def check(root: Path = ROOT, do_compile: bool = False):
    """Run all checks; return a list of (severity, file, line, message)."""
    findings = []
    header = root / HEADER_REL
    try:
        text = header.read_text(encoding="utf-8")
    except OSError as exc:
        findings.append(("error", HEADER_REL, 0, "unreadable: %s" % exc))
        return findings
    check_header(text, findings)
    check_census(root, findings)
    check_vendor_json(root, findings)
    if do_compile:
        compile_probe(root, findings)
    return findings


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=Path, default=ROOT,
                        help="repository root (default: tool's repo)")
    parser.add_argument("--compile", action="store_true",
                        help="also compile/run the gcc+clang layout probe")
    parser.add_argument("--quiet", action="store_true",
                        help="print only warnings and errors")
    args = parser.parse_args(argv)
    findings = check(args.root, do_compile=args.compile)
    shown = [f for f in findings
             if not args.quiet or f[0] in ("warn", "error")]
    for sev, rel, line, msg in shown:
        where = "%s:%d" % (rel, line) if line else rel
        print("%-5s %s: %s" % (sev, where, msg))
    errors = sum(1 for f in findings if f[0] == "error")
    warns = sum(1 for f in findings if f[0] == "warn")
    print("cine metadata callers: %d findings, %d warnings, %d errors — %s"
          % (len(findings), warns, errors,
             "FAIL" if errors else "PASS"))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
