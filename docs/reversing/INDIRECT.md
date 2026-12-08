# Indirect target inventory

`metadata/indirect/targets.toml` is the inherited **historical final-baseline
census**, not a fresh analysis of the current library. Its original 46 confirmed
missing entries, candidates, confidence, input hashes and `complete=false` are
preserved. Unknown computed or mutable pointers remain outside the proof.

Wave 15 recovered `metadata/indirect/seeds.jsonl` byte-for-byte from private
`build/indirect-targets/census-03/seeds.jsonl`. It contains only alternate-entry
addresses and jump-table facts (two alternate seeds, thirteen switch sites).
The separate decoded supplement remains private at
`build/indirect-targets/census-03/decoded.jsonl`; the seed file alone cannot
supply missing instruction bodies.

`metadata/indirect/known46.toml` preserves the 46-target set, grouped switch
sites/owners and historical proof hashes. The predecessor's private
`integration-01` dispatch covers 46/46, and its build provenance matches the
seed and decoded supplements. `after-01/report.json` reports zero confirmed
missing entries and still says `complete=false`. These are static historical
facts, not fresh compilation, execution or semantic-equivalence results.

`metadata/indirect/current_coverage.toml` records the wave-15 frozen canonical
check: 13,669 dispatch entries, **0/46 known targets covered**, all 46 missing.
The separately hashed canonical archive defines none of those 46 `f_ADDRESS`
symbols. Symbol existence alone would not prove dispatch registration. The
archive and dispatch source were inspected independently; no archive-table
byte equivalence is asserted. No canonical relift or boot was performed.

Recheck this bounded inventory without reading the image/P-code or invoking
Ghidra (choose a fresh output directory):

```sh
nice -n 10 python3 tools/recomp/indirect_targets.py \
  --check-known metadata/indirect/known46.toml \
  --dispatch build/game/src/targets.c --report build/game/build_report.json \
  --out build/w15-indirect/recheck-01
nice -n 10 python3 tools/recomp/test_indirect_targets.py
```

`coverage.json` hashes its inputs, checks dispatch/report cardinality and rejects
input drift during the check. A zero exit status means the inventory check ran;
inspect `missing_entries` for gaps. It checks only the fixed reviewed target set,
not whole-image completeness or archive contents. For coherent concurrent-build
evidence, copy and hash inputs before/after, then use those frozen paths.

World owner decides if a concrete missing-control-transfer warrants consuming
both supplements after canonical gaps. The previous D2.LNG datafile failure
reported no unresolved dispatch and is not evidence for promoting these seeds.
All game/P-code/decompiled content remains under ignored build/priv paths.
