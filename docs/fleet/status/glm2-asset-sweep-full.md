# status — glm2-asset-sweep-full (wave 44)

Lane: budget-bound decode sweep of the BIG data MPQs, extending
glm2-asset-census beyond the 1.14d patch payload (2026-10-08).

## State: DONE

- Driver `tools/asset_sweep_full.py` (stdlib only): stages the four target
  MPQs from the 1.14b installer tomes via the shipped clean-room
  `tools/mpq.py` (read-only sources), lists candidates
  (dc6/dcc/dt1/ds1/pl2 + pal.dat), extracts/hash-dedupes by sha256, and
  decodes through the census harness (`asset_census.compile_harness` +
  `decode_one` — same cc command, self-test gated). Hard budgets enforced
  in-process: 6 GiB extracted / 25 min wall / 10 s per file. Resume state:
  `build/glm2-asset-sweep/state.json` (verified: rerun 5.6 s vs 222.5 s).
- Sweep result: **25,999 swept: 25,847 OK / 29 FAIL / 0 skipped; 1,230
  dups deduped; 123 unnamed blocks non-asset** — 99.89% decode rate over
  25,876 unique assets. dcc 21,487/21,487. Zero timeouts (max 43 ms).
- Budgets: 1.67 GB extracted of 6 GiB (25.9%); 222.5 s of 25 min (14.8%).
- Failures: 20 damaged-source (census-proven repack damage, reproduced
  exactly on the 1.14d payload; the 1.14b tome patch assets are 100%
  clean), 7 decoder-suspect with version/size evidence (ALL 6 classic
  v4.1 DT1s fail while 262/262 v7.6 pass; the single 442,916-byte classic
  PL2 fails the 443,175 minimum), 2 unresolved DS1 (v12/v18) for review.
- Full tables + analysis: docs/fleet/ASSET_SWEEP_FULL.md.

## Evidence pointers

- build/glm2-asset-sweep/run-001|run-002/sweep.{json,md} (raw outputs)
- build/glm2-asset-sweep/state.json (27,229 per-file records, sha256s)
- build/glm2-asset-sweep/mpq/ (staged tome members) + files/ (extracts;
  all gitignored)

## Not done / next

- DT1 v4.1 + classic-PL2 decoder support (proposals filed); DS1 v12/v18
  truncated pair root-cause; naming the 123 nofmt 1.14b patch blocks via
  revert.lst hash-probing (would turn sniff into names, no new decodes).
