# outbox — glm2-mpq-chain-lift (wave 44, bench #20)

FILES:
- tools/mpq.py (EDIT, additive: new chain section — nine huffman weight
  tables + HuffmanDecoder + IMA_STEP/ADPCM_NEXT_STEP/adpcm_decompress +
  decompress_masked_chained, lifted near-verbatim from
  tools/wav_roundtrip.py per its PROPOSAL 1; ONE callsite switch in
  _decode_unit; module docstring updated. decompress_masked itself is
  byte-identical to before, incl. its NotImplementedError contract for
  0x01/0x40 pinned by tools/test_mpq.py)
- tests/glm_wave2/mpq_chain_lift_test.py (NEW: 19 tests — Tier A
  synthetic: table identity vs wav_roundtrip, chained==masked on all
  previously supported masks 0x00/0x02/0x08/0x10, rejection contracts,
  ADPCM hand-traced known answers + cross-module agreement, huffman
  structural; Tier B real: 60-file pre-lift-vs-post-lift regression +
  32-file chained capability with per-file sha256 tables, sandbox-
  manifest temporal cross-check, in-process + cross-invocation rerun
  determinism; SKIP convention per archive/snapshot absence)
- docs/fleet/MPQ_CHAIN_LIFT.md (NEW, 69 lines: what changed, sector-
  method reality, results, truth labels, verify)
- docs/fleet/status/glm2-mpq-chain-lift.md (NEW)
- docs/fleet/outbox/glm2-mpq-chain-lift.md (this file)
- build/glm2-mpq-chain-lift/ (UNTRACKED: mpq_prelift.py frozen pre-lift
  snapshot = the regression oracle; suite-*/capability_table.jsonl +
  regression_table.jsonl evidence tables)

VERIFY:
- python3 tests/glm_wave2/mpq_chain_lift_test.py
  -> Ran 19 tests ... OK
  -> mpq chain-lift capability: files=32 identical=32
     sectors={'chained': 1835, 'pkware': 26, 'stored': 16, 'other': 2}
     sandbox_hits=7
  -> mpq chain-lift regression: files=60 identical=60
     strata={'EXISTS|COMPRESS': 16, 'EXISTS': 44}
- rerun stable x2: regression tables sha256-identical across runs
  (1b0763a8...); capability tables identical; in-process double-decode
  identical (suite asserts)
- python3 tools/mpq.py extract-subset priv/game/1.14d/d2sfx.mpq
  --match '(bat[12]|wren[12])\.wav$' --out DIR
  -> 3 file(s) extracted, rc=0 — chained WAVs extract through the CLI
     with NO new flag needed (bat1 sha256 25741a4c... equals the
     wav-roundtrip lane's recorded sandbox manifest row)
- decode-only reachability sweep (read_block, 15 stride-sampled wavs per
  archive): d2sfx 2328 / d2xtalk 476 / d2speech 1565 / d2music 33 wavs
  = 4,402-file stratum; sampled 60/60 decode to RIFF
- make poc test runtime -> rc=0 (run twice: before + after all edits)
- python3 tools/repo_guard.py tree -> clean (0 violations)
- neighbors: tools/test_mpq.py all-pass (make test), wav_roundtrip_test
  237/237 + 488-file C cross-check 100%, mpq_attributes_test /
  crc_identity_test / revert_probe_test all OK

STATUS: done.
- Regression bar: 60-file pre-lift vs post-lift sample (>= 50 required):
  all sha256-identical; masks 0x00/0x02/0x08/0x10 delegate to the
  untouched decompress_masked, so byte-identity is by construction and
  by measurement.
- Capability bar: 32 chained files (>= 30 required) across d2sfx/
  d2xtalk/d2speech/d2music, mpq.py extraction byte-identical to
  wav_roundtrip.read_block_chained, sha256 per file in the table;
  1,835 huffman+ADPCM chain sectors exercised. 7 rows also match the
  wav-roundtrip lane's independently recorded sandbox manifest sha256s.
- StormLib spot check: NOT feasible in-lane — no StormLib sources or
  binary on this host. StormLib identity is inherited via byte-equality
  with the lane whose decoder was verified per-sector against the
  compiled reference (4,858+4,858 sectors), plus the manifest temporal
  hits. Honest scope note, not a gap in the byte evidence above.
- Additivity: tools/mpq.py diff = one new section + one callsite +
  docstring; `decompress_masked` and every other reader path untouched;
  extract-subset needed no flag change (chained masks simply decode).

PROPOSALS (files I do not own):
- docs/fleet/FLEET_WAVE44.md roster: mark bench #20 glm2-mpq-chain-lift
  landed; bench #21 glm2-wav-stratum-resweep is now UNBLOCKED (its
  DEPENDS is this lane) — the fault-isolated re-sweep can use plain
  `tools/mpq.py extract-subset` now, or keep wav_roundtrip.extract for
  per-file skip manifests; either reaches the ~4,400 WAVs (my count;
  WAV_ROUNDTRIP.md's "~4,900" included directories I did not scan).
- tools/asset_sweep_full.py owner: the WAV stratum will now decode in
  the sweep's MPQ path — its failure-class labels ("decoder-suspect" 7
  files) predate this lane; a re-sweep may reclassify.
- tools/test_mpq.py owner (optional): the two pinned "huffman/adpcm
  mask raises NotImplementedError" checks describe decompress_masked
  only now; a chained-function companion check would keep the pinned
  contract explicit as the module grows (current tests already pass).

NEXT:
- Bench #21 glm2-wav-stratum-resweep: full-corpus decode census +
  (attributes) cross-check over the newly reachable ~4,400 WAVs.
- Fold MPQ_CHAIN_LIFT.md's sector-method census (chained/pkware/stored
  mix per WAV) into docs/research/mpq-notes.md via its owner.
