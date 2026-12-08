"""compare.py — seed verdicts, first divergence, responsible p-code op.

Seed outcomes (worst wins when folding into a function verdict):
  fail           registers / stub-call log / memory / stop point differ
  flags          only the final arithmetic flags differ (AF is never compared:
                 Ghidra's x86 SLEIGH does not model it)
  lift-trap      lifted code hit a loud trap (CALLOTHER, x87 TODO, unknown
                 dispatch ...) on a path the original executed fine —
                 a coverage gap, not wrong code
  pass           identical final state (or both stopped at the same pc /
                 the same presumed-noreturn call)
  pass-prefix    the oracle hit its instruction/page budget (random state
                 sent the original into a long or endless loop) or, in
                 bootchain runs, a natively run callee returned through a
                 stack a stub misaligned (`unbalanced`), and both
                 sides agree instruction-by-instruction (pre-state of every
                 in-function instruction, every store, every stub call) for
                 the first N instructions — see prefix_check()
   untriaged-liveness
                  a budget-bound prefix agrees except for arithmetic-flag
                  pre-state images the lifted TU provably elides as dead
                  (LIFTER.md §11 dead-flag writes, the HL-003/w13 family);
                  its own verdict, never merged into the verified counts —
                  see dead_flag_prefix()
   pass-deadflag  the same witnessed prefix under the "verified" dead-flag
                  policy (prefix_check(..., deadflag="verified"),
                  docs/fleet/DEADFLAG_COMPARATOR.md): the elided images are
                  treated as IDENTICAL — the identical pc stream, register
                  pre-states, writes and calls witness equal live state —
                  and the budget-bound prefix verifies. The default policy
                  is "untriaged": every existing verdict is unchanged.
  inconclusive   the oracle could not produce a reference (#DE the p-code
                 does not model, emulator error, budget hit before the
                 prefix check could run)
"""
from __future__ import annotations

import re

from state import FLAGS, GPRS

CMP_FLAGS = [n for n, _, _ in FLAGS if n != "AF"]
# indices of the compared flags inside a trace pre-state image
_CMP_IDX = [i for i, (n, _, _) in enumerate(FLAGS) if n != "AF"]
RANK = {"fail": 5, "flags": 4, "lift-trap": 3, "untriaged-liveness": 2.8,
        "pass-deadflag": 2.25, "pass-oracle-repleak": 2.2, "pass": 2,
        "pass-prefix": 1.5, "inconclusive": 1}
# pass-oracle-repleak ranks just above pass-deadflag: the witnessed
# EMU-REP-FLAG-LEAK class proves the ORACLE wrong (SDM-faithful lift,
# harness artifact), but it is still a completed-run classification on
# weaker evidence than a byte-identical pass — a row folding over seeds
# {pass, pass-oracle-repleak} reports the weaker link.
# pass-deadflag ranks between pass and record-artifact (FLAG_POLICY
# visibility principle: a classified non-pass outcome stays visible as its
# own count, never folded away by passing seeds). A witnessed dead-flag
# prefix verifies, but on weaker evidence than a completed identical pass —
# so a row folding over seeds {pass, pass-deadflag} reports the weaker
# link: pass-deadflag. Rows of only-pass seeds keep verdict pass.

# Dead-flag comparator policies (docs/fleet/DEADFLAG_COMPARATOR.md): how a
# budget-bound prefix whose ONLY differences are arithmetic-flag pre-state
# images the lifted TU provably elides as dead (the dead_flag_prefix
# witness) is judged.  "untriaged" — the round-5/6 class verdict
# `untriaged-liveness` (its own count, never verified; the historical and
# current default).  "verified" — the witnessed images are treated as
# IDENTICAL: the identical pc stream, GPR pre-states, memory writes and
# stub calls prove the live state never diverged, so the prefix verifies
# as `pass-deadflag` with the witness frozen as data on its triage.
# Opt-in per call; the default keeps every existing verdict byte-for-byte.
DEADFLAG_POLICIES = ("untriaged", "verified")

# register-space offset ranges for "which op wrote the diverging thing"
_REG_RANGE = {n: (4 * i, 4) for i, n in enumerate(GPRS)}
_REG_RANGE["EIP"] = (0x284, 4)
_FLAG_OFF = {n: off for n, off, _ in FLAGS}


# --compare abi (native CRT replacements): only what a cdecl/stdcall caller
# can observe. ECX/EDX are compared too for 64-bit returns only via
# ABI_REGS_EDX; flags and the dead stack below the final ESP are ignored.
ABI_REGS = ["EAX", "EBX", "ESP", "EBP", "ESI", "EDI", "EIP"]
ABI_REGS_EDX = ABI_REGS + ["EDX"]
STACK_LO = 0x0FF00000            # the seeded stack lives just below STACK_TOP

# The integer-division trap (#DE) has two producers with different spellings:
# the lifter's div/idiv guard emits `divide-by-zero` (pcodelift.py), the
# runtime's INT_DIV/REM/SDIV/SREM helpers emit `INT_* by zero`
# (runtime/src/cpu.c). Match both, separator-insensitive, so the #DE <-> trap
# pairing in classify() fires for either. `divide-quotient-overflow` is NOT a
# by-zero spelling and stays a loud lift-trap here.
_DIV_ZERO_SEP = re.compile(r"[-_]+")


def _div_zero(detail: str) -> bool:
    return "by zero" in _DIV_ZERO_SEP.sub(" ", (detail or "").lower())


def classify(er, lr, regs: list[str] | None = None,
             flags: bool = True) -> tuple[str, str]:
    """(outcome, one-line first divergence) for one seed. `regs` limits the
    final register comparison (default: all GPRs + EIP); `flags=False`
    skips the final flags and the dead stack below the final ESP (ABI
    mode)."""
    if er is None:
        return "inconclusive", "oracle produced no reference"
    es = er.status
    if (es in ("limit", "pages", "unbalanced") or es.startswith("uc:")
            or es == "fault-esp"):
        return "inconclusive", f"oracle {es} @ {er.status_pc:#010x}"
    if lr is None:
        return "fail", "lifted harness produced no result"
    if (set(er.regs) != set(GPRS + ["EIP"])
            or set(er.flags) != {n for n, _, _ in FLAGS}):
        return "inconclusive", "oracle produced incomplete state"
    if (set(lr.regs) != set(GPRS + ["EIP"])
            or set(lr.flags) != {n for n, _, _ in FLAGS}):
        return "fail", "lifted harness produced incomplete state"
    ls = lr.status
    if ls == "trap" and _swi_matches(es, er.status_pc, lr):
        return "pass", ""      # int3 / int n / ud2 <-> CALLOTHER swi trap
    if ls == "trap" and not _div_zero(lr.status_detail):
        # a loud lifter/runtime trap (CALLOTHER, x87 TODO, operand-width,
        # register range, BRANCHIND without table ...): a coverage gap. The
        # lifted run cannot be judged past it, whatever the oracle did.
        return "lift-trap", f"{lr.status_detail} @ {lr.status_pc:#010x}"
    if es == "fault":
        if ls == "memtrap" and lr.status_pc == er.status_pc:
            return "pass", ""
        return "fail", (f"original faults @ {er.status_pc:#010x} "
                        f"(access {er.fault_addr:#010x}); lifted {ls} @ "
                        f"{lr.status_pc:#010x} {lr.status_detail}".rstrip())
    if es.startswith("exc:") or es == "invalid":
        if ls == "trap" and lr.status_pc == er.status_pc and es == "exc:0":
            return "pass", ""    # #DE <-> divide-by-zero (either spelling)
        if es == "exc:0":
            return "inconclusive", (f"oracle #DE @ {er.status_pc:#010x} "
                                    f"(divide overflow is not modeled by p-code);"
                                    f" lifted {ls}")
        return "fail", (f"oracle stopped ({es}) @ {er.status_pc:#010x}, "
                        f"lifted {ls} @ {lr.status_pc:#010x} {lr.status_detail}")
    # oracle ran to completion (returned, tail-exited, or reached a
    # presumed-noreturn call — then the lifted run must stop there too)
    if es not in ("ok", "noreturn") or not _matching_stop(er, lr):
        pre = (f"original stops at noreturn call {er.status_pc:#010x}; "
               if es == "noreturn" else "")
        return "fail", (f"{pre}lifted {ls} @ {lr.status_pc:#010x} "
                        f"{lr.status_detail}".rstrip())
    for n in regs or GPRS + ["EIP"]:
        if er.regs.get(n) != lr.regs.get(n):
            return "fail", (f"reg {n}: expected {er.regs.get(n, 0):#010x} "
                            f"got {lr.regs.get(n, 0):#010x}")
    if er.calls != lr.calls:
        for i, (a, b) in enumerate(zip(er.calls, lr.calls)):
            if a != b:
                return "fail", (f"stub call #{i}: expected "
                                f"{_fmt_call(a)} got {_fmt_call(b)}")
        return "fail", (f"stub call count: expected {len(er.calls)} "
                        f"got {len(lr.calls)}")
    ed, ld = er.dirty, lr.dirty
    if not flags:
        dead = range(STACK_LO, er.regs.get("ESP", 0))
        ed = {a: v for a, v in ed.items() if a not in dead}
        ld = {a: v for a, v in ld.items() if a not in dead}
    if ed != ld:
        addrs = sorted(set(ed) | set(ld))
        for a in addrs:
            if ed.get(a) != ld.get(a):
                return "fail", (f"mem [{a:#010x}]: expected "
                                f"{_fmt_b(ed.get(a))} got "
                                f"{_fmt_b(ld.get(a))}")
    for n in CMP_FLAGS if flags else []:
        if er.flags.get(n) != lr.flags.get(n):
            return "flags", (f"flag {n}: expected {er.flags.get(n)} "
                             f"got {lr.flags.get(n)}")
    return "pass", ""


_INT_RAISES = re.compile(r"\bINT ([0-9A-F]{2})h raises ")


def _swi_matches(es: str, epc: int, lr) -> bool:
    """CPU exception in the original vs the lifted software interrupt (Ghidra
    models int3 / int n as CALLOTHER swi(n)) at the same instruction: the
    runtime's `INT xxh raises <exception>` report (d2r_interrupt), or the
    legacy loud swi trap of older lifts. Unicorn reports int n after the
    instruction (pc + 1 or + 2) and #UD at it."""
    d = lr.status_detail
    if es == "invalid":
        vec = 6
    elif es.startswith("exc:"):
        vec = int(es[4:])
    else:
        return False
    m = _INT_RAISES.search(d)
    if m:
        if int(m.group(1), 16) != vec:
            return False
    elif not ("swi" in d or "userop_16" in d):
        return False
    elif f"INT{vec}-" not in d and "userop_16" not in d:
        return False
    return 0 <= epc - lr.status_pc <= 2


def _fmt_call(c) -> str:
    return f"(target {c[0]:#010x}, esp {c[1]:#010x}, ret {c[2]:#010x})"


def _fmt_b(v) -> str:
    return "unchanged" if v is None else f"{v:#04x}"


# ---- architecturally undefined results ---------------------------------------
# Flags the Intel SDM leaves undefined after an instruction: Unicorn (QEMU)
# and Ghidra's SLEIGH pick different values, so a diff there is not a lifter
# bug. A masked flag stays "don't care" until both sides agree on it again
# (i.e. some later instruction defined it). Shift/rotate masks additionally
# require a decoded count; a missing decoder leaves these flags unmasked.
UNDEF_FLAGS = {
    "mul": {"SF", "ZF", "PF"}, "imul": {"SF", "ZF", "PF"},
    "div": {"CF", "OF", "SF", "ZF", "PF"}, "idiv": {"CF", "OF", "SF", "ZF", "PF"},
    "bsf": {"CF", "OF", "SF", "PF"}, "bsr": {"CF", "OF", "SF", "PF"},
    "bt": {"OF", "SF", "PF"}, "bts": {"OF", "SF", "PF"},
    "btr": {"OF", "SF", "PF"}, "btc": {"OF", "SF", "PF"},
    "aaa": {"OF", "SF", "ZF", "PF"}, "aas": {"OF", "SF", "ZF", "PF"},
    "aam": {"OF", "CF"}, "aad": {"OF", "CF"}, "daa": {"OF"}, "das": {"OF"},
}
# BSF/BSR with a zero source leave the destination undefined (QEMU keeps it,
# SLEIGH writes the loop counter): GPR diffs after them are masked when the
# original's ZF says the source was zero.
UNDEF_DEST_IF_ZF = {"bsf", "bsr"}

SHIFT_ROTATE = {"shl", "sal", "shr", "sar", "rol", "ror", "rcl", "rcr",
                "shld", "shrd"}


class Mnemonic(str):
    """Optional decoder detail needed for count-dependent flag masks."""

    def __new__(cls, name, count=None, width=32):
        value = super().__new__(cls, name)
        value.count, value.width = count, width
        return value


def undefined_flags(mnemonic, gprs) -> set[str]:
    if mnemonic not in SHIFT_ROTATE:
        return UNDEF_FLAGS.get(mnemonic, set())
    count = mnemonic.count if isinstance(mnemonic, Mnemonic) else None
    if count == "cl":
        count = gprs[1] & 0xFF
    if count is None:
        return set()
    count &= 31
    if count == 0:
        return set()
    width = mnemonic.width
    if mnemonic in ("rol", "ror") and count % width == 0:
        return set()
    if mnemonic in ("rcl", "rcr") and width < 32 and count % (width + 1) == 0:
        return set()
    if mnemonic in ("shld", "shrd") and count > width:
        return {"CF", "OF", "SF", "ZF", "PF"}
    result = {"OF"} if count != 1 else set()
    if mnemonic in ("shl", "sal", "shr") and count >= width:
        result.add("CF")
    return result


# ---- trace triage ----------------------------------------------------------

def _collapse(trace):
    """Keep the first of each run of identical consecutive pcs (REP loops)."""
    out = []
    for pc, st in trace:
        if out and out[-1][0] == pc:
            continue
        out.append((pc, st))
    return out


def first_divergence(er, lr, ops: list[dict], mnem=lambda pc: "") -> dict:
    """Walk both traces in lockstep; name the instruction + p-code op.

    `mnem(pc)` returns the x86 mnemonic (capstone) used to mask
    architecturally undefined results; result["undef_only"] is True when the
    only differences seen were masked ones.

    On completed seeds (both sides ended ok / noreturn) the walk continues
    past arithmetic-flag image differences: the lifted TU provably elides
    dead flag writes (LIFTER.md §11, HL-003/w13) and the identical
    pc/register/write/call stream witnesses that nothing consumed the stale
    images. The final state is still compared strictly — `undef_only` keeps
    requiring every still-differing final flag to be architecturally
    undefined for the producing instruction (imul SF/ZF/PF, ...), so a
    defined-flag mismatch stays a divergence. Budget-cut prefixes are NOT
    walked past here; they are `dead_flag_prefix`'s witnessed policy.
    """
    et, lt = _collapse(er.trace), _collapse(lr.trace)
    if et and lt and et[0][0] != lt[0][0]:
        # the lifted function did not start at the entry (a body chunk below
        # the entry is emitted first and execution starts there)
        return {"pc": None, "what": ["entry"], "write": None,
                "detail": (f"lifted code starts at {lt[0][0]:#010x}, the "
                           f"original at the entry {et[0][0]:#010x}"),
                "trace_len": [len(et), len(lt)], "masked": False,
                "masked_final": [], "undef_only": False}
    n = min(len(et), len(lt))
    culprit = None
    what: list[str] = []
    detail = ""
    masked_flags: set[str] = set()
    masked_regs: dict[int, int] = {}
    saw_masked = False
    written = _written_by_pc(ops)
    completed = (getattr(er, "status", None) in ("ok", "noreturn")
                 and getattr(lr, "status", None) == er.status)
    elided: set[str] = set()                 # open elided-image intervals
    elided_seen: set[str] = set()
    elided_first: tuple[int, list[str], str] | None = None   # fallback report
    # when the final state is NOT fully excused (undefined-only): keep
    # naming the first elided-image divergence, as a plain walk would have
    for i in range(n):
        (epc, (eg, ef)), (lpc, (lg, lf)) = et[i], lt[i]
        prev_m = mnem(et[i - 1][0]) if i else ""
        if i:
            written_flags, written_regs = written.get(et[i - 1][0], (set(), {}))
            masked_flags -= written_flags
            for k, bits in written_regs.items():
                masked_regs[k] = masked_regs.get(k, 0) & ~bits
            masked_flags |= undefined_flags(prev_m, et[i - 1][1][0])
            if prev_m in UNDEF_DEST_IF_ZF and ef[3] == 1:
                for k, bits in written_regs.items():
                    masked_regs[k] = masked_regs.get(k, 0) | bits
        diffs, fdiffs, eldiffs = [], [], []
        for k in range(8):
            if eg[k] == lg[k]:
                masked_regs.pop(k, None)
            elif not ((eg[k] ^ lg[k]) & ~masked_regs.get(k, 0)):
                saw_masked = True
            else:
                diffs.append(f"{GPRS[k]}: expected {eg[k]:#010x} got {lg[k]:#010x}")
        for k in range(7):
            name = FLAGS[k][0]
            if name == "AF":
                continue
            if ef[k] == lf[k]:
                masked_flags.discard(name)
                elided.discard(name)        # re-converged: rewritten on both sides
            elif name in masked_flags:
                saw_masked = True
                elided.discard(name)        # an undefined write supersedes it
            elif completed and i and epc == lpc and not diffs:
                # completed seed: a flag-image-ONLY difference (same next
                # pc, identical register pre-states) is a witnessed dead
                # write (identical observable stream around it, LIFTER.md
                # §11) — walk past and let the final-state gate below
                # decide. A pc or register difference here is reported
                # exactly as before, flag diffs included.
                elided.add(name)
                elided_seen.add(name)
                eldiffs.append(f"{name}: expected {ef[k]} got {lf[k]}")
                saw_masked = True
            else:
                fdiffs.append(f"{name}: expected {ef[k]} got {lf[k]}")
        if eldiffs and elided_first is None and i:
            elided_first = (et[i - 1][0],
                            [d.split(":")[0] for d in eldiffs],
                            f"after {et[i - 1][0]:#010x}: "
                            + "; ".join(eldiffs))
        if epc != lpc or diffs or fdiffs:
            if i == 0:
                culprit = None
                detail = "diverges before the first instruction"
                what = ["entry"]
                break
            culprit = et[i - 1][0]
            if epc != lpc:
                what = ["control"]
                detail = (f"after {culprit:#010x}: next pc expected "
                          f"{epc:#010x} got {lpc:#010x}")
                if diffs or fdiffs:
                    detail += "; " + "; ".join(diffs + fdiffs)
            else:
                what = ([d.split(":")[0] for d in diffs]
                        + [d.split(":")[0] for d in fdiffs])
                detail = (f"after {culprit:#010x}: "
                          + "; ".join(diffs + fdiffs))
            break
    else:
        if len(et) != len(lt):
            if n:
                culprit = et[n - 1][0] if len(et) > n else lt[n - 1][0]
            what = ["control"]
            detail = (f"trace length expected {len(et)} got {len(lt)} "
                      f"(stops after {culprit:#010x})" if culprit else
                      f"trace length expected {len(et)} got {len(lt)}")
    if culprit is None and et and er.calls != lr.calls:
        culprit, what, detail = _exit_divergence(er, lr, ops, et[-1][0])
    if culprit is not None and what == ["control"] and _falls_out(ops, culprit):
        what = ["fallthrough"]
        detail += (" — the instruction's fall-through successor is not in "
                   "the function body (lifted C continues at the next listed "
                   "op instead)")
    # memory writes: first differing byte-level write, in program order
    wdiv = _first_write_divergence(er.writes, lr.writes)
    res = {"pc": culprit, "what": what, "detail": detail, "write": wdiv,
           "trace_len": [len(et), len(lt)], "masked": saw_masked,
           "masked_final": sorted(masked_flags)}
    # nothing but masked (undefined) results differed, and the final state
    # agrees outside the still-masked flags -> not a lifter bug
    if et and len(et) == len(lt):
        written_flags, written_regs = written.get(et[-1][0], (set(), {}))
        masked_flags -= written_flags
        for k, bits in written_regs.items():
            masked_regs[k] = masked_regs.get(k, 0) & ~bits
        last_m = mnem(et[-1][0])
        masked_flags |= undefined_flags(last_m, et[-1][1][0])
        if last_m in UNDEF_DEST_IF_ZF and er.flags.get("ZF") == 1:
            for k, bits in written_regs.items():
                masked_regs[k] = masked_regs.get(k, 0) | bits
    final_ok = _final_ok(er, lr, masked_flags, masked_regs)
    res["masked_final"] = sorted(masked_flags)
    res["elided"] = sorted(elided_seen)
    res["undef_only"] = (culprit is None and not wdiv and final_ok
                         and er.calls == lr.calls)
    if wdiv and (culprit is None or _pc_order(et, wdiv["pc"]) <
                 _pc_order(et, culprit)):
        res["pc"] = wdiv["pc"]
        res["what"] = ["mem"]
        res["detail"] = wdiv["detail"]
    if res["pc"] is None and not res["undef_only"] and elided_first is not None:
        res["pc"], res["what"], res["detail"] = elided_first
    if res["pc"] is not None:
        res["ops"] = responsible_ops(ops, res["pc"], res["what"])
    return res


class _Cut:
    """A result view truncated to a common prefix (prefix_check)."""

    def __init__(self, r, n_trace, n_writes, n_calls):
        self.trace = r.trace[:n_trace]
        self.writes = r.writes[:n_writes]
        self.calls = r.calls[:n_calls]
        self.regs, self.flags, self.dirty = r.regs, r.flags, {}


def dead_flag_prefix(er, lr) -> tuple[bool, str]:
    """Witness that a traced prefix's ONLY differences are arithmetic-flag
    pre-state images the lifted TU provably elides (LIFTER.md §11: the
    lifter drops a flag write only when it is architecturally dead — no
    instruction reads the flag before some later instruction rewrites it;
    the HL-003/w13 family, e.g. dsetup __chkstk 0x00407e50).

    Trace-level proof, per differing flag ("dead interval"):

    * both sides execute the identical instruction stream (same pc
      sequence), with identical register pre-states, memory writes and
      stub calls at every step — any observable consumption of a stale
      flag (conditional branch, cmovcc, adc, ...) would have to surface
      as a pc, register, write or call difference; there is none;
    * within an interval the differing images are CONSTANT on both sides:
      the oracle wrote once (the instruction whose dead write the lifter
      elided) and neither side rewrites the flag until re-convergence
      (the overwriting write, which re-agrees on both sides);
    * an interval still open at the last compared pre-state is accepted
      only when it opened earlier AND stayed constant — the last claimed
      instruction's own output delta (pre-state k vs k-1) is then
      identical on both sides. An interval that OPENS at the last index
      has no overwrite witness and stays a plain fail.

    Returns (True, reason) or (False, "")."""
    et, lt = _collapse(er.trace), _collapse(lr.trace)
    if not et or len(et) != len(lt):
        return False, ""
    n = len(et)
    if len(er.writes) != len(lr.writes) or len(er.calls) != len(lr.calls):
        return False, ""
    if any(a != b for a, b in zip(er.writes, lr.writes)) or \
            any(a != b for a, b in zip(er.calls, lr.calls)):
        return False, ""
    open_at: dict[int, tuple[int, int, int]] = {}  # flag idx -> (e,l,start)
    ever: set[int] = set()
    for i in range(n):
        epc, (eg, ef) = et[i]
        lpc, (lg, lf) = lt[i]
        if epc != lpc or eg != lg:              # control or data: observable
            return False, ""
        for j in _CMP_IDX:
            e, l = ef[j], lf[j]
            if e == l:
                open_at.pop(j, None)            # re-converged: overwritten
                continue
            ever.add(j)
            prev = open_at.get(j)
            if prev is None:                    # interval opens here
                open_at[j] = (e, l, i)
            elif prev[:2] != (e, l):            # rewritten mid-interval
                return False, ""
    if not ever or any(start == n - 1 for _e, _l, start in open_at.values()):
        return False, ""
    names = "/".join(sorted(FLAGS[j][0] for j in ever))
    return True, (f"prefix agrees for {n} instructions except the {names} "
                  f"images the lifted TU elides as dead flag writes "
                  f"(LIFTER.md §11, HL-003/w13): the pc stream, registers, "
                  f"memory and calls are identical throughout and every "
                  f"differing image is constant until it re-converges")


def dead_flag_data(er, lr) -> dict:
    """The dead-flag witness as data (docs/fleet/DEADFLAG_COMPARATOR.md):
    per compared flag, the exact flag-image byte offset and bit
    (state.py FLAGS), the interval's trace-index range and the constant
    (oracle, lifted) images; plus the prefix shape. Call only AFTER
    dead_flag_prefix() returned True — identical pc stream, GPR
    pre-states, memory writes and stub calls (the live-state equality)
    are already witnessed there; this names WHAT was elided. The first
    differing index is 0 exactly when the SEED images differ — a harness
    state-reproduction defect, never an instruction's elided write."""
    et, lt = _collapse(er.trace), _collapse(lr.trace)
    n = min(len(et), len(lt))
    open_at: dict[int, dict] = {}
    out: dict[int, dict] = {}
    first = None
    for i in range(n):
        (_epc, (_eg, ef)), (_lpc, (_lg, lf)) = et[i], lt[i]
        for j in _CMP_IDX:
            e, l = ef[j], lf[j]
            if e == l:
                rec = open_at.pop(j, None)
                if rec is not None:
                    rec["last_index"] = i - 1
                    out[j] = rec
                continue
            if first is None:
                first = i
            if j not in open_at:            # constant by the witness
                open_at[j] = {"first_index": i, "oracle_image": e,
                              "lifted_image": l}
    for j, rec in open_at.items():          # still open at the last index
        rec["last_index"] = n - 1
        out[j] = rec
    return {"prefix_insns": n, "first_index": first,
            "writes": len(er.writes), "calls": len(er.calls),
            "flags": [{"flag": FLAGS[j][0], "image_offset": FLAGS[j][1],
                       "bit": FLAGS[j][2], **out[j]} for j in sorted(out)]}


def prefix_check(er, lr, ops: list[dict], mnem=lambda pc: "",
                 deadflag: str = "untriaged",
                 flag_spec_fn=None, flag_image_check_fn=None,
                 pages: dict | None = None) -> tuple:
    """Original hit its budget (er from a traced run with a small limit);
    lr = lifted traced run with step limit = len(er.trace). Returns
    (outcome, why, triage-or-None).

    `deadflag` selects the dead-flag comparator policy (DEADFLAG_POLICIES,
    docs/fleet/DEADFLAG_COMPARATOR.md): "untriaged" — the default and the
    historical behavior, a witnessed dead-flag-only prefix stays its own
    unverified count; "verified" — the witnessed elided images are treated
    as identical and the prefix verifies as "pass-deadflag". A difference
    at trace index 0 is a SEED-image difference (the harness failed to
    reproduce the seeded state), never an instruction's elided write: it
    is never upgraded, under either policy.

    Compared: the pre-state of every in-function instruction (REP runs
    collapsed) up to the shorter collapsed trace minus the last entry (it
    may be cut mid-way on either side), every byte stored, every stub call,
    each as the common prefix of both logs (both are in program order)."""
    if deadflag not in DEADFLAG_POLICIES:
        raise ValueError(f"deadflag: {deadflag!r} not in "
                         f"{'|'.join(DEADFLAG_POLICIES)}")
    n = len(er.trace)
    if lr.status == "trap" and not _div_zero(lr.status_detail):
        return ("lift-trap", f"{lr.status_detail} @ {lr.status_pc:#010x}",
                None)
    et, lt = _collapse(er.trace), _collapse(lr.trace)
    # oracle ran out of pages at an access the lifted side then traps on
    same_stop = (er.status == "pages" and lr.status == "memtrap"
                 and et and lt and lt[-1][0] == et[-1][0])
    if lr.status != "limit" and not same_stop:
        tri = first_divergence(er, lr, ops, mnem)
        return ("fail", f"original still running after {n} instructions; "
                f"lifted {lr.status} @ {lr.status_pc:#010x} after "
                f"{len(lr.trace)}", tri)
    k = max(min(len(et), len(lt)) - 1, 0)
    if not k:
        return "inconclusive", "no completed common instruction prefix", None
    if len(er.writes) != len(lr.writes) or len(er.calls) != len(lr.calls):
        return ("inconclusive", "unequal write/call log lengths at the prefix "
                "boundary; no complete shared log reference", None)
    cut_e, cut_l = _Cut(er, 0, 0, 0), _Cut(lr, 0, 0, 0)
    # k completed instructions require k+1 pre-states: the last is the
    # successor that witnesses instruction k's result. Dropping it silently
    # accepts a wrong register, defined flag, or branch at the boundary.
    cut_e.trace, cut_l.trace = et[:k + 1], lt[:k + 1]
    k_w = min(len(er.writes), len(lr.writes))
    k_c = min(len(er.calls), len(lr.calls))
    cut_e.writes, cut_l.writes = er.writes[:k_w], lr.writes[:k_w]
    cut_e.calls, cut_l.calls = er.calls[:k_c], lr.calls[:k_c]
    tri = first_divergence(cut_e, cut_l, ops, mnem)
    if tri.get("pc") is None and not tri.get("write") and \
            tri.get("what") != ["entry"]:
        return "pass-prefix", f"agrees for {k} instructions", None
    if tri.get("pc") is not None and tri.get("what") and \
            all(w in _FLAG_OFF for w in tri["what"]):
        ok, why = dead_flag_prefix(cut_e, cut_l)
        if ok:
            data = dead_flag_data(cut_e, cut_l)
            if deadflag == "verified" and data["first_index"] != 0:
                return ("pass-deadflag",
                        why + " — the elided images are treated as identical "
                        "(live state witnessed equal; "
                        "docs/fleet/DEADFLAG_COMPARATOR.md)",
                        dict(tri, deadflag=data))
            return "untriaged-liveness", why, tri
    if tri.get("pc") is not None and flag_spec_fn is not None \
            and flag_image_check_fn is not None and pages:
        # the memory-form record class at a prefix divergence: if the
        # producer decodes to a covered memory-form arithmetic class and
        # the LIFTED flag images at the successor state are UNSAT for
        # its own operand images (the operand value witnessed from the
        # oracle page snapshot), the divergence is the proven
        # stale-record class — record-artifact (MEMFORM_FIX.md;
        # the refresh-49/72 cmp/sub/add theorems). sat/uncovered -> the
        # fail stands, unchanged. The callbacks are injected (run.py's
        # flag_spec / flag_image_check — compare cannot import run).
        try:
            spec = flag_spec_fn(tri["pc"])
        except Exception:
            spec = None
        dst0 = (spec[2] or ("",))[0] if spec else ""
        src0 = (spec[3] or ("",))[0] if spec else ""
        if spec and spec[0] in ("sub", "add", "cmp") \
                and "mem" in (dst0, src0):
            idx = next((i for i, t in enumerate(cut_l.trace)
                        if t[0] == tri["pc"]), None)
            succ = None
            if idx is not None:
                # the producer's successor state: inside the cut when it
                # exists, else the full collapsed lifted trace (the
                # lifted side continued past the oracle's budget
                # boundary; the raw trace's records have a different
                # shape — always take the collapsed form)
                if idx + 1 < len(cut_l.trace):
                    succ = cut_l.trace[idx + 1]
                elif idx + 1 < len(lt):
                    succ = lt[idx + 1]
            if idx is not None and succ is not None:
                pre = {n: cut_l.trace[idx][1][0][j]
                       for j, n in enumerate(GPRS)}
                post = {n: succ[1][0][j] for j, n in enumerate(GPRS)}
                lf = {n: succ[1][1][i]
                      for i, (n, _, _) in enumerate(FLAGS)}
                # the operand value: the record write log's latest
                # covering write before the producer (authoritative for
                # in-window-written operands — the snapshot may hold
                # pre-write content), else the page snapshot via
                # flag_image_check's default path
                mem_operand = None
                if dst0 == "mem" or src0 == "mem":
                    _m = spec[2] if spec[2][0] == "mem" else spec[3]
                    _addr = (pre[GPRS[_m[1]]] + _m[2]) & 0xFFFFFFFF
                    _hits = [wr for wr in er.writes
                             if wr[1] <= _addr < wr[1] + wr[2]
                             and wr[0] != tri["pc"]]
                    if _hits:
                        _last = _hits[-1]
                        _sh = 8 * (_addr - _last[1])
                        mem_operand = (_last[3] >> _sh) & 0xFFFFFFFF
                v, w = flag_image_check_fn(
                    spec[0], spec[1], spec[2], spec[3], spec[4],
                    pre, post, lf, pages=pages, mem_operand=mem_operand)
                if v == "unsat":
                    return ("record-artifact",
                            tri.get("detail", "")
                            + f" — the lifted image after {tri['pc']:#010x} "
                            f"is UNSAT for its own operand images ({w}; the "
                            f"memory-form record class, MEMFORM_FIX.md)",
                            dict(tri, mem_record={"verdict": v, "why": w,
                                                  "pc": tri["pc"]}))
    return "fail", f"prefix divergence: {tri.get('detail', '')}", tri


# The documented EMU-REP-FLAG-LEAK tail (D2MCPCLIENT_MODULE_DIFFTEST.md):
# cmp edx,0xffff / rep movsb / jb rel8 — byte-identical at all six
# classified D2MCPClient sites. REP MOVS is flag-preserving (SDM Vol 2A),
# so an oracle-side CF clear across it is a harness artifact, never
# lifted semantics.
REPLEAK_TAIL = b"\x81\xfa\xff\xff\x00\x00\xf3\xa4\x72"


def repleak_witness(oracle_trace, lifted_trace, tri, img_read):
    """Witness the EMU-REP-FLAG-LEAK oracle artifact for one failing
    seed. `oracle_trace` / `lifted_trace` are the traced run results
    run.py's triage loop already holds (`ert` / `lt[s]`), `tri` its
    first_divergence triage, `img_read(va, n)` the image reader.
    Returns (ok, data-or-None, why).

    Requires ALL of:
    - the first divergence is control at a `jb` whose 9-byte image tail
      matches cmp edx,0xffff / rep movsb / jb rel8 (REPLEAK_TAIL);
    - EDX < 0xffff at the cmp (its SDM result is CF=1);
    - the oracle's own trace shows CF=1 at the first pre-state after the
      cmp, ONLY rep-movsb pre-states between there and the `jb`, and
      CF=0 at the `jb` pre-state — REP MOVS writes no flags, so the
      clear is the oracle's leak;
    - the lifted trace's `jb` pre-state carries CF=1 (the SDM-faithful
      value the lifted TU kept).
    """
    if tri.get("mnemonic") != "jb" or tri.get("pc") is None:
        return False, None, ""
    jb = tri["pc"]
    try:
        tail = bytes(img_read(jb - 8, 9))
    except Exception:
        return False, None, ""
    if tail != REPLEAK_TAIL:
        return False, None, ""
    cmp_pc, rep_pc = jb - 8, jb - 2
    ot = _collapse(oracle_trace)
    cf = 0  # FLAGS index of CF
    j = max((i for i, (pc, _s) in enumerate(ot) if pc == jb), default=None)
    c = max((i for i, (pc, _s) in enumerate(ot[:j or 0]) if pc == cmp_pc),
            default=None)
    if j is None or c is None or c + 1 >= j:
        return False, None, ""
    between = ot[c + 1:j]
    if any(pc != rep_pc for pc, _s in between):
        return False, None, ""
    edx = ot[c][1][0][2]
    if edx >= 0xFFFF:
        return False, None, ""
    cf_after_cmp = ot[c + 1][1][1][cf]
    cf_at_jb_o = ot[j][1][1][cf]
    if not (cf_after_cmp == 1 and cf_at_jb_o == 0):
        return False, None, ""
    lt = _collapse(lifted_trace)
    lj = max((i for i, (pc, _s) in enumerate(lt) if pc == jb), default=None)
    if lj is None or lt[lj][1][1][cf] != 1:
        return False, None, ""
    return True, {
        "tail_pc": jb, "cmp_pc": cmp_pc, "rep_pc": rep_pc,
        "tail_bytes": tail.hex(),
        "edx": edx, "cf_after_cmp": cf_after_cmp,
        "cf_at_jb_oracle": cf_at_jb_o, "cf_at_jb_lifted": 1,
        "trace_indexes": {"cmp": c, "jb": j, "rep_iterations": len(between)},
    }, (
        f"witnessed oracle EMU-REP-FLAG-LEAK at {jb:#010x}: "
        f"cmp edx,0xffff with EDX={edx:#x} sets CF=1 (SDM); the oracle "
        f"trace carries CF=1 after the cmp, only rep movsb pre-states "
        f"in between, and CF=0 at the jb — REP MOVS is flag-preserving "
        f"(SDM Vol 2A), so the clear is the harness oracle's leak; the "
        f"SDM-faithful lifted TU keeps CF=1 and takes the branch "
        f"(D2MCPCLIENT_MODULE_DIFFTEST.md EMU-REP-FLAG-LEAK)")


def _falls_out(ops, pc) -> bool:
    """True when `pc` can fall through to an address outside the body."""
    mine = sorted((o for o in ops if o["pc"] == pc), key=lambda o: o["seq"])
    if not mine:
        return False
    pcs = {o["pc"] for o in ops}
    last = mine[-1]["op"]
    return mine[0]["next"] not in pcs and last not in ("BRANCH", "RETURN",
                                                        "BRANCHIND")


def _final_ok(er, lr, masked_flags, masked_regs) -> bool:
    if not _matching_stop(er, lr):
        return False
    for k, r in enumerate(GPRS):
        if (er.regs.get(r, 0) ^ lr.regs.get(r, 0)) & ~masked_regs.get(k, 0):
            return False
    if er.regs.get("EIP") != lr.regs.get("EIP") or er.dirty != lr.dirty:
        return False
    return all(er.flags.get(f) == lr.flags.get(f) or f in masked_flags
               for f in CMP_FLAGS)


def _matching_stop(er, lr) -> bool:
    es, ls = getattr(er, "status", None), getattr(lr, "status", None)
    return (es in ("ok", "noreturn") and es == ls
            and (es != "noreturn" or er.status_pc == lr.status_pc))


def _written_by_pc(ops) -> dict:
    """A later defined write ends an earlier undefined-result mask."""
    written = {}
    for op in ops:
        flags, regs = written.setdefault(op["pc"], (set(), {}))
        for v in op.get("out") or []:
            if v["space"] != "register":
                continue
            lo, hi = v["offset"], v["offset"] + v["size"]
            flags |= {name for name, off in _FLAG_OFF.items() if lo <= off < hi}
            for k in range(8):
                first, last = max(lo, 4 * k), min(hi, 4 * k + 4)
                if first < last:
                    bits = ((1 << (8 * (last - first))) - 1) << (8 * (first - 4 * k))
                    regs[k] = regs.get(k, 0) | bits
    return written


def _exit_divergence(er, lr, ops, last_pc):
    """Traces agree; the stub-call logs don't: the function's exit path."""
    nxt = {o["pc"]: o["next"] for o in ops}
    i = 0
    while i < min(len(er.calls), len(lr.calls)) and er.calls[i] == lr.calls[i]:
        i += 1
    ec = er.calls[i] if i < len(er.calls) else None
    lc = lr.calls[i] if i < len(lr.calls) else None
    detail = (f"after {last_pc:#010x}: stub call #{i} expected "
              f"{_fmt_call(ec) if ec else 'none'} got "
              f"{_fmt_call(lc) if lc else 'none'}")
    if ec and not lc and ec[0] == nxt.get(last_pc):
        detail += (" — original falls through past the end of the function "
                   "body; lifted C returns")
        return last_pc, ["fallthrough"], detail
    return last_pc, ["control"], detail


def _pc_order(trace, pc):
    for i, (p, _) in enumerate(trace):
        if p == pc:
            return i
    return 1 << 30


def _bytes_of(writes):
    out = []
    for pc, addr, size, value in writes:
        for i in range(size):
            out.append((pc, (addr + i) & 0xFFFFFFFF, (value >> (8 * i)) & 0xFF))
    return out


def _first_write_divergence(ew, lw):
    eb, lb = _bytes_of(ew), _bytes_of(lw)
    for i in range(min(len(eb), len(lb))):
        if eb[i] != lb[i]:
            e, l_ = eb[i], lb[i]
            return {"pc": e[0], "detail": (
                f"write #{i}: expected [{e[1]:#010x}]={e[2]:#04x} @ {e[0]:#010x}"
                f", got [{l_[1]:#010x}]={l_[2]:#04x} @ {l_[0]:#010x}")}
    if len(eb) != len(lb):
        k = min(len(eb), len(lb))
        src = eb if len(eb) > k else lb
        return {"pc": src[k][0], "detail": (
            f"write count: expected {len(eb)} bytes got {len(lb)}")}
    return None


def _vn(v: dict) -> str:
    if v["space"] == "register":
        return f"{v.get('reg', hex(v['offset']))}:{v['size']}"
    if v["space"] == "const":
        return f"#{v['offset']:#x}:{v['size']}"
    if v["space"] == "unique":
        return f"u{v['offset']:#x}:{v['size']}"
    return f"{v['space']}[{v['offset']:#x}]:{v['size']}"


def fmt_op(o: dict) -> str:
    outs = ", ".join(_vn(v) for v in o["out"])
    ins = ", ".join(_vn(v) for v in o["inputs"])
    return f"{(outs + ' = ') if outs else ''}{o['op']} {ins}"


def responsible_ops(ops: list[dict], pc: int, what: list[str]) -> dict:
    """The culprit instruction's p-code + the op(s) writing the bad outputs."""
    mine = sorted((o for o in ops if o["pc"] == pc), key=lambda o: o["seq"])
    suspects = []
    for w in what:
        if w == "control":
            suspects += [o for o in mine
                         if o["op"] in ("CBRANCH", "BRANCH", "BRANCHIND",
                                        "RETURN", "CALL", "CALLIND")]
            continue
        if w == "fallthrough":
            suspects += mine[-1:]
            continue
        if w == "mem":
            suspects += [o for o in mine if o["op"] == "STORE"]
            continue
        if w in _FLAG_OFF:
            rng = (_FLAG_OFF[w], 1)
        elif w in _REG_RANGE:
            rng = _REG_RANGE[w]
        else:
            continue
        writers = [o for o in mine if o["out"]
                   and o["out"][0]["space"] == "register"
                   and o["out"][0]["offset"] < rng[0] + rng[1]
                   and rng[0] < o["out"][0]["offset"] + o["out"][0]["size"]]
        if writers:
            suspects.append(writers[-1])
            # one level of producer for the last writer (e.g. INT_SBORROW
            # feeding a COPY) — usually the interesting op
            src = writers[-1]
            for v in src["inputs"]:
                if v["space"] == "unique":
                    prod = [o for o in mine if o["seq"] < src["seq"] and o["out"]
                            and o["out"][0]["space"] == "unique"
                            and o["out"][0]["offset"] == v["offset"]]
                    if prod:
                        suspects.append(prod[-1])
    seen, uniq = set(), []
    for o in suspects:
        if o["seq"] not in seen:
            seen.add(o["seq"])
            uniq.append(o)
    return {"insn_ops": [fmt_op(o) for o in mine],
            "suspects": [fmt_op(o) for o in uniq],
            "suspect_ops": sorted({o["op"] for o in uniq})}
