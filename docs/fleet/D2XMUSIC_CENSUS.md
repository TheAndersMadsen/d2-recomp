# d2xmusic census — completing the audio stratum
# glm2-d2xmusic-census (wave 44, bench #49, r3)

The landed `glm2-wav-stratum-resweep` (WAV_STRATUM_RESWEEP.md)
censused the four installer audio archives (4,402 WAVs); this lane
adds d2xmusic.mpq (LoD music) and cross-checks shared archives.

## Method (mirrors the landed lane, READ-ONLY reuse)

- Reflink sandbox copies under `build/glm2-d2xmusic-census/sandbox/`
  (repo_guard clean). Per file: MPQ chain decode ->
  size+sha256+CRC32+FNV-1a-64 -> `wav_roundtrip.interpret()` verdict;
  attrs CRC cross-check (zero = "not set"; never an oracle).
- Spot tier: 20/archive stride + the full d2xmusic stratum = 90 picks,
  `roundtrip_bytes` byte-parity; stability x2 on the identity digest.
- Suite: 18 tests — Tier A (7 authored fixtures) + Tier B (11, SKIP-correct).

## Census (pass-001 = r1's driver; pass-002 = r2 resume; identical)

| archive  | wavs | decode-ok | decode-reject | extract-err | attrs status | crc-ok | crc-bad | spot-n | spot-exact |
|---|---|---|---|---|---|---|---|---|---|
| d2sfx    | 2328 | 2328 | 0 | 0 | na-zero   | 0 | 0   | 20 | 20 |
| d2xtalk  | 476  | 476  | 0 | 0 | stale     | 0 | 476 | 20 | 20 |
| d2speech | 1565 | 1565 | 0 | 0 | na-absent | 0 | 0   | 20 | 20 |
| d2music  | 33   | 33   | 0 | 0 | na-absent | 0 | 0   | 20 | 20 |
| d2xmusic | 10   | 10   | 0 | 0 | stale     | 0 | 10  | 10 | 10 |
| total    | 4412 | 4412 | 0 | 0 | —         | 0 | 486 | 90 | 90 |

4412/4412 DECODE_OK (100.000%), zero failures; spot 90/90 EXACT
byte-parity (bar >= 20) — all containers are plain PCM post-chain.

## Focus: d2xmusic.mpq

- `(attributes)` PRESENT `v100 flags=0x3 crcs[12] filetimes[12]` (the
  brief's facts); all 10 wav CRCs set, all mismatch -> `stale` (d2xtalk's LoD-era pattern).
- All 10 files stereo 16-bit 22050 Hz PCM (1.8-36.0 MB:
  `data\global\music\Act5\*` x8, `Act4\diabloaction.wav`,
  `music\introedit.wav`); 10/10 DECODE_OK, 10/10 roundtrips EXACT
  (bench bar: all 10, 100%). Identity digest:
  `6e17aebaaef4a021355a6ef22347413a62b5ef18fadecee6ff54625e3e9cabee`.

## Cross-lane agreement (vs landed resweep state r3-pass-002)

Independent lane, independent sandbox, same bytes — per-archive
identity digests agree exactly on all four shared archives, matching
the brief's pinned prefixes: d2sfx `3ae852bf7a3c8b85…`,
d2xtalk `53bfb2519e350600…`, d2speech `f32774c55aa86b8c…`, d2music `3643829ff1bc602c…`.

## Stability x2

pass-001 (r1's driver, which kept running after the r1 turn went
terminal) and pass-002 (r2 resume; the last 43 rows freshly
re-decoded) share full-pass digest `27022a601aeec4c8…` (full in
`runs.jsonl`). Honesty note: d2sfx/d2xtalk/d2speech rows in pass-002
are inherited via resume (proof = the cross-lane check); d2music and
d2xmusic were decoded independently twice. pass-003 (r3, this
session) re-ran the driver over the sealed state — live re-list of
all five sandboxes, full digest recomputation, zero deltas: three
complete entries, one digest.

## Evidence + reproduce (build/glm2-d2xmusic-census/)

`runs.jsonl` (3 complete entries, identical digests),
`census-pass-00{1,2,3}.{json,md}`, `state.json` (= pass-002 rows;
pass-003 recomputed from it) + `state-pass-001.json`, sandbox, logs.

    python3 tests/glm_wave2/d2xmusic_census_test.py -v             # 18 OK
    python3 tools/repo_guard.py tree                               # clean

## NEXT

- Fold the 4412 sha256/FNV pins into ASSET_SWEEP_FULL's WAV rows;
  w43 playback lanes can trust them as regression baselines. attrs
  `stale` 2/2 LoD-era vs installer `na-zero` — MPQ_ATTRIBUTES note.
