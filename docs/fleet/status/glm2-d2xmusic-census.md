# status: glm2-d2xmusic-census (wave 44, bench #49)

- **Lane**: complete the audio stratum — census d2xmusic.mpq (LoD
  music) via the landed wav-stratum-resweep conventions, spot roundtrip
  tier over all 10 files, cross-lane per-file agreement vs the landed
  resweep state on the four shared archives.
- **State**: LANDED (r3-verified — census complete x3 identical
  passes, spot 100%, cross-lane agreement proven, docs + suite green;
  pending root gate-commit).
- **Result**: 4412/4412 WAVs DECODE_OK (100.000%) across all five
  audio archives, zero failures; 90/90 spot files EXACT byte-parity;
  d2xmusic focus: 10/10 decode-ok, 10/10 roundtrip EXACT, attrs
  PRESENT `v100 flags=0x3 crcs[12] filetimes[12]` (brief's
  pre-registration confirmed) classified stale (10/10 CRCs set, all
  mismatch — LoD-era pattern, same as d2xtalk); all four shared
  archives' identity digests match the landed resweep lane exactly
  (d2sfx `3ae852bf…`, d2xtalk `53bfb251…`, d2speech `f32774c5…`,
  d2music `3643829f…`); full-pass digest
  `27022a601aeec4c8a73f025bac104a30885f75987c6bd02b55db6ead965182e3`
  shared by pass-001 and pass-002. Full tables:
  `docs/fleet/D2XMUSIC_CENSUS.md`.
- **History**:
  - r1: turn went terminal mid-census — but its driver process kept
    running and completed the full pass-001 (all 4412 rows) and sealed
    `state-pass-001.json` + census-pass-001 reports at 22:59.
  - r2: resumed from that state, freshly re-decoded the remaining 43
    rows (d2music 33 + d2xmusic 10), wrote pass-002; the two passes
    share the identity digest (x2 bar), with the honest caveat that
    the four-shared-archive rows' independent proof is the cross-lane
    check (see doc). Restart-cancelled mid-finalization; its docs
    materialized in a late flush (all content matched on-disk
    evidence when r3 gate-read it).
  - r3 (this run): gate-read every r2 deliverable against the raw
    evidence, then re-proved the lane fresh — pass-003 driver rerun
    (identical full-pass + per-archive digests, three complete
    `runs.jsonl` entries), suite 18/18 with
    `-W error::ResourceWarning`, repo_guard clean, make gate re-run
    (see `build/glm2-d2xmusic-census/make-gate-r3.log`); refreshed
    the three docs with r3 numbers. No census evidence changed.
- **Owned files** (all final):
  - `tests/glm_wave2/d2xmusic_census_test.py` — census driver
    (resume-capable, wall-budget guarded, state saves every 200 rows)
    + 18-test suite (Tier A 7 authored + Tier B 11 evidence,
    SKIP-correct); ran clean under `-W error::ResourceWarning`.
  - `docs/fleet/D2XMUSIC_CENSUS.md` (70 lines, final numbers).
  - this status file; `docs/fleet/outbox/glm2-d2xmusic-census.md`.
- **Evidence on disk** (`build/glm2-d2xmusic-census/`): runs.jsonl
  (3 complete entries, one digest), census-pass-00{1,2,3}.{json,md},
  state.json (= pass-002 rows; pass-003 recomputed from it) +
  state-pass-001.json, sandbox reflink copies of the five archives,
  pass/suite/gate logs (incl. r3's pass-003.log, suite-r3.log,
  make-gate-r3.log).
- **Gates**: suite 18/18 OK (11.9 s, `-W error::ResourceWarning`);
  `make poc test runtime` exit 0 (make-gate-r3.log); `repo_guard
  tree` clean. All re-run in the r3 session.
- **Restart note**: two server restarts interrupted this lane's r2;
  the resume-capable driver + on-disk state made both free (no work
  lost; no partial left behind).
