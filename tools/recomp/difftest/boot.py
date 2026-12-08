#!/usr/bin/env python3
"""boot.py — which Game.exe functions did the boot probe actually execute?

Reads one or more boot-probe import traces (`run_boot.py --trace`, lines
`CALL n DLL!Name ret=XXXXXXXX args=... [stack=R1,R2,...]`) and maps every
return address back to the function body that contains its call
instruction (index.py `ranges`). `stack=` (optional) lists further return
addresses found walking the guest stack upward at that import call: the
callers of the calling function, outermost last. Each consecutive pair
(caller frame, callee frame) is an executed call edge.

The result feeds run.py selections:
    boot:TRACE[+TRACE...]       every executed function, tested alone
    bootchain:TRACE[+TRACE...]  every executed caller with its executed
                                direct callees lifted into the same TU
                                (only with stack= data; see DIFFTEST.md)

CLI (report only):  boot.py TRACE [TRACE ...] [--pcode P] [--pe PE]
"""
from __future__ import annotations

import argparse
import bisect
import re
import sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))

CALL_RE = re.compile(r"^CALL \d+ (\S+) ret=([0-9a-fA-F]{8})(.*)$")
STACK_RE = re.compile(r"\bstack=([0-9a-fA-F,]+)")


class AddrMap:
    """Sorted instruction ranges of every indexed body -> owning entries."""

    def __init__(self, idx: dict):
        rows = []
        for k, rec in idx["functions"].items():
            for lo, hi in rec.get("ranges") or []:
                rows.append((lo, hi, int(k)))
        if not rows:
            raise SystemExit("boot: the function index has no `ranges` "
                             "(stale index.py cache; delete it)")
        rows.sort()
        self.rows = rows
        self.los = [r[0] for r in rows]
        # longest range: bounds the backward scan for overlapping bodies
        self.span = max(hi - lo for lo, hi, _ in rows)

    def owners(self, addr: int) -> list[int]:
        """Entries whose body contains instruction byte `addr`."""
        out = []
        i = bisect.bisect_right(self.los, addr) - 1
        while i >= 0 and self.rows[i][0] > addr - self.span - 1:
            lo, hi, e = self.rows[i]
            if lo <= addr < hi:
                out.append(e)
            i -= 1
        return sorted(set(out))


def parse(traces: list[str]) -> tuple[Counter, Counter, Counter]:
    """(return-address counts, import counts, (caller ret, callee ret)
    edge counts) over all trace files."""
    rets, imports, edges = Counter(), Counter(), Counter()
    for t in traces:
        with open(t, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                m = CALL_RE.match(line)
                if not m:
                    continue
                ret = int(m.group(2), 16)
                rets[ret] += 1
                imports[m.group(1)] += 1
                s = STACK_RE.search(m.group(3))
                if s:
                    chain = [ret] + [int(x, 16) for x in
                                     s.group(1).split(",") if x]
                    for r in chain[1:]:
                        rets[r] += 1
                    for inner, outer in zip(chain, chain[1:]):
                        edges[(outer, inner)] += 1
    return rets, imports, edges


def executed(idx: dict, traces: list[str]) -> dict:
    """{functions: {entry: calls seen}, edges: {(caller, callee)},
    unowned: [ret addresses no body contains]}"""
    amap = AddrMap(idx)
    rets, imports, edges = parse(traces)
    funcs: Counter = Counter()
    unowned = []
    owner_of: dict[int, list[int]] = {}
    for ret, n in rets.items():
        # the call instruction ends at `ret`; its last byte is ret - 1
        own = amap.owners(ret - 1)
        owner_of[ret] = own
        if not own:
            unowned.append(ret)
        for e in own:
            funcs[e] += n
    fedges = set()
    for (outer, inner), _n in edges.items():
        for a in owner_of.get(outer, []):
            for b in owner_of.get(inner, []):
                if a != b:
                    fedges.add((a, b))
    return {"functions": dict(funcs), "edges": sorted(fedges),
            "unowned": sorted(unowned), "imports": dict(imports),
            "call_sites": len(rets), "has_stack": bool(edges)}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("trace", nargs="+")
    ap.add_argument("--pcode", default="build/ghidra/game114b_pcode.jsonl")
    ap.add_argument("--pe", default="priv/game/1.14b/PC/Game.exe")
    ap.add_argument("--supplement", action="append", default=[])
    a = ap.parse_args()
    import index as fnindex
    idx = fnindex.load(a.pcode, a.pe)
    for sp in a.supplement:
        idx["functions"].update(fnindex.load(sp, a.pe)["functions"])
    r = executed(idx, a.trace)
    print(f"boot: {r['call_sites']} distinct return addresses, "
          f"{len(r['functions'])} functions, {len(r['edges'])} call edges, "
          f"{len(r['unowned'])} unowned, stack data: {r['has_stack']}")
    for e, n in sorted(r["functions"].items(), key=lambda kv: -kv[1]):
        rec = idx["functions"][str(e)]
        print(f"  {e:#010x} {rec['name']:<28} {n:6d} calls  {rec['ops']} ops")
    for ret in r["unowned"]:
        print(f"  unowned return address {ret:#010x}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
