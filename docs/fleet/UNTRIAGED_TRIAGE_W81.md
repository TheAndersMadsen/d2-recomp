# UNTRIAGED_TRIAGE_W81 — a 28-row slice of the 217 UNTRIAGED rows, triaged

Worker: w81-untriaged (2026-10-12). Analysis only — no source edits, no
edits to `CANONICAL_CORPUS_REPORT.md` or any test/tool. Evidence run trees
live under `build/w81-untriaged/` (gitignored).

## Slice definition

**Family: d2client-widen6 — ALL 28 of its UNTRIAGED (untriaged-liveness)
rows.** Chosen because it is the single largest per-family UNTRIAGED
cluster in the canonical table (28 of 217), so results cluster on one PE
(D2Client.dll, base-install 1.14b bytes) and one frozen generation
(`d2l6-run`). 28 ≤ 40, within budget. The other 189 UNTRIAGED rows are
untouched.

- Frozen cited generation: `build/glm2-d2client-widen6/d2l6-run/report.json`
  (1280 rows; 28 UL, 2 fail, 2 RA; prefix 20001, 4 seeds, lifter
  `f044e808542f`, pcodelift sha256 `3006113e…`).
- Prior probe evidence re-read:
  `build/glm2-d2client-widen6/probe-seeds8-pfx20001/` (all 31 non-pass
  entries × 8 seeds at prefix 20001, default policy — all 28 UL rows
  re-witnessed UL, 27.2 s wall).
- Frozen per-seed §11 evidence extracted to
  `build/w81-untriaged/slice_widen6_frozen.json`.

## Method (first-hand reruns, corpus refresh convention)

Three reruns of the exact 28-row slice, same recipe as the frozen family
run (pcode `build/glm2-d2client-widen6/d2client/d2client_pcode.jsonl`, pe
`build/glm2-d2client-widen6/sandbox/D2Client.dll`, meta
`d2client_meta.json`, `--seeds 8 --jobs 3 --cache-dir "" --prefix 20001`,
nice -n 10), but on the **current live toolchain** (pcodelift sha256
`9fbe9f75…`, lifter hash `6dd67a113643`, runtime cpu.c `f318e00e218e`) —
the same "re-verify on the current lifter, assert ZERO pass→X, x2 stable"
convention the canonical refresh lanes use:

1. `build/w81-untriaged/w81-base-1/` — plain default policy (drift check).
2. `build/w81-untriaged/w81-ver-1/` — **verified dead-flag policy**, via
   the fleet wrapper `build/glm2-deadflag-comparator-rule/verify_deadflag.py`
   (wraps `compare.prefix_check` with `deadflag="verified"` per
   docs/fleet/DEADFLAG_COMPARATOR.md; witnesses frozen as data in
   `w81-ver-1/witness_data.jsonl`).
3. `build/w81-untriaged/w81-ver-2/` — rerun of (2) for x2 identity.

Launcher: `build/w81-untriaged/run.sh` (pasted commands in VERIFY below).

## Headline results (no REAL-DIVERGENCE-SUSPECT anywhere in the slice)

- **27 of 28 rows classify VERIFIED-DEADFLAG**: under the verified policy
  every row's verdict is `pass-deadflag` (x2 identical), each with ≥1
  seed whose dead-flag witness is frozen as data — pc/register/memory/
  call streams identical on both sides throughout the 20001-insn prefix;
  only elided dead flag images differ, every one constant until it
  re-converges. 97 witness records per run, sets byte-identical between
  ver-1 and ver-2.
- **1 of 28 rows classifies RECORD-ARTIFACT (proven)**: `0x6fb84940` —
  seed 1's lifted flag record after the `xor` at `0x6fb84997` is UNSAT
  for its own operand images (CF: image requires 0, record claims 1;
  ZF: image requires 1, record claims 0) with a byte-identical
  pc/reg/write/call stream — the same proven FLAG_POLICY class other
  families already named (bnclient `0x6ff2b240`, storm-gated
  `0x6ffdf230` seeds). Its other 7 seeds pass / pass-deadflag.
- **ZERO pass→X on the current lifter** (baseline run 1: all 28 stay
  `untriaged-liveness`, zero fail/flags/lift-trap) — the refresh
  precondition holds; nothing in this slice is a real divergence.
- **ZERO NEEDS-RERUN**: every row resolved first-hand at prefix 20001.

## Per-row classification table

Verdict columns: frozen = `d2l6-run/report.json`; base = `w81-base-1`
(default policy, current lifter); ver1/ver2 = verified-policy runs.
Evidence key per row: `[V]` = witness record in
`build/w81-untriaged/w81-ver-{1,2}/witness_data.jsonl` (trace_pc0 =
entry VA); `[A]` = `build/w81-untriaged/w81-ver-1/artifact-log.jsonl`.

| # | entry | name | insns | frozen | base | ver1 | ver2 | classification | justification | evidence |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 0x6fad24d0 | FUN_6fad24d0 | 85 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (OF/PF/SF/ZF), witnessed equal live state | [V] w81-ver-1/2 |
| 2 | 0x6fad25b0 | FUN_6fad25b0 | 62 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF/PF/SF/ZF), witnessed | [V] |
| 3 | 0x6fad2670 | FUN_6fad2670 | 62 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (PF/SF/ZF), witnessed | [V] |
| 4 | 0x6fad7ef0 | FUN_6fad7ef0 | 144 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (all five), 19975-insn witnessed prefix | [V] |
| 5 | 0x6fad8160 | FUN_6fad8160 | 136 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (PF/ZF), witnessed | [V] |
| 6 | 0x6fada100 | FUN_6fada100 | 21 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (OF/PF/SF), witnessed | [V] |
| 7 | 0x6fadbd10 | FUN_6fadbd10 | 58 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF/PF), witnessed | [V] |
| 8 | 0x6fadc510 | FUN_6fadc510 | 30 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF/PF/SF/ZF), witnessed | [V] |
| 9 | 0x6fadc590 | FUN_6fadc590 | 120 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF/PF/ZF), witnessed | [V] |
| 10 | 0x6fae8e70 | FUN_6fae8e70 | 70 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF/PF/SF/ZF), witnessed | [V] |
| 11 | 0x6faecaf0 | FUN_6faecaf0 | 73 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (all five), witnessed | [V] |
| 12 | 0x6fb00890 | FUN_6fb00890 | 67 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | full 20001-insn prefix agreement, only dead images differ | [V] |
| 13 | 0x6fb00990 | FUN_6fb00990 | 141 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (all five), witnessed | [V] |
| 14 | 0x6fb15c40 | FUN_6fb15c40 | 107 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (OF/PF/SF/ZF), witnessed | [V] |
| 15 | 0x6fb2b920 | FUN_6fb2b920 | 71 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF/PF/ZF); all 8 seeds verify | [V] |
| 16 | 0x6fb30f30 | FUN_6fb30f30 | 79 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (all five), witnessed | [V] |
| 17 | 0x6fb56f10 | FUN_6fb56f10 | 156 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (all five), witnessed | [V] |
| 18 | 0x6fb84940 | FUN_6fb84940 | 100 | UL | UL | record-artifact | record-artifact | RECORD-ARTIFACT | seed 1 xor @0x6fb84997 record UNSAT for its own CF/ZF images, stream identical — proven stale-record artifact, not lifted semantics; 7/8 seeds pass/pd | [A] w81-ver-1/artifact-log.jsonl |
| 19 | 0x6fb84ea0 | FUN_6fb84ea0 | 83 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF/PF/ZF), witnessed | [V] |
| 20 | 0x6fb84fd0 | FUN_6fb84fd0 | 100 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF/PF/ZF), witnessed | [V] |
| 21 | 0x6fb996a9 | FUN_6fb996a9 | 22 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF); 7/8 seeds verify + 1 pass-prefix | [V] |
| 22 | 0x6fb997a1 | FUN_6fb997a1 | 14 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (PF), witnessed | [V] |
| 23 | 0x6fb99f76 | FUN_6fb99f76 | 51 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | full 20001-insn prefix agreement, only dead images differ | [V] |
| 24 | 0x6fb9aea8 | FUN_6fb9aea8 | 64 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (CF/OF/PF/SF); 7/8 seeds verify — seed 6 inconclusive is a harness prefix-boundary log-length artifact (no-evidence input), not a divergence | [V] |
| 25 | 0x6fb9d05c | FUN_6fb9d05c | 22 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (OF/PF), witnessed | [V] |
| 26 | 0x6fb9f2c1 | FUN_6fb9f2c1 | 135 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (all five), witnessed | [V] |
| 27 | 0x6fba181b | FUN_6fba181b | 43 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | dead-image-only prefix (PF/SF), witnessed | [V] |
| 28 | 0x6fba1bbe | FUN_6fba1bbe | 57 | UL | UL | pass-deadflag | pass-deadflag | VERIFIED-DEADFLAG | full 20001-insn prefix agreement, only dead images differ | [V] |

## Summary count

| classification | rows |
|---|---|
| VERIFIED-DEADFLAG | 27 |
| RECORD-ARTIFACT (proven, FLAG_POLICY UNSAT-record class) | 1 |
| RESOLVED-VERIFIED | 0 |
| NEEDS-RERUN | 0 |
| REAL-DIVERGENCE-SUSPECT | 0 |
| **total (slice)** | **28** |

Canonical-denominator impact if folded (proposal only — NOT applied):
d2client-widen6 UNTRIAGED 28 → 0, VERIFIED-DEADFLAG 0 → 27,
RECORD-ARTIFACT 2 → 3, corpus UNTRIAGED 217 → 189. The canonical
FAMILIES entry for d2client-widen6 would re-cite a verified-policy
generation the way bnclient-widen2 cites `bnc2-ver-20001`; that fold
belongs to the canonical-report owner.

## Scope honesty

- Isolated bodies under the harness stub policy, per-family seed recipe —
  corpus evidence, not boot evidence.
- Reruns are on the CURRENT toolchain (pcodelift `9fbe9f75…`, lifter hash
  `6dd67a113643`), not the frozen `d2l6-run` snapshot
  (`f044e808542f`/`3006113e…`); the `w81-base-1` default-policy run is
  the ZERO-pass→X assertion that makes the current-lifter re-verification
  valid per the refresh convention.
- Row-level verdicts under the verified policy are x2 identical
  (ver-1 == ver-2, per-row and witness-set identity asserted above).
- 0x6fb9aea8 seed 6 and 0x6fb996a9 seed (1 of 8) outcomes are recorded
  honestly in the table; neither changes the row-level verdicts.
