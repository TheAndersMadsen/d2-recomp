# STORM_WIDEN2 — Storm.dll corpus into ordinal blocks 521–552 + 601–647

Lane glm2-storm-widen2 (wave-44 bench #31), successor to terminal
glm2-storm-module-difftest: the selection recipe + frozen meta reused,
retargeted at the two untouched ordinal blocks (the community-lore
hash/registry-helper candidates; zero named exports — ordinals only).
**+67 new rows** on top of the 670-row combined corpus. Sandbox reflink
`build/glm2-storm-widen2/sandbox/Storm.dll` (sha256 `602dcd199e9f…` ==
priv; the 1.14d provenance in STORM_MODULE_DIFFTEST.md carries over).
**Selection (frozen pre-run; disjoint from all priors).** Chained
excludes: storm 60-smallest + stormcrypto 501–518 + all 62 widen1
entries. Eligibility gates = the widen1 recipe verbatim (census:
non-thunk, no computed jump, ≤ 400 insns; code-bearing slots only), but
the blocks ARE the strata — no banding, ALL eligible ordinals taken:

| stratum | slots | code | priors | empty | **new rows** |
|---|---|---|---|---|---|
| block 521–552 | 32 | 30 | 3 (534/551/552) | 2 (522/526) | **27** |
| block 601–647 | 47 | 47 | 7 (604/616–618/620/631/632) | 0 | **40** |

All 67 bodies are census non-leaf (harness stubs every call identically
both sides — the widen1 ord_call precedent); 12 carry a float hint.
Prepared: 67 filtered bodies / 8,940 ops / 37 distinct ops (persistent
Ghidra project `storm114b-b24` reused); 204 imports validated against
the frozen `storm_meta_raw.json`; runs `--funcs all --seeds 4 --jobs 3
--cache-dir "" --prefix 20001` (runs 1–3, fresh workdirs).

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **62 (92.5%)** |
| UNTRIAGED-LIVENESS (named) | 4 |
| RECORD-ARTIFACT (policy-proven) | 1 |
| DIVERGED — explained or otherwise | **0** |
| UNSUPPORTED-OPS | 0 |

Mean pass coverage 90.6%; op coverage **36/37** distinct ops in
VERIFIED rows (`FLOAT_ADD` only inside ord 540's budget-edge row). Zero
DIVERGED means zero unexplained rows; the ord 492/494 stale
flag-record neighborhood is NOT in this corpus.

- RECORD-ARTIFACT: ord 640 `0x6ffb49e0` seed 3 — lifted flag record
  after `test` @ `0x6ffb4a03` UNSAT for its own operand images (CF/OF/PF
  require 0, claim 1) — FLAG_POLICY.md theorem class, auto-classified.
- UNTRIAGED-LIVENESS: ords 537 `0x6ffd7810`, 540 `0x6ffd8680`,
  529 `0x6ffd8400`, 643 `0x6ffb4cf0` — budget-edge seeds (prefixes
  agree 16.5k–20k insns except liveness-elided dead flag images).
- 8-seed probe on the 5 non-pass rows: **zero `fail` in 40 seed-pairs**;
  ord 640's class reproduces on seeds 3+4. The probe ran under a later
  comparator layer (concurrent lane edits moved `lifter_hash`) yet
  seeds 0–3 STILL reproduce run1; reruns run2/run3 == run1 exactly.

## Delta vs the 670-row combined corpus

| scope | rows | VERIFIED | UNTRI | R-ART | DIV | U-OPS |
|---|---|---|---|---|---|---|
| combined corpus before (stormw1 roll-up) | 670 | 611 | 43 | 2 | 10 (classified) | 4 |
| storm-widen2 (this lane) | +67 | +62 | +4 | +1 | +0 | +0 |
| combined roll-up | **737** | 673 | 47 | 3 | 10 | 4 |
| Storm module corpus | 100 → **167** | 93 → 155 | 5 → 9 | 1 → 2 | 1 | 0 |

Reproduce: `build/glm2-storm-widen2/` — sandbox reflink,
`select_storm_widen2.py`, filtered `export_pcode.py`, `scale.py
prepare --name storm-widen2 --meta-json
build/glm2-difftest-scale/storm_meta_raw.json`, `run.py --funcs all`
(runs 1–3 + probe), `stormw2_tables.md`. Limitations: isolated
non-leaf bodies under the harness stub policy; budget-bound prefix
evidence on the 4 untriaged rows; ordinal names are NOT from the
binary. `make poc test runtime` + `repo_guard.py tree` green.
