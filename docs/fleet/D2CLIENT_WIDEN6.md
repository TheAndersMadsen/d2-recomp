# D2CLIENT_WIDEN6 — the shallow non-leaf stratum, drained

Lane glm2-d2client-widen6 (wave-44 scale-D2Client): the d2client-widen5
NEXT — the LAST clean D2Client stratum DRAINED to its pool: every
remaining census non-leaf body (non-thunk, no float hint — the FLOAT
strata EXHAUSTED in widen4; no computed jump) in the 0-200 insn band, a
`--nonleaf` selection at a 200-insn bound with the count OVER the pool,
chained `--exclude` over ALL 634 landed D2Client rows (64 w1 + 64
widen2 + 112 widen3 + 135 widen4 + 253 widen5 + 6 canonical gated) =
**1,280 NEW rows** (`d2client-widen6`), zero overlap asserted. Sandbox
reflink (`f9cb265e6bda…` == priv); frozen pre-run selection (1,280-body
pool drained, 634 excluded, 556 bands; only 57 D2Client bodies remain
unlanded — all >400 insns or float-hinted). Reuse honored: frozen w1
census; persistent project `d2client114b-w2` REUSED — /tmp (32G tmpfs)
was 100% FULL from other lanes' active logs, so the project was COPIED
to /srv/dev/tmp-opencode/ghidra-keep/ and the export ran from the copy
(analysis travels with the project: 17 s wall, no re-analysis;
java.io.tmpdir redirected likewise). Prepared: 1,280 fns / 233,359 ops
/ 40 distinct / 49 BRANCHIND (47 resolved) / 1,146 imports; fp80
wrapper (byte-identical to the proven d2common-w2 artifact) unchanged;
ZERO float-op rows (has_float 0/1280).

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **1249 (97.6%)** |
| UNTRIAGED-LIVENESS (named) | 28 |
| RECORD-ARTIFACT (named) | 2 |
| DIVERGED (named, FLAG_POLICY-uncovered producer) | **1** |
| UNSUPPORTED-OPS | 0 |

Mean pass coverage 69.7% (418 rows at 100%); 1,152/1,280 rows run a
seed to its sentinel; op coverage **40/40 distinct ops inside VERIFIED
rows** — widen3's complete 39-op integer set + **CALLOTHER** (`swi` x1,
`LOCK` x12, all three carrier bodies VERIFIED); the 2-unresolved-
jumptable body `0x6fba2b2f` VERIFIES outright (refresh-18 re-witnessed:
the runtime d2r_dispatch resolves dynamic targets identically on both
sides). Rerun run2 == run1 (verdicts AND per-seed outcomes). **The 31
non-pass rows, classified (zero unexplained).** 28 UL rows are the
standard §11 dead-flag elision. Two RA rows, five PROVEN UNSAT records
(FLAG_POLICY.md): `0x6fb280d0` s0/s1/s2 (`test` @ `0x6fb280f1` /
`0x6fb280e9`, PF [+SF on s2]), `0x6faeb0c0` s1 (xor @ `0x6faeb130`,
ZF; s0/s3 prefix-boundary inconclusives), `0x6fb84940` s1 (xor @
`0x6fb84997`, CF+ZF — an RA seed of a row whose verdict is UL). The one
DIVERGED row is CLASSIFIED: `0x6fb9d08d` s2 — "prefix divergence: after
`0x6fb9d094`: PF: expected 0 got 1; OF: expected 0 got 1" — producer
`dec ebx` (INT_SUB reg,1 + INT_SBORROW->OF), an UNCOVERED class in
FLAG_POLICY.md ("the policy is inert, never wrong"): the guard keeps
the plain fail. Probes (x8 over all 31): @20001 the dec fail is STABLE
and one beyond-4-seeds seed (`0x6fb280d0` s4) fails once on the COVERED
`sub eax,esi` @ `0x6fb28101` (record SAT -> not an artifact); @40001
the dec seed RE-CONVERGES (§11 UL) and TWO new UNCOVERED fails surface —
`neg ebx` @ `0x6fb9aec1` (SF, `0x6fb9aea8` s2) and a MEMORY-form
`cmp [ebp+0xc],0` @ `0x6fb99f7c` (CF, `0x6fb99f76` s2) — the widen5
memory-form-sub shape again, both bodies §11 UL at the landed policy.

## Delta vs the canonical corpus

| scope | rows | V | VD | OR | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|---|
| canonical (refresh-40, post-widen5) | 6547 | 6243 | 70 | 8 | 189 | 33 | 0 | 4 | 0 |
| d2client-widen6 (this lane) | +1280 | +1249 | 0 | 0 | +28 | +2 | +1 | 0 | 0 |
| combined after | **7827** | 7492 | 70 | 8 | 217 | 35 | 1 | 4 | 0 |

D2Client module: 634 -> **1,914 rows** (97.1% of the 1,971-body census
landed), verified 610 -> **1,859 = 94.32%** (from 30.95%). The 0-400
insn strata are now FULLY DRAINED; only 57 bodies remain: 55 non-float
no-computed-jump non-leaves of 401-2,544 insns + 2 float-hinted
(665-750 insns). Reproduce: `build/glm2-d2client-widen6/` (select ->
export -> prepare -> `run.py --funcs all --seeds 4 --seed-base 0
--prefix 20001 --lifter pcodelift_fp80.py` x2, probes, tables,
`provenance.json`). Limits: isolated stub-policy bodies, not a
whole-module claim. Gates: suite (18 tests) + make poc/test/runtime
exit 0 + `repo_guard tree` clean.