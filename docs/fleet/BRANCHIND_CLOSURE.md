# BRANCHIND_CLOSURE — the two "permanent" BRANCHIND census gaps verify

**Root finding (2026-10-10):** an UNRESOLVED BRANCHIND in the Ghidra
p-code export (`jumptables targets=[] resolved=false`) is NOT an
unliftable body. Both named permanent gaps lift and verify outright
under the CURRENT harness — zero tooling changes. The gate was the
census/selection policy (`computed_jump: true` → exclude), not the
lifter or the runtime.

## The two bodies, decoded from module bytes

- **D2Launch `0x6fa71ba0`** (66 B, base 0x6FA70000): a **vtable
  tail-jump** — `mov eax,[0x6fa96c64]; jmp dword [eax+0x10]` after two
  IAT calls and an object-store sequence. The dispatch target is
  runtime data (an object's slot), not a static jump table.
- **D2MCPClient `0x6fa54298`** (74 B): an **IAT tail-jump** chain —
  `cmp eax,-2/-3/-4` special-case handling, sets the module's
  `0x6fa63114` flag, then `jmp dword [0x6fa570f4]` /
  `jmp dword [0x6fa570f0]` (IAT slots), with a final `ret`.

## Why the harness already handles this

The lifted TU emits `d2r_dispatch` for CALLIND/BRANCHIND: the target
is read at RUNTIME from guest state (LIFTER.md §2). The difftest seeds
both sides with identical deterministic memory; the oracle emu and the
lifted TU take the same dynamic dispatch. The body was only ever
excluded because the Ghidra export could not name a STATIC target —
which the runtime dispatch never needed.

## Probes (lifter 7d15b2ff, seeds 4/base 0, prefix 20001, x2 stable)

| body | path | verdict | seeds |
|---|---|---|---|
| D2Launch `0x6fa71ba0` | `build/glm2-d2launch-widen2/cj-probe{,2}/report.json` | pass ×2 | 4/4 `emu=ok, lifted=ok` |
| D2MCPClient `0x6fa54298` | `build/glm2-d2mcpclient-widen2/iat-probe{,2}/report.json` | pass ×2 | 4/4 `emu=ok, lifted=ok` |

Commands in `docs/fleet/status/glm2-root-branchind-closure.md`. The
D2Launch body was absent from the w3 corpus export (22-row slice) and
entered via the existing `--supplement` merge path
(`d2launch_cj_supplement.jsonl`, built from the 23-function census
export `d2lw3_pcode.json`). The D2MCPClient body was ALREADY in the
module export (`d2m2_pcode.jsonl`) — only the selection skipped it.

## Census closures

- **D2Launch non-thunk census: 233/233 — FULLY CLOSED** (the widen2
  doc's "permanent named gap" is superseded).
- **D2MCPClient: 162/162 — FULLY CLOSED** (the widen2 doc's gap is
  superseded; the proposed "jump-table harness capability lane" is
  unnecessary — the capability already exists).

## Standing rule

Before naming any body a permanent gap, probe it through the harness
as-is (`--funcs <entry>` [+ `--supplement` when the export lacks it]).
"Export cannot resolve the target statically" and "the harness cannot
verify the body" are different claims; only the second justifies a gap.

## Sweep (2026-10-10, root): 181 census-gated bodies mapped; Storm probed

The census sweep across all module censuses maps **181 gated bodies**
(`computed_jump: true`, deduped across census generations):

- Game.exe corpus: ~110 (clusters of 10/14-byte bodies at 0x4bae60+,
  0x4bed40+, 0x4bba80+, the 0x4d2c70 242B body, 0x6bd780 at 2160B, …)
- d2gfx 13, d2client 6, storm 3, d2cmp 4, d2game 4, d2vidtst 4,
  d2launch 1 (closed above).

Recurring size signatures (45/7/7 + 114 across d2client, d2cmp,
d2game, d2vidtst, d2gfx) indicate the SAME MSVC routines duplicated
per module — one probe generalizes per idiom.

None of the gated bodies are present in any existing corpus export —
they were excluded at Ghidra export time. `export_pcode.py` accepts
per-address filter args, so each module's set exports in one
persistent-project run (~18 s, e.g. storm via
`run_headless.sh -k storm114b-b24 <dll> export_pcode.py out.json
0x6ffb5b60 0x6ffbb320 0x6ffdf230`).

**Storm probe** (`build/glm2-storm-module-difftest/gated-probe{,2}/`,
supplement `storm_gated_supplement.jsonl`, lifter 7d15b2ff, seeds 4,
prefix 20001, x2 stable):

| body | size | verdict |
|---|---|---|
| `0x6ffb5b60` | 739 B | **VERIFIED-IDENTICAL** ×4 |
| `0x6ffbb320` | 644 B | **VERIFIED-IDENTICAL** ×4 |
| `0x6ffdf230` | 45 B | non-pass, classified: 3 seeds RECORD-ARTIFACT ("lifted flag record after 0x6ffdf233 (add) is UNSAT for its own operand" — the named record class), 1 seed §11 UL |

Zero fail / lift-trap / compile-error. The 45B body's shape is the
recurring idiom — its record classification likely generalizes.

## Idiom-set sweep (2026-10-10, root): d2cmp + d2game + d2vidtst — 11/12 verify

The recurring idiom set (45B + 7B + 7B + 114B per module; each
module's filtered export: 258 ops / 20 distinct ops — the same MSVC
routines) probed in three modules, lifter 7d15b2ff, seeds 4, prefix
20001, all x2 stable (`gated-probe{,2}` per module; d2game uses
`gated-probe-clean{,2}`):

| module | bodies | verdict |
|---|---|---|
| D2CMP | `0x6fe20e90` `0x6fe20ec4` `0x6fe20ecb` `0x6fe21086` | **4/4 VERIFIED-IDENTICAL** |
| D2Game | `0x6fd207f8` `0x6fd2082c` `0x6fd20833` | **3/3 VERIFIED-IDENTICAL** |
| D2VidTst | `0x0040665a` `0x0040668e` `0x00406695` `0x00406850` | **4/4 VERIFIED-IDENTICAL** |

The **114B hold-out**: D2Game's `0x6fd209ee` has hostile seeds (2
inconclusive oracle fault-esp at wild addresses, 1 pass, 1 lifted
memtrap) while the SAME routine verifies in D2CMP (`0x6fe21086`) and
D2VidTst (`0x00406850`) — a case-derivation problem, not semantics.
The idiom itself is verified; the instance needs pointer-aware seed
cases (`--cases`).

Seed note: in the idiom sweep, `inconclusive` seeds are oracle
fault-esp inputs (the harness's random register seeds send a pointer
through a wild dereference on the emu side); they contribute no
evidence either way and are excluded from the row verdict. Pass rows
witness the seeds where both sides completed identically (ok/ok) or
faulted identically (fault/memtrap).

## D2Client (2026-10-10, root): 6/6 verify — the sweep's cleanest module

D2Client's six census-gated bodies (124B, 167B with SIX BRANCHINDs —
2 Ghidra-resolved — and the 45/7/7/114 idiom set) all verify
VERIFIED-IDENTICAL ×2 (`build/glm2-d2client-widen2/gated-probe{,2}/`,
supplement `d2client_gated_supplement.jsonl`), every seed pass ok/ok.
Filter args `0x6fae4fe0 0x6fafdc60 0x6fb99d0b 0x6fb99d3f 0x6fb99d46
0x6fb99f01` against persistent project `d2client114b-w2`. Canonical
refresh-21 (d2client-gated). Remaining gated pools: d2gfx 13,
Game.exe ~110.

## D2Gfx (2026-10-10, root): 13/13 verify — the sweep's largest DLL pool

All thirteen census-gated bodies verify VERIFIED-IDENTICAL ×2
(`build/glm2-d2gfx-widen2/gated-probe{,2}/`, supplement
`d2gfx_gated_supplement.jsonl`): the 8B `jmp [eax+d]` trio
(0x6faa3c10/30/50), the 20B/19B pair (0x6faa3f20/3f50), 102B
0x6faa41f0, 11B 0x6faa4c70, the 42B pair (0x6faa4c80/4e40), and the
45/7/7/114 idiom set (0x6faa5595/c9/d0/578b). A few oracle fault-esp
seeds are inconclusive (no-evidence inputs). Filter args against
persistent project `d2gfx114b-b44`. Canonical refresh-22
(d2gfx-gated). Remaining gated pool: Game.exe ~110.

## Game.exe (2026-10-10, root): 101/102 verify — the gated program CLOSES

The final pool: Game.exe's 102 census-gated bodies exported in ONE
filtered run (persistent project `gameexe114d-g44`; 111 BRANCHINDs,
7 Ghidra-resolved; 9,269 ops) and probed as-is
(`build/glm2-gameexe-corpus/gated-probe{,2}/`, supplement
`gameexe_gated_supplement.jsonl`, lifter 7d15b2ff, seeds 4, prefix
20001, x2 stable): **101 VERIFIED-IDENTICAL + 1 §11
UNTRIAGED-LIVENESS** (`0x4f6830`, the dead-flag prefix class — the
same re-witness treatment as d2gfx 0x6faa1970 applies if wanted).
ZERO fail / lift-trap / record-artifact. Mean oracle coverage 85%;
67 bodies at 100% coverage.

**The 181-body gated program is fully evidenced**: both named
permanent gaps, storm (2 V + 1 classified RA), the idiom set
(11/12 V + the d2game seed-environment hold-out), d2client 6/6,
d2gfx 13/13, Game.exe 101 V + 1 §11 UL. The census policy that
excluded them at export time discarded 170+ verifiable bodies;
every future export should include computed_jump bodies.

## Re-witness probe: Game.exe 0x4f6830 at 3× prefix (2026-10-10)

Per the standing rule, `0x4f6830` (the sweep's one §11 UL row) was
re-witnessed at prefix 60001, ×2
(`build/glm2-gameexe-corpus/gated-probe3x-{1,2}/`): the verdict
becomes **inconclusive** — "unequal write/call log lengths at the
prefix boundary". Reading: the §11 agreement window ends at ~15,717
instructions; beyond it the observable stream no longer aligns, and
the body does not terminate under seeded state (every seed runs to
the instruction limit). So §11 UNTRIAGED-LIVENESS at the canonical's
20001 cut is the TERMINAL classification for this row — the 20001
witness (identical pc/regs/writes/calls throughout) stands, no
upgrade is claimable, and a full-run pass would require
pointer-aware `--cases` that make the body terminate. The canonical's
gameexe-gated citation (prefix 20001) is exactly right as-is.

## UL re-witness harvest (2026-10-10, root): round 1 — fog stable,
## d2common RA-reclassified; the RA class characterized

Harvest recipe: `--only-failed <cited report> --verdicts
untriaged-liveness --merge --prefix 60001`, ×2.

- **fog-w1** (`fog1-run4-succ`): ZERO movement — all 11 UL rows are
  prefix-stable; the family stands as cited.
- **d2common-w2** (`d2w2-run4-succ`): 4 of 11 UL rows reclassify to
  RECORD-ARTIFACT at 60001 (0x6fdb8cf0, 0x6fdca7a0, 0x6fdc7f70,
  0x6fdafc50 — one RA seed each). Re-run on the CURRENT lifter
  (`ra4-currentlifter`, 7d15b2ff, 60001): **all 4 still fire RA on
  the same single-seed pattern (3 pass + 1 RA)** — so this is NOT an
  old-lifter artifact.
- **Characterization**: the RA why-text names it — "lifted flag
  record after 0x6fdb8cf4 (sub) is UNSAT for its own operand images …
  the pc/register/write/call stream is identical on both sides, so
  the divergence is a stale dead-write image". The RA detector is
  witnessing the DEAD-FLAG ELISION class through record-formula
  inconsistency: a stale flag image (its store provably elided)
  attributed to a later instruction's record yields an impossible
  record evaluation. Identical stream ⇒ architecturally sound, same
  class as §11 — the longer budget just lets the comparator name it
  more precisely. With storm's `0x6ffdf230`, five functions expose
  it; all are classified non-pass rows either way.

Harvest conclusion so far: prefix extension on old-lifter generations
yields one outright upgrade (d2lang 0x6fc419a0, refresh-24) and
preciser names for already-benign rows — not new defects. The bigger
lever for the remaining ~150 UL rows is current-lifter re-generation
of the large families (lane-sized jobs).

## The idiom hold-out closes (2026-10-10, root): D2Game 0x6fd209ee +
## a harness sentinel-parity fix

The 114B body's deep path is a **stack-switched coroutine resume**:
it derefs [arg0+4], masks 0x66, writes 1 through [[arg1+0xc]+0x24],
pushes eight args, calls an IAT stub, then resumes a context —
`ESP = [ctx+0x1c]; EBP = [ctx+0x20]; BRANCHIND [ctx+0x18]`. Random
seeds send every deref wild (the oracle fault-esp class); two
pointer-aware `--cases` (branch taken + skipped, scratch pinned in
the harness's stack region — `mem` overlays may not touch the PE
image) let both paths run to completion.

First run: seeds 0/2 pass, seeds 1/3 fail — the lifted TU routed the
resume `BRANCHIND` to the return sentinel through `dt_stub` (stub-call
log + random stub-triple in EAX) while the oracle ends cleanly
(emu.py `on_outside`). **Harness parity fix** (harness.c):
`d2r_dispatch`/`d2r_call_extern` now treat any control transfer to
`DT_RET_SENTINEL` (0xFEFE0000, state.py) as a clean activation end —
no log, no triple. Harness suite 24/24; the check can only affect
transfers that would previously have mismatched.

Result: `build/glm2-d2game-widen2/114b-cases{,2}/` — **0x6fd209ee
VERIFIED-IDENTICAL ×2, all seeds ok/ok**. The 45/7/7+114 idiom set is
now verified in ALL THREE modules (d2cmp 4/4, d2vidtst 4/4, d2game
4/4 with cases). Canonical next: fold the d2game-gated family's
citation forward with the cases corpus (or add it as a sibling row).

## The alt-entry capability fix (2026-10-10, root): the trap opens —
## and reveals a real divergence beneath it

The `0x6fe20070` trap (intra-body computed jump 0x6fe2012f) is fixed
MECHANICALLY by the designed extension point: a one-line
`alt_seeds` supplement (`d2cmp_intra_alt_supplement.jsonl`) —
fnindex skips it, `_load_module` seeds module-level `alt_seeds`,
`compute_alt_entries` grants self-ownership (the target is an
instruction start of exactly one body), and the lift emits the
`b_xxx(c, at)` switch + harness thunk. Context: "1 alt entries in
1 bodies". The trap is gone: seed 1 enters at 0x6fe2012f and runs.

Beneath it: seed 1 now ends `lifted memtrap @ 0x6fe20116` (wild
read) with the oracle proceeding (emu=ok) — a REAL divergence on the
resumed path, previously hidden by the trap. Seeds 0/2/3 still pass.
The row's honest state after the fix: 3 pass + 1 fail (divergence
class), and the fail needs its own investigation (state difference
at/after the resume — stub convention, stale register image, or the
context-block contents). The canonical's cited generation
(d2m2-w3-regen, lift-trap) stands; the fix + finding are recorded
here as the capability proof and the named next investigation.

## Seed-1 investigation, round 1 (2026-10-10, root): alt-entry
## flag live-in landed; the divergence is functional, deeper

Mechanism fix landed in pcodelift 7d15b2ff -> df5c8b28: **alt-entry
starts get ALL_FLAGS live-in in the emission-mode flag liveness**
(`_flag_facts`, `not summary` scoped after the summary-mode pin
test caught the over-broad first cut — a direct CALL of an alt entry
still reads only its path's flags). Rationale: the dispatcher enters
the body with dispatch-time flag state; an elided def upstream leaves
a stale image exactly where the resumed path reads. Suites:
test_pcodelift_flags + test_difftest both OK.

Probe (trap-alt-fix4, seeds 4, prefix 40001): seed 1 STILL fails —
`lifted memtrap @ 0x6fe20116` with a **write-count blowup (oracle 80
bytes vs lifted 1676 at the boundary)**: the resumed path
functionally splits (the lifted TU keeps writing — likely looping —
while the oracle returns cleanly). This is NOT a flag-image class;
the next layer needs trace-level comparison at the split (first
differing write, the pointer source chain feeding 0x6fe20116's read
of 0xFFFFF722). Row stays non-pass; the canonical's cited
generation stands; the investigation is the named successor task.

### Seed-1 trace facts (2026-10-10, root): 85 vs 3096

`trace_len: [85, 3096]` — the oracle executes 85 instructions and
returns cleanly; the lifted runs 3,096 (≈36× a loop) then memtraps
ON ITS OWN CODE at 0x6fe20116 reading 0xFFFFF722. The write streams
share the oracle's 80-byte prefix (no byte divergence); the lifted
simply keeps writing past the oracle's return. The first flagged
flag-image diff (entry sub 0x6fe20074 ZF/SF) is a walked-past class:
the sub's stores are STILL elided on the static path
(killed-before-alt — correct for static flow; the pre-resume window
is comparator-walked). The split is AFTER the oracle's return: the
lifted does not take the function's exit — its final conditional (on
a stale post-resume flag image) loops instead. Next concrete step:
a trace-split driver (reuse run.py's test_function as a library with
seeds=(1,); parse the lifted harness trace + the oracle trace;
identify the lifted's 86th instruction and the loop head; compare the
branch operand). The machinery is importable; the driver is ~60
lines. The canonical stands; the row stays UNSUPPORTED.
