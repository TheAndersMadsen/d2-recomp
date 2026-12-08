# outbox: glm2-d2xmusic-census (wave 44, bench #49, r3)

## FILES

- `tests/glm_wave2/d2xmusic_census_test.py` — census driver +
  18-test suite (committed at e49fc4c; NOT modified by r1/r2/r3 —
  sound as written, validated fresh by every relaunch; the driver is
  the runnable contract).
- `docs/fleet/D2XMUSIC_CENSUS.md` — results doc (r1 draft committed;
  r2 condensed + finalized numbers; r3 added the pass-003 stability
  line + evidence layout).
- `docs/fleet/status/glm2-d2xmusic-census.md` — status (r2 created;
  r3 gate-read, corrected history, fresh gate numbers).
- this outbox (r2 created; r3 re-wrote with in-session VERIFY).
- Evidence (gitignored, `build/glm2-d2xmusic-census/`): `runs.jsonl`
  (3 complete entries, one digest), `census-pass-00{1,2,3}.{json,md}`,
  `state.json` (= pass-002 rows; pass-003 recomputed from it) +
  `state-pass-001.json`, sandbox reflink copies of the five archives,
  logs (pass-001/002/002b/003, suite-{final,r3},
  make-gate-{baseline,final,r3}).

## VERIFY

All commands re-run in the r3 session (2026-10-09):

    $ python3 tests/glm_wave2/d2xmusic_census_test.py census --tag pass-003 \
          --state build/glm2-d2xmusic-census/state.json
    census pass-003: wavs=4412 decode_ok=4412 decode_reject=0 extract_err=0
      | spot n=90 exact=90 ima=0 byte_diff=0 reject=0
    identity digest: 27022a601aeec4c8a73f025bac104a30885f75987c6bd02b55db6ead965182e3
    d2sfx digest:   3ae852bf7a3c8b8519ff14f9c66b4d0bf988623dc7bcb7c7529a1a9264414bd6
    d2xtalk digest: 53bfb2519e350600ead53f860ad1bb222630b3bb1107ea734d1bb1f1174f1e65
    d2speech digest: f32774c55aa86b8cd4dfc23a708f06e18423740c942cdb0a6f000e28e4478777
    d2music digest: 3643829ff1bc602cbdf14e9a0379fb1788f1ab47e31b586dc1d3969c6b2cadc6
    d2xmusic digest: 6e17aebaaef4a021355a6ef22347413a62b5ef18fadecee6ff54625e3e9cabee
    # runs.jsonl now holds pass-001/002/003 — three complete entries,
    # byte-identical digests (x2 bar exceeded, x3).

    $ python3 -W error::ResourceWarning tests/glm_wave2/d2xmusic_census_test.py -v
    Ran 18 tests in 11.856s
    OK                                   # Tier A 7 + Tier B 11, 0 skips;
                                         # incl. cross-lane agreement,
                                         # live spot + focus re-decodes,
                                         # two-run stability

    $ make poc test runtime
    MAKE_EXIT=0                          # zero FAIL/error lines, 56 PASS
                                         # (make-gate-r3.log)

    $ python3 tools/repo_guard.py tree
    repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

r3 verification character (honesty): pass-003 resumed from the sealed
pass-002 state (`resume: loaded` in the log; zero rows re-decoded) —
its fresh work is the live re-list of all five sandbox archives and a
full summary/digest recomputation, which matched bit-for-bit. Fresh
bytes are covered by the suite's `test_live_spot_recheck` (2 files per
archive re-decoded, sha256+fnv compared) and `test_focus_live_recheck`
(smallest d2xmusic files re-decoded), both green this session. The
decode-stability x2 remains pass-001 vs pass-002 (independent decodes,
43 freshly re-decoded in pass-002).

## STATUS

done.

- Mission (bench brief) met in full:
  - d2xmusic census table: 10 wav entries, 10/10 DECODE_OK; attrs
    PRESENT `v100 flags=0x3 crcs[12] filetimes[12]` (r1's
    pre-registration reproduced exactly); all 10 shipped CRCs set and
    all 10 mismatch fresh compute -> `stale` (LoD-era pattern, same as
    d2xtalk; CRCs are real per-file values — checkable, but stale
    against the shipped bytes, so NOT usable as an oracle).
  - Spot roundtrip tier: the whole 10-file stratum is spot-covered,
    10/10 EXACT byte-parity (100%, as the brief expected); lane-wide
    90/90 across the five audio archives.
  - Cross-lane agreement: per-archive identity digests identical to
    the landed wav-stratum-resweep r3 state on all four shared
    archives and reproduce the brief's pinned prefixes (d2sfx
    `3ae852bf…`, d2xtalk `53bfb251…`, d2speech `f32774c5…`, d2music
    `3643829f…`).
  - Rerun stability: three complete passes, one identity digest
    `27022a601aeec4c8…`.
- Bonus: the mission set is the entire audio stratum — closed at
  4412/4412 decode-ok, zero failures, zero extract errors.
- History: r1 turn went terminal mid-census but its driver finished
  pass-001; r2 resumed, re-decoded the last 43 rows, sealed pass-002
  and wrote the docs in a late flush after a server restart cancelled
  it; r3 (this session) gate-read every deliverable against the raw
  evidence (all matched), re-ran the driver, the suite, and both gates
  fresh, and finalized the docs. No census evidence was changed by r3.

## PROPOSALS

1. `docs/fleet/MPQ_ATTRIBUTES.md` (owner glm2-mpq-attributes,
   terminal): add the LoD-era attrs pattern — d2xtalk AND d2xmusic
   ship PRESENT v100 tables whose wav CRCs are set for every row yet
   all mismatch fresh compute (`stale`), vs installer-built d2sfx's
   zero-filled rows (`na-zero`). One sentence; no code change.
2. `docs/fleet/ASSET_SWEEP_FULL.md` + `tools/asset_sweep_full.py`
   (owners terminal): fold the 4412 per-file sha256/FNV pins from
   `build/glm2-d2xmusic-census/state.json` (+ the resweep's state)
   into the sweep's WAV rows as the third identity tier
   (crc-identity precedent). Evidence-only suggestion.
3. `docs/fleet/FLEET_WAVE44.md` (root): flip bench #49 to LANDED with
   the digest + 4412/4412 headline.

## NEXT

The audio stratum (d2sfx/d2xtalk/d2speech/d2music/d2xmusic) is fully
censused, spot-verified, cross-lane pinned, and triple-stability-
proven — this lane is terminal. Most valuable next: a small fold-in
lane landing PROPOSAL 2 (sweep WAV-row identity upgrade) so w43
playback lanes can consume the sealed sha256 pins as regression
baselines from one store.
