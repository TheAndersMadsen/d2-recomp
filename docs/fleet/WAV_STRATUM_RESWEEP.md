# WAV stratum resweep — full decode census of the audio archives

Lane: glm2-wav-stratum-resweep (wave 44, bench #21). Mission: after
mpq-chain-lift landed the huffman(0x01)+ADPCM(0x40/0x80) chain in
`tools/mpq.py`, re-run the asset decode census over the newly reachable
WAV stratum: d2sfx / d2xtalk / d2speech / d2music. Conventions follow
asset_sweep_full + wav_roundtrip (both READ-ONLY); the census lives in
`tests/glm_wave2/wav_stratum_resweep_test.py` (suite + offline
resume-capable driver).

## Method

Real archives only via `cp --reflink=always` sandbox copies under
`build/glm2-wav-stratum-resweep/sandbox/` (originals never opened).
Per file, in memory: chain decode (`mpq.py`) -> size + sha256 + CRC32 +
FNV-1a-64 (fleet FNV) -> decode verdict via `tools/wav_roundtrip.py`
`interpret()` (RIFF parser + C-mirroring decoder, same chunk selection
and error buckets). `(attributes)` CRC32 cross-check classified PER
ARCHIVE (fresh/stale/na-zero/na-absent) — installer-built tables are
stale or zero-filled, never an oracle. Spot tier: deterministic stride,
20/archive = 80 picks, full `roundtrip_bytes` byte-parity (bar >= 60).
Rerun stability x2: two independent fresh passes compared on the
per-file identity digest + aggregate tables.

## Census (fresh passes r3-pass-001 / r3-pass-002, 2026-10-08)

| archive  | wavs | decode-ok | reject | ext-err | attrs     | crc-ok | crc-bad | spot-n | spot-exact |
|----------|------|-----------|--------|---------|-----------|--------|---------|--------|------------|
| d2sfx    | 2328 | 2328      | 0      | 0       | na-zero   | 0      | 0       | 20     | 20         |
| d2xtalk  | 476  | 476       | 0      | 0       | stale     | 0      | 476     | 20     | 20         |
| d2speech | 1565 | 1565      | 0      | 0       | na-absent | 0      | 0       | 20     | 20         |
| d2music  | 33   | 33        | 0      | 0       | na-absent | 0      | 0       | 20     | 20         |
| total    | 4402 | 4402      | 0      | 0       | —         | 0      | 476     | 80     | 80         |

**4402/4402 decode OK (100.000%), zero failures** — nothing to
classify; the failure-classification machinery is proven by Tier A
authored negatives (FORMAT/TRUNCATED/CORRUPT/UNSUPPORTED). Attributes
per archive: d2sfx table present but all 2330 CRC fields 0 ("not set")
-> na-zero; d2xtalk stale 476/476 (installer-built; matches
wav-roundtrip's honest negative; classified, not a failure);
d2speech/d2music no `(attributes)` table -> na-absent. Spot tier:
**80/80 EXACT byte-parity** (0 BYTE_DIFF / reject / IMA).

Both passes share identity digest
`18f5fe1cf32ee87c36d1cb8dd58ff268b8d3b6b6af4c72d75d4ebefa2cb78704`
(per-file identity + aggregate tables identical; elapsed 1473 s vs
2060 s; no `resume: loaded` in either log = two fresh single-process
passes). Full per-file rows in `build/glm2-wav-stratum-resweep/
state.json`; aggregates in `census-r3-pass-00{1,2}.{json,md}` +
`runs.jsonl`. Gate-read beyond the suite: the largest NON-spot file
per archive re-decoded fresh — all MATCH size+sha256+fnv+verdict
(incl. d2music `jungle.wav`, 40.69 MB).

## Verify

    python3 tests/glm_wave2/wav_stratum_resweep_test.py -v   # 15/15 OK
    python3 tools/repo_guard.py tree                         # clean

## History (honest)

r1: terminal mid-census (d2sfx only). r2 relaunch: restart-cancelled
200 rows in. r3: the two fresh passes above plus a committed
handle-hygiene driver fix; the resumed r2 session gate-read all r3
evidence and refreshed these docs (same digest, no evidence change).

## Gates

Suite 15/15 OK (0 skips, also under ResourceWarning-as-error);
`make poc test runtime` exit 0; repo_guard clean (evidence = hashes/
counts/verdicts under gitignored `build/`).
