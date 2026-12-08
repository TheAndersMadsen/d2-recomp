# status: glm2-wav-stratum-resweep (wave 44, bench #21)

- **Lane**: re-run the asset decode census over the newly reachable WAV
  stratum (mpq-chain-lift landed the huffman+ADPCM chain in
  `tools/mpq.py`); mission archives d2sfx / d2xtalk / d2speech / d2music.
- **State**: LANDED — census complete, evidence validated, docs written.
- **Owned files**:
  - `tests/glm_wave2/wav_stratum_resweep_test.py` (census driver + suite)
  - `docs/fleet/WAV_STRATUM_RESWEEP.md` (results)
  - this status file
  - `docs/fleet/outbox/glm2-wav-stratum-resweep.md` (final report)
- **Result**: 4402/4402 WAVs decode OK (d2sfx 2328, d2xtalk 476,
  d2speech 1565, d2music 33); zero decode failures; attributes
  classified per archive (d2sfx na-zero, d2xtalk stale 476/476,
  d2speech/d2music na-absent); roundtrip spot tier 80/80 EXACT
  (bar >= 60, 100% byte-parity); rerun stability x2 — two independent
  fresh passes, identical identity digest
  `18f5fe1cf32ee87c36d1cb8dd58ff268b8d3b6b6af4c72d75d4ebefa2cb78704`
  and identical aggregate tables. Details:
  `docs/fleet/WAV_STRATUM_RESWEEP.md`.
- **Method** (asset_sweep_full / wav_roundtrip conventions, both
  READ-ONLY — the new capability lives in a NEW harness, per brief):
  real archives only via `cp --reflink=always` sandbox copies under
  `build/glm2-wav-stratum-resweep/sandbox/`; census decodes in memory;
  per-file size + sha256 + CRC32 + FNV-1a-64 + interpret() verdict +
  `(attributes)` CRC cross-check; spot tier = deterministic stride,
  20/archive, full roundtrip byte-parity.
- **History**: r1 terminal mid-census (d2sfx only); r2 relaunch
  restart-cancelled 200 rows in; r3 ran the two fresh full passes to
  completion and landed docs + a committed handle-hygiene fix in the
  owned driver (`open_sandbox` -> `(archive, fh)`). The resumed r2
  session independently gate-read the r3 evidence before refreshing
  the docs: suite 15/15 (incl. live spot recheck, two-run stability,
  and `-W error::ResourceWarning`), independent non-spot identity
  recheck of the largest file per archive, logs checked for resumption
  markers, gates re-run in-session. No evidence changed by r2.
- **Gates**: `python3 tests/glm_wave2/wav_stratum_resweep_test.py -v`
  15/15 OK; `make poc test runtime` exit 0; `python3
  tools/repo_guard.py tree` clean.
