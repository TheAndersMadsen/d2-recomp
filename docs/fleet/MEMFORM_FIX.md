# MEMFORM_FIX — memory-form flag-policy coverage: mechanics, blocker, plan

## LANDED (2026-10-13, refresh-72, run.py df5248a1)

The memory class is FULLY COVERED: the refresh-49 cmp branch + the
refresh-72 sub/add branch (sub/add [base + disp32], imm — the operand
value witnesses from the oracle page snapshot; the producer's own
result write is compared byte-level by the main memory comparator;
CF borrow/carry + OF + SZF theorems; dword base-only vs immediate;
inert-never-wrong uncovered when pages are absent). 6 unit tests in
flag_policy_test.py. Historical mechanics/blocker/plan below.

Status 2026-10-12 (root, w82-memform — delegation abandoned, repro run
directly). The memory-form FLAG_POLICY gaps M1/M2
(docs/fleet/FLAG_POLICY_DIVERGENCE.md) are **implementable only with a
harness capability that does not exist yet**: the comparator cannot see
the memory operand's VALUE from the records it holds today.

## Proven by repro (build/w82-memform/repro.py, real output)

Probe: build/w82-run3/memform-probe/probe-0x6fe210fb.jsonl — captured at
the seed's first divergence (index 6 of 20001) whose producer is the
memory-form cmp at 0x6fe21101 (`cmp dword ptr [ebp+0xc], 0` —
disassembly verified by capstone):

- `ebp_pre` = 268369916; operand address = ebp+0xC = 268369928
  (0xfff0008).
- **oracle_writes_covering_operand: []** — of the oracle record's 907
  write-log entries, NONE covers the operand dword. The value was
  written before the record's trace window (it is the caller's
  argument, seeded by the harness's stack setup).
- Write-log format discovered: `(eip, addr, size, value)` — e.g.
  `(1877086459, 268369916, 4, 537128000)` (the frame-store write of
  the caller's ebp to [ebp]).
- Flags at the divergence: oracle (0,0,0,0,0,0,0) vs lifted
  (1,1,1,0,0,0,0) — the lifted record's stale CF/PF/ZF image is what
  the row fails on.

## Consequence for the fix (SHARPENED 2026-10-12 later tick)

The `--cases` mechanism already supports `"args": [dword, ...]` (the
dwords at [ESP+4..], i.e. stack arguments) and `"mem"` overlays
(run.py load_cases docstring: "`args` are the dwords at [ESP+4],
[ESP+8], ... (above the return address), `mem` bytes overlay the
deterministic page contents (both sides see the same pages)"), and
run.py itself writes cases.bin via `lifted.write_cases`. The seeded
page capability therefore EXISTS RUN.PY-SIDE — no harness change.

The fix (pure run.py):
1. **Case generation**: when generating cases for a row, decode the
   producer's memory-form operands (capstone: base reg + displacement
   from the pre-image GPRs) and pin those dwords into the case's `mem`
   overlay with a known constant (e.g. 0x11111111) — the operand value
   is then witnessed BY CONSTRUCTION on both sides.
2. **flag_spec**: decode memory-form dst/src (base reg + disp instead
   of returning None).
3. **flag_image_check**: the memory branch — operand value = the
   pinned constant (known by construction), ebp from the pre-image,
   displacement from the instruction, then the standard theorem
   (`cmp m32, imm8` → CF/OF/ZF/SF/PF from (mem - 0)).
4. **Landing**: re-run d2cmp 0x6fe210fb under the extended policy —
   it should verify (the FAIL was the comparator having no source for
   the operand, not a real divergence); then the refresh pattern
   (family re-cite + pins + doc fold).

## Earlier hypothesis (superseded by the --cases discovery)

The harness change (log setup writes / snapshot the stack page) is NOT
needed — retract that recommendation. The write log itself remains
operand-blind because the operand was seeded before the window; the
case generator is the right place to pin it.

## Blast radius (observed so far)

- d2cmp-widen2 0x6fe210fb: FAIL at seed 0 / 20001 under the wrapper —
  the memory-form cmp row this fix would verify.
- The other memory-form producers flagged in
  FLAG_POLICY_DIVERGENCE.md (widen6 witnesses) fold the same way once
  the harness exposes their argument pages.

## What the repro proved

- The write-log format and the operand-address derivation
  (ebp from the pre-image + displacement) are proven working code
  (repro.py): 907 write-log entries, ZERO covering [ebp+0xc] — which
  led to the --cases discovery above (the value was never in the
  window; it must be pinned by the case generator).

## The remaining gap, named by the real-row probe (2026-10-13, root)

Re-probe of the widen5 memory-form sub producer 0x6fb86df0 @40001 x2
(w83-ulfold/d2client-widen5-memsub-probe-r1/r2): STILL fails seed 3,
byte-identical both runs — "prefix divergence: after 0x6fb86e4b: PF:
expected 0 got 1; SF: expected 0 got 1". The row is NOT a flag-record
UNSAT (the refresh-72 branch's class) — it is a PREFIX DIVERGENCE: the
lifted TU computed different live flags than the oracle at the
producer, and compare.prefix_check (the stream-comparison path) does
not consult the page snapshot. The refresh-72 branch covers the
flag_artifact record path; the prefix-divergence path for memory-form
producers needs the same pages consultation in compare.prefix_check
(the wrapper already wraps prefix_check, so the mechanism is proven
implementable). Recorded as the follow-up; the unit-tested record-path
coverage stands.

## The prefix_check wiring plan (next tick, fresh context)

Where: compare.py prefix_check's final fail exit (line ~610, the
`return "fail", f"prefix divergence: ..."` after the dead-flag branch).

What: when tri["pc"] is not None AND the differing "what" flags include
PF/SF/CF/ZF/OF-style images, decode the producer at tri["pc"] via
run.flag_spec; if it decodes to a covered memory-form arithmetic class
(sub/add/cmp [base+disp], imm — dword base-only), call
run.flag_image_check with the LIFTED images at the divergence index and
the oracle page snapshot (er.pages — the attribute run.py already
reads). UNSAT -> the lifted image is a proven stale/wrong record:
classify record-artifact with the theorem witness in the triage dict
(mirroring the refresh-49 cmp row's classification, which went through
the record path and verified RA x2). SAT or uncovered -> the fail
stands, unchanged.

Data needed at the call site: the divergence index into cut_e/cut_l
(first_divergence's tri or dead_flag_data's first_index pattern) for
the pre-image GPRs (the base register value), and `pages` — prefix_check
gains a `pages=None` parameter; run.py's two prefix_check call sites
pass opages = getattr(er, "pages", None) (the same attribute the
record path uses).

Tests: extend flag_policy_test's pair-level coverage (a synthetic
memory-form sub divergence whose lifted PF/SF claim is UNSAT given the
pinned page -> record-artifact) + the real-row gate: the widen5
0x6fb86df0 @40001 probe x2 must flip fail -> record-artifact
(build/w83-ulfold/d2client-widen5-memsub-probe-r1/r2 is the
failing baseline).

## Implementation details learned (2026-10-13, root — for the next tick)

- CIRCULARITY: compare.py cannot import run.py (run imports compare).
  prefix_check gains injected callbacks instead:
  `flag_spec_fn=None, flag_image_check_fn=None` — run.py's call site
  (line ~868, the single prefix_check call) passes its own
  flag_spec/flag_image_check + pages=getattr(er, "pages", None).
  The promoted wrapper's _verified(er, lr, ops, mnem=..., **kw)
  forwards kw, so the wrapper needs no change.
- PRE-IMAGE: the divergence index = the first i where
  cut_l.trace[i][0] == tri["pc"]; the pre GPR dict =
  {n: cut_l.trace[i][1][0][j] for j, n in enumerate(GPRS)} (compare.py
  already has _FLAG_OFF; the regs list is GPRS-ordered). The LIFTED
  claimed flag images = cut_l.trace[i][1][1] (a name-keyed dict).
- CLASSIFICATION: flag_image_check(...) == "unsat" -> return
  ("record-artifact", why + the theorem witness, dict(tri,
  mem_record=...)); "sat"/"uncovered" -> the fail stands unchanged.
  The pre-image is the LIFTED side's own trace entry (the theorem
  judges the lifted record against ITS OWN operand images).
- TEST: flag_policy_test's FakeImage pattern (run.G["image"]) covers
  the flag_spec decode in unit tests; build the synthetic pair via the
  existing result()/rec() helpers with a memory-form sub producer.

## The wiring LANDED (2026-10-13, refresh-73; run.py bad0422b / compare.py d2b263ce)

prefix_check gains flag_spec_fn / flag_image_check_fn / pages (injected
by run.py's call site); the fail exit now consults the theorem for
covered memory-form sub/add/cmp producers at the divergence site:
LIFTED images UNSAT for their own operand images -> record-artifact
with the witness; sat/uncovered -> the fail stands. Wrapper bug found
+ fixed: _verified dropped **kw (the new params never reached
prefix_check — that is why probe2 was identical to probe1).

REMAINING (next tick, instrumented): probe3 (with the wiring live)
STILL fails with the original signature. The branch does not classify —
three candidate causes to instrument: (a) flag_spec(0x6fb86e4b) does
not decode to a covered mem form (the sub may be register-form — the
"memory-form" attribution came from the old probe's p-code suspects);
(b) tri["pc"] is not the producer pc the decode needs; (c) the theorem
returns sat — meaning the LIFTED flags are CORRECT for the operand and
the divergence is genuine (oracle-side artifact or a real defect).
Debug: print spec/tri/pages at the branch for seed 3 and decide.
Suites green (flag_policy / canonical / d2cmp / d2client_widen5).

## The probe3 cause FOUND (2026-10-13, capstone decode of the sandbox image)

The producer at 0x6fb86e4b is `sub ecx, dword ptr [esp + 0x2c]` —
**register-destination, memory-SOURCE**: the reverse form of every
covered class (the landed branches cover dst-mem vs imm only; the
register-form branches require src reg/imm). flag_spec/flag_image_check
leave reg-dst/mem-src uncovered -> the divergence stands.

The extension spec (next tick): in flag_image_check, cover
sub/add/cmp where dst is a REGISTER and src is mem-form (base-only
dword): the operand value = the page snapshot at pre[src_base] + disp
(same soundness), b = pre[dst reg]; res = b - a (sub) / b + a (add);
the result WITNESSES in the destination register (post[dst] == res —
stronger than the dst-mem forms, which have no GPR witness); CF: sub
borrows (b < a), add carries; OF signed theorem; SZF(res). cmp: same
flags, no witness. Also cover dst-mem/src-reg while there (operand
from pages, reg from pre, no GPR witness). Then the real-row gate:
0x6fb86df0 @40001 x2 should flip fail -> record-artifact
(probe3 is the failing baseline).

## Refresh-74 state (2026-10-13): the orientation fix landed; the real-row classification still not firing

The unified branch's reg-dst orientation bug FIXED (it treated the
memory value as the minuend — sub ecx,[mem] computed mem - ecx; now
x,y = (b,a) when dst is a reg: the register is the minuend). 2 unit
tests added (the 0x6fb86e4b shape sat/unsat + the result-witness
uncovered). Suites green (flag_policy / canonical pin run.py bd11e6cb).

probe4 (with everything live) STILL fails with the original signature —
the branch does not classify on the real row. Next tick: instrument the
branch (print spec/tri-pc/pages-keys/theorem verdict for seed 3) and
check, in order: (a) flag_spec_fn(0x6fb86e4b) under the wrapper — does
G["image"] decode there; (b) tri["pc"] == 0x6fb86e4b exactly; (c) the
theorem verdict — uncovered (page missing?) or sat (the lifted flags
are CORRECT for the operand -> a genuine oracle divergence, a
different class entirely).

## The instrumented probe (2026-10-13, probe5/6 — D2R_MEMDEBUG staged in compare.py)

The branch fires CORRECTLY: pc=0x6fb86e4b, spec=('sub', 32, ('reg', 1),
('mem', 4, 44), None), pages=56 mapped, idx=30, what=['PF','SF'] — but
the theorem never runs: the successor state is beyond BOTH cut traces
(idx 30 = the last cut entry). The successor lookup now falls back to
the full lr.trace — still None: len(lr.trace) == 31 exactly (the lifted
run's step limit stopped it at the boundary). The boundary-index
convention of first_divergence's records (pre-state vs post-state, and
where the lifted PF=1 image actually lives) is the one remaining
unknown — read first_divergence's walk + the rec() convention next
tick; the oracle's et[31] holds the true post state and the LIFTED
side's claimed image may need the harness's flag-record (the
artifact-log path) instead of the trace.
The D2R_MEMDEBUG instrumentation is committed (env-gated, silent by
default) — leave it until the classification lands.

## The classification path is LIVE (2026-10-13, probe17-19; compare.py generalized condition + FLAGS-order lf + the succ fallback via lt)

probe19: the branch fires, extracts (pre ECX=0x214-class, the successor
regs/flags), computes the theorem, and honestly returns uncovered —
"the record does not witness the result": the page-snapshot dword at
[esp+0x2c] does NOT reproduce the common ECX result, i.e. THIS row's
operand IS written inside the traced window (unlike the d2cmp
pre-window-seeded row the snapshot soundness was proven on). The
correct operand source for in-window-written operands: the record's
WRITE LOG — the latest covering write before the producer (the lookup
is already implemented in build/w82-memform/repro.py: 907-entry walk,
(eip, addr, size, value) format). NEXT: thread the write-log lookup
into flag_image_check's memory branch (snapshot first, write-log
override), then the real-row gate.
Bugs fixed en route: _FLAG_OFF holds BYTE OFFSETS (512+) — the trace
flags tuple is 7 entries in FLAGS order (use enumerate(FLAGS)); the
wiring condition generalized to any mem operand orientation; the succ
fallback reads the collapsed lt (the raw trace's records have a
different shape). D2R_MEMDEBUG instrumentation stays staged.

## LOST-WORK NOTE (2026-10-13, root — context exhaustion)

The final turn's `git checkout run.py` discarded two UNCOMMITTED
run.py changes: (1) the branch consolidation (the unified
memory-operand sub/add/cmp branch replacing the separate refresh-49/72
branches + the dead-code removal + the reg/logic-op mem-src guards —
flag_policy_test was green on it), and (2) the mem_operand override
parameter on flag_image_check (the write-log operand source). The
consolidation must be re-applied FIRST (it was green: flag_policy OK,
canonical OK modulo the run.py sha pin), then the write-log source:
flag_image_check(+mem_operand) — prefix_check resolves the operand as
the write log's latest covering write before the producer (excluding
the producer's own result write by eip), falling back to the page
snapshot.

## M1/M2 COMPLETE (2026-10-13, refresh-75, a1270c0e/6111a040)

The write-log operand source landed: compare.prefix_check resolves the
memory operand from the record write log's latest covering write before
the producer (the producer's own result write excluded by eip;
byte-offset extraction), falling back to the page snapshot.
flag_image_check accepts the mem_operand override. The real-row gate:
the widen5 0x6fb86df0 @40001 probe x2
(d2client-widen5-memsub-probe22/23) — the seed-3 prefix divergence
classifies RECORD-ARTIFACT ("the lifted image after 0x6fb86e4b is UNSAT
for its own operand images: PF/SF"), x2 identical, ZERO pass->X. The
canonical pins track run.py fd8c3ed5 / compare.py e8bc6fc0. The
FLAG_POLICY memory class is fully covered: cmp (refresh-49), sub/add
dst-mem (refresh-72), all orientations via the prefix path
(refresh-73/75). Suites green; repo_guard clean.

## The lane-test fold-debt inventory (2026-10-13, full sweep at cb097eed)

The aggregate gate is green (36 PASS runtime/, exit 0), but 15 lane
suites fail on stale fold pins — each cited report carries an in-place
fold (refreshes 43-71) while the lane test's rerun-stability /
verdict-table pins predate it. The fix per suite is the established
documented-moves pattern (see d2gfx_difftest/d2gdi_widen2/d2net_widen2/
d2launch_widen2/d2mcpclient_widen2/d2client_widen3/d2vidtst_difftest/
d2common_w3/d2direct3d x2 — all landed green):

bnclient_difftest (1), bnclient_widen2 (1), branchind_closure (3:
gameexe/storm-gated folds), d2client_difftest (1), d2client_widen2 (1),
d2gdi_difftest (1), d2glide_difftest (1), d2glide_widen2 (4),
d2multi_difftest (4), d2net_difftest (1), d2win_difftest (1),
d2win_widen2 (1), fog_w3 (4), fog_widen2 (1), gameexe_verified_sweep
(2). All are rerun-stability or shape pins — no semantics questions.
Est. ~5-10 min each with the pattern.

## INVENTORY CLOSED (2026-10-13, e15b09c9)

The full wave2 sweep is GREEN — zero FAILED suites. 11 cleanup commits
cleared all 15 inventoried suites (the documented-moves pattern
throughout; the fog_widen2/fog_w3 tool-succession lineages extended to
the current generations). Every wave2 lane suite now matches its
cited report's in-place fold state.

Independent re-verification (2026-10-13, test sub-agent, at
1a22ece7): all 15 inventoried suites re-run exit 0 / OK with zero
skips — branchind_closure (11 tests), d2glide_widen2 (14),
d2glide_difftest (18), d2gdi_difftest (18), d2multi_difftest (20),
d2net_difftest (20), d2win_difftest (17), d2win_widen2 (23),
d2client_widen2 (15), d2client_difftest (16), fog_w3 (18),
fog_widen2 (17), gameexe_verified_sweep (12), bnclient difftest +
widen2; canonical_corpus_report 38 tests OK. No fold-pin debt
remains; nothing further to fix.

## The corpus sweep through the new policy (2026-10-13, research sub-agent)

All five known memory-form / FLAG_POLICY_DIVERGENCE witness producer
rows re-probed under the landed policy (run.py fd8c3ed5 / compare.py
cb097eed) via the promoted wrapper
(tools/recomp/difftest/wrappers/verify_deadflag.py, `--seeds 8`,
x2 fresh workdirs, `--pcode/--meta/--pe` from each family's cited
report meta.inputs, the fp80 lifter snapshot from the family dir;
widen6 rows on the cited sandbox D2Client.dll f9cb265e…). Candidates
from the lane docs + tests grep ("memory-form") and
FLAG_POLICY_DIVERGENCE.md §4:

| row | family | producer (site) | window/seed | policy path | r1 | r2 |
|---|---|---|---|---|---|---|
| 0x6fb86df0 | d2client-widen5 | `sub ecx,[esp+0x2c]` @ `0x6fb86e4b` | 40001 s3 | prefix (mem-form) | RECORD-ARTIFACT | RECORD-ARTIFACT |
| 0x6fb99f76 | d2client-widen6 | `cmp dword ptr [ebp+0xc],0` @ `0x6fb99f7c` | 40001 s2 | prefix (mem-form) | RECORD-ARTIFACT | RECORD-ARTIFACT |
| 0x6fb9aea8 | d2client-widen6 | `neg ebx` @ `0x6fb9aec1` | 40001 s2 | record (unary neg branch) | RECORD-ARTIFACT | RECORD-ARTIFACT |
| 0x6fb9d08d | d2client-widen6 | `dec ebx` @ `0x6fb9d094` | 20001 s2 | record (unary dec branch) | RECORD-ARTIFACT | RECORD-ARTIFACT |
| 0x6fe210fb | d2cmp-widen2 | `cmp dword ptr [ebp+0xc],0` @ `0x6fe21101` | 20001 s0 | prefix (mem-form) | RECORD-ARTIFACT | RECORD-ARTIFACT |

Workdirs: `build/w83-ulfold/{d2client-widen5-memsub,
d2client-widen6-memcmp, d2client-widen6-neg, d2client-widen6-dec,
d2cmp-widen2-memcmp}-sweep-r1/r2`. Verdict + why strings byte-identical
x2 everywhere; zero pass->X (non-diverging seeds unchanged; the neg
row's §11 seeds upgrade to pass-deadflag under the wrapper's
verified-deadflag policy, its documented behavior).

Controls hold: the validated widen5 row reproduces the probe22/23
classification verbatim, and the d2cmp row re-cites refresh-49 (now via
the prefix path — same class, why ends "the memory-form record class,
MEMFORM_FIX.md"; refresh-49 went through the record path).

NEW record-artifact classifications — candidates for a future refresh
fold (recorded ONLY; no cited report, pin, or verdict table touched):

- d2client-widen6 `0x6fb99f76` @40001 — the memory-DESTINATION cmp row
  (gap M2 witness; §11 UL at its landed generation): the doubled-window
  fail classifies through the refresh-73/75 prefix path ("the lifted
  image after 0x6fb99f7c is UNSAT for its own operand images: CF image
  requires 0 record claims 1; PF image requires 1 record claims 0").
- d2client-widen6 `0x6fb9aea8` @40001 — the `neg` row (gap U witness):
  classifies through the record path's unary branch
  (flag_artifact; artifact-log 1 entry x2: "SF image requires 1,
  record claims 0").
- d2client-widen6 `0x6fb9d08d` @20001 — the canonical corpus's only
  named DIVERGED row: classifies RECORD-ARTIFACT x2 through the record
  path's unary dec branch ("lifted flag record after 0x6fb9d094 (dec)
  is UNSAT for its own operand images: OF image requires 0 record
  claims 1; PF image requires 0 record claims 1"). The exact flip
  FLAG_POLICY_DIVERGENCE.md §PROPOSALS #1/#3 predicted (corpus
  DIVERGED 1 -> 0). Folding it moves the widen6/canonical pins
  (d2client_widen6_test FAIL_*, canonical_corpus_report_test
  named_fails + DIVERGED counts, D2CLIENT_WIDEN6.md verdict table) —
  the owners' move, not this sweep's.
