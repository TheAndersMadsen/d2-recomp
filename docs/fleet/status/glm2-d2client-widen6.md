# status — glm2-d2client-widen6 (wave-44 scale-D2Client)

Lane: extend the D2Client.dll difftest corpus per d2client-widen5's
NEXT — the shallow non-leaf stratum (the LAST clean D2Client stratum)
DRAINED to its pool, same recipe + gates otherwise.

## State: LANDED (complete, gates green)

- 1,280 NEW rows (`d2client-widen6`): the shallow non-leaf stratum
  DRAINED — every remaining census non-leaf body 0-200 insns (no
  float, no computed jump), chained --exclude over ALL landed D2Client
  rows — 64 w1 + 64 widen2 + 112 widen3 + 135 widen4 + 253 widen5 +
  6 canonical gated = 634 excluded (zero overlap; >= 24 required,
  53x delivered). The 0-400 insn strata are now FULLY DRAINED; 57
  bodies remain (55 non-leaves 401-2,544 insns + 2 float 665-750).
- Result (d2l6-run, --funcs all, seeds 0-3, --seed-base 0, --prefix
  20001): **1,249 VERIFIED-IDENTICAL (97.6%) / 28 UNTRIAGED-LIVENESS
  (named) / 2 RECORD-ARTIFACT (named) / 1 DIVERGED (named,
  FLAG_POLICY-uncovered producer) / 0 UNSUPPORTED-OPS**; mean pass
  coverage 69.7% (418 rows at 100%); 1,152/1,280 rows run a seed to
  its sentinel; op coverage **40/40 distinct ops inside VERIFIED
  rows** — the complete integer set + CALLOTHER (swi x1, LOCK x12,
  all carriers VERIFIED); zero float-class ops (has_float 0/1280);
  the 2-unresolved-jumptable body `0x6fba2b2f` verifies outright.
- Rerun stability x2: d2l6-run2 == run on all 1,280 verdicts AND
  per-seed outcomes (suite-asserted).
- All 31 non-pass rows classified, zero unexplained: the one DIVERGED
  row `0x6fb9d08d` s2 is a `dec ebx` @ `0x6fb9d094` (PF/OF) — an
  UNCOVERED FLAG_POLICY class, the guard keeps the plain fail; stable
  x8 @20001, the seed re-converges §11 by 40001. Five PROVEN RA
  records across 0x6fb280d0 (test x3) / 0x6faeb0c0 (xor) /
  0x6fb84940 (xor); 28 UL rows are §11 dead-flag elision.
- Probes (x8 over all 31 non-pass rows): @20001 — dec stable, one
  beyond-4-seeds fail on the COVERED `sub eax,esi` (`0x6fb280d0` s4,
  record SAT -> not an artifact); @40001 — dec re-converges, TWO new
  UNCOVERED fails surface (`neg ebx` @ `0x6fb9aec1` SF; MEMORY-form
  `cmp [ebp+0xc],0` @ `0x6fb99f7c` CF) — the widen5 memory-form shape
  again; both bodies §11 UL at the landed policy.
- Delta vs the canonical corpus (post-widen5 refresh-40 generation):
  6547 -> **7827 unique rows** (V 6243 -> 7492, UL 189 -> 217,
  RA 33 -> 35, D 0 -> 1; VD 70 / OR 8 / INC 4 / UO 0 unchanged);
  suite-asserted arithmetic. D2Client: 634 -> 1,914 rows landed,
  verified 610 -> 1,859 = **94.32%** of the 1,971-body census (from
  30.95%).
- Reuse honored: w1 census read-only; all five predecessor
  all_entries.txt files + the gated report consumed read-only via
  scale.select_candidates; the persistent Ghidra project
  `d2client114b-w2` reused for the filtered export — **/tmp (32G
  tmpfs) was 100% FULL from other lanes' active logs, so the project
  was copied to /srv/dev/tmp-opencode/ghidra-keep/ and the export ran
  from the copy** (analysis travels with the project: 17 s wall, no
  re-analysis; java.io.tmpdir redirected likewise); no shared tool
  touched.

## Gates

- `python3 tests/glm_wave2/d2client_widen6_test.py` — 18 tests OK
- `make poc` — exit 0; `make test` — exit 0; `make runtime` — exit 0
  (no C touched by this lane; logs:
  build/glm2-d2client-widen6/gate_*.log)
- `python3 tools/repo_guard.py tree` — clean (0 violations)

## NEXT

1. The 0-400 strata are CLOSED. A future `d2client-widen7` could take
   the remaining 55 non-float non-computed-jump non-leaves (401-2,544
   insns — a deeper bound; the widen3/5 deep-band recipe at 400+;
   budget scales with body size) and the last 2 float-hinted bodies
   (665-750 insns, fp80 wrapper mode) — that would close the whole
   1,971-body census but at a much higher per-row cost.
2. FLAG_POLICY owners (third witnessing): uncovered producer classes
   keep surfacing plain fails that are stale-image artifacts —
   widen5's memory-form `sub`, here `dec` (`0x6fb9d08d` s2, stable x8
   @20001), `neg` (@ `0x6fb9aec1`, @40001) and a MEMORY-form `cmp` (@
   `0x6fb99f7c`, @40001). `dec`/`inc`/`neg` are p-code-shaped like
   covered classes (INT_SUB reg,1 / INT_2COMP with result-derived
   flags); memory forms are cross-checkable from the write log.
   Extending the covered set would classify these mechanically.
3. Canonical roll-up: fold `d2client-widen6` into the canonical
   FAMILIES table (root owns it; 7827 is the citable combined number
   meanwhile; D2Client row: 1,914 rows / 1,859 verified / 94.32%).
