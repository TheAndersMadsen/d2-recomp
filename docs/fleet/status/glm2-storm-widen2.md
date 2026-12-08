# status — glm2-storm-widen2 (wave 44, bench #31)

Lane: extend the Storm.dll differential corpus into the untouched
ordinal blocks 521–552 and 601–647 (+48 rows required). LANDED.

1. **Corpus `storm-widen2`: 67 new rows** (27 + 40) on the real
   Storm.dll 1.14b PC-100x (sandbox reflink, sha256 `602dcd199e9f…` ==
   priv == the widen1 sandbox; 1.14d provenance carried over from
   STORM_MODULE_DIFFTEST.md). Selection = the widen1 recipe's gates
   verbatim, blocks-as-strata (no banding), chained excludes over all
   three priors (storm 20 + stormcrypto 18 + widen1 62). Frozen meta
   `storm_meta_raw.json` reused; persistent Ghidra project
   `storm114b-b24` re-exported the 67 filtered bodies (8,940 ops / 37
   distinct ops); 204 imports validated.
2. **Verdicts: 62 VERIFIED-IDENTICAL (92.5%) / 4 UNTRIAGED-LIVENESS
   (named) / 1 RECORD-ARTIFACT (policy-proven, named site) / 0 DIVERGED
   / 0 UNSUPPORTED-OPS.** Mean pass coverage 90.6%; op-type coverage
   36/37 (FLOAT_ADD lives only inside the named untriaged row).
   Reruns run2/run3 reproduce run1 exactly (67/67 verdicts AND
   per-seed outcomes).
3. **Zero unexplained DIVERGED — trivially: zero DIVERGED.** The one
   flag row is ord 640 `0x6ffb49e0` seed 3 (record after `test` @
   `0x6ffb4a03`; CF/OF/PF require 0, claim 1) — the FLAG_POLICY.md
   record-artifact theorem, auto-classified with artifact-log evidence.
   The known ord 492/494 neighborhood is not in this corpus; nothing
   re-litigated. 8-seed probe over the 5 non-pass rows: zero `fail`
   outcomes in 40 seed-pairs; seeds 0–3 reproduce run1 per-seed even
   across a concurrent comparator-layer edit (documented).
4. **Delta tables** (this doc's source: `STORM_WIDEN2.md`, full
   per-function tables in `build/glm2-storm-widen2/stormw2_tables.md`):
   combined corpus 670 → 737 rows (673 V / 47 UL / 3 RA / 10 classified
   D / 4 UO); Storm module corpus 100 → 167 rows.

## Evidence tree (untracked, build/glm2-storm-widen2/)

sandbox/Storm.dll, select_storm_widen2.py + selection.json +
all_entries.txt + per-block strata files, pcode_export.log,
stormw2_pcode.json, prepared storm-widen2/ (inputs frozen + jsonl +
meta), stormw2-run{1,2,3}/ (reports + artifact-log.jsonl),
probe-seeds8/ (classification probe), stormw2_tables.md,
report_rollup.log.
