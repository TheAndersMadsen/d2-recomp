"""known.py — map a non-passing difftest result to its triaged root cause.

Every root cause written up in docs/reversing/DIFFTEST.md ("Open lifter
bugs" DT-xxx, "Harness limitations" HL-xxx) has a rule here, so a sweep's
report.json carries `dt` per function and report.md / the console summary
count functions per root cause. A result no rule matches is "untriaged" —
that is the signal to triage something new.

Rules look only at the result record, the function's raw p-code and the
userop numbering of Ghidra's x86 language (CALLOTHER ids, below).
"""
from __future__ import annotations

import re

# CALLOTHER ids of Ghidra's x86:LE:32 language that the sweep meets. The
# dump does not carry the userop table (see DIFFTEST.md, DT-009), so the
# lifter names them userop_<id>.
USEROPS = {16: "swi", 17: "LOCK", 18: "UNLOCK", 45: "cpuid", 76: "rdtsc"}
USEROPS.update({i: "cpuid_leaf" for i in range(46, 62)})   # cpuid_*_info

TITLES = {
    "DT-001": "p-code-relative BRANCH/CBRANCH resolved one op too far",
    "DT-002": "execution starts at the lowest body address, not the entry",
    "DT-003": "fall-through past the end of the body: lifted C returns",
    "DT-004": "register file ends at 0x1000: x87/SSE registers trap",
    "DT-005": "shift ops with mixed operand widths trap",
    "DT-006": "CALLOTHER LOCK/UNLOCK traps",
    "DT-007": "pushfd: packed EFLAGS lacks reserved bit 1 / stale AF",
    "DT-008": "x87 80-bit arithmetic not implemented",
    "DT-009": "host-dependent CALLOTHER (rdtsc, cpuid) not implemented",
    "DT-012": "AF never computed (SLEIGH): pushfd/lahf expose a stale AF",
    "DT-010": "x87 TOP field of FPUStatusWord not maintained (fnstsw)",
    "DT-011": "generated NaN is the host default NaN, not x86 indefinite",
    "HL-003": "oracle stopped without a usable reference (inconclusive)",
    "HL-004": "stub does not model an x87 return value (ST0) of the callee",
    "HL-005": "branch into the middle of a listed instruction (overlapping "
              "decode in the Ghidra body)",
    "untriaged": "no rule matches — triage me",
}

_USEROP = re.compile(r"CALLOTHER (?:userop_(\d+)|(\w+))")


def _userop(why: str) -> str | None:
    m = _USEROP.search(why)
    if not m:
        return None
    return USEROPS.get(int(m.group(1)), m.group(1)) if m.group(1) else m.group(2)


def _relative_at(ops: list[dict], pc: int | None) -> bool:
    return pc is not None and any(
        o["pc"] == pc and o["op"] in ("BRANCH", "CBRANCH")
        and o["inputs"] and o["inputs"][0]["space"] == "const" for o in ops)


def _stores_eflags(ops: list[dict], pc: int | None) -> bool:
    return pc is not None and any(
        o["pc"] == pc and o["op"] == "STORE"
        and any(v.get("reg") == "eflags" for v in o["inputs"]) for o in ops)


def _reads_reg(ops: list[dict], pc: int | None, name: str) -> bool:
    return pc is not None and any(
        o["pc"] == pc and any(v.get("reg") == name for v in o["inputs"])
        for o in ops)


def _x87_return_site(ops: list[dict]) -> bool:
    """Some CALL's return site starts by consuming ST0 (the callee returns
    a float on the x87 stack, which the harness stub does not push)."""
    nexts = {o["next"] for o in ops if o["op"] in ("CALL", "CALLIND")}
    for n in nexts:
        mine = sorted((o for o in ops if o["pc"] == n), key=lambda o: o["seq"])
        for o in mine:
            if any(v.get("reg") == "ST0" for v in o["inputs"]):
                return True
            if o["out"] and o["out"][0].get("reg") == "ST0":
                break
    return False


_BYTE_DIFF = re.compile(r"expected \[[^]]*\]=(0x[0-9a-f]+) @ [^,]*, "
                        r"got \[[^]]*\]=(0x[0-9a-f]+)")
_NAN_SIGN = re.compile(r"expected 0xff got 0x7f|expected \[[^]]*\]=0xff @ "
                       r"[^,]*, got \[[^]]*\]=0x7f")


def _branch_into_insn(ops: list[dict]) -> bool:
    """Some in-image branch target is not an instruction start of the body
    but lies strictly inside one of its instructions."""
    spans = {o["pc"]: o["next"] for o in ops}
    for o in ops:
        if o["op"] in ("BRANCH", "CBRANCH") and o["inputs"] and \
                o["inputs"][0]["space"] == "ram":
            t = o["inputs"][0]["offset"]
            if t not in spans and any(pc < t < nx for pc, nx in spans.items()):
                return True
    return False


def classify(r: dict, ops: list[dict]) -> str:
    """DT/HL id for one function result (r as built by run.test_function)."""
    v = r["verdict"]
    if v in ("pass", "pass-prefix", "skipped"):
        return ""
    if v == "inconclusive":
        return "HL-003"
    why = r.get("first", "") or ""
    tri = r.get("triage") or {}
    pc = tri.get("pc")
    if v == "lift-trap":
        if "relative-branch" in why:
            return "DT-001"
        if "register read out of range" in why or \
                "register write out of range" in why:
            return "DT-004"
        if "operand-width-mismatch" in why:
            return "DT-005"
        if "x87" in why:
            return "DT-008"
        u = _userop(why)
        if u in ("LOCK", "UNLOCK"):
            return "DT-006"
        if u in ("rdtsc", "cpuid", "cpuid_leaf"):
            return "DT-009"
        return "untriaged"
    if v in ("fail", "flags"):
        pcs = {o["pc"] for o in ops}
        if pcs and r["entry"] != min(pcs) and "entry" in (tri.get("what") or []):
            return "DT-002"
        if pcs and r["entry"] != min(pcs) and not tri:
            return "DT-002"
        if _relative_at(ops, pc):
            return "DT-001"
        if _branch_into_insn(ops):
            return "HL-005"
        if "fallthrough" in (tri.get("what") or []):
            return "DT-003"
        if _stores_eflags(ops, pc):
            m = _BYTE_DIFF.search(tri.get("detail", ""))
            if m and int(m.group(1), 16) ^ int(m.group(2), 16) == 0x10:
                return "DT-012"
            return "DT-007"
        if _reads_reg(ops, pc, "FPUStatusWord"):
            return "DT-010"
        mnem = tri.get("mnemonic") or ""
        x87ish = mnem.startswith("f") or mnem.endswith(("sd", "ss", "pd", "ps"))
        if x87ish and _x87_return_site(ops) and (
                "lifted limit" in why or _reads_reg(ops, pc, "ST0")):
            return "HL-004"
        if x87ish and _NAN_SIGN.search(tri.get("detail", "") + " " + why):
            return "DT-011"
    return "untriaged"
