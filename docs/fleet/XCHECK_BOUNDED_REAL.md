# Bounded real-corpus xcheck run — wave 15 (w15-xcheck-sample)

One bounded differential-decoder run against the existing local real corpus,
using the runner-level unsupported classification corrected in wave 13
(exit 4 = unsupported, never a pass). Scope per the wave 15 brief: **one**
run, `--limit 10`, the already-present local `priv/game/1.14d` corpus, **no**
full 1.4 GB default-limit sweep and **no downloads**. **No code was edited**;
this document plus the gitignored evidence under `build/w15-xcheck-sample/`
are the deliverables.

## Provenance

- Date: 2026-10-07. Machine: aarch64 Linux. Compiler: `gcc (GCC) 16.1.1`
  (one compiler, `nice -n 10`; the private hash helper was additionally
  compile-checked clean with `clang` at `-std=c11 -Wall -Wextra -Werror`).
- Run id / output root: `build/w15-xcheck-sample/limit10-gcc-20261007/`
  (`XCHECK_BUILD_ROOT` isolation; nothing written to shared
  `build/abyss-harvest`).
- Inputs frozen before the run and re-hashed after: 11 archives, every
  oracle/runner source (`tools/xcheck/*`, `runtime/src/{mpq,dc6,d2pal,
  palette,wavfile}.c` and headers), `AbyssEngine` clone HEAD
  `885eea067f0d41a4fb75de2e88b3704215859a58` (clean). **Drift: none** —
  all 26 commonly snapshotted inputs hash-identical before/after
  (`build/w15-xcheck-sample/logs/input-hashes-{before,after}.txt`).
- Synthetic suite re-verified intact before the real run
  (`XCHECK_BUILD_ROOT=$PWD/build/w15-xcheck-sample/suite-gcc`):
  `Ran 15 tests in 2.224s — OK`.

## Exact command

```sh
XCHECK_BUILD_ROOT=$PWD/build/w15-xcheck-sample/limit10-gcc-20261007 \
  nice -n 10 python3 tools/xcheck/abyss_xcheck.py \
  --assets priv/game/1.14d --limit 10 --cc gcc --timeout 15 \
  --out build/w15-xcheck-sample/limit10-gcc-20261007/out
```

Archive hashes (sha256, frozen; identical after the run):

| archive | sha256 |
|---|---|
| `d2char.mpq` | `8b6a08d39f7262912f1e96e21417bc352c684ba4f6f3f4537e290da7f3b5a37d` |
| `d2data.mpq` | `99e53768ddb87ca70b54529ff15043aaa71353cc250e757ae20e9c3d002ca431` |
| `d2exp.mpq` | `04e35bffeae8d9959042832055702f8b5b4567ca5505ff1df0cf3fd6d5beb6c2` |
| `d2music.mpq` | `5c367f95694cd45a60dc0c02ed9d7c349c05b0f701be787c172087544ddd2e65` |
| `d2sfx.mpq` | `abfa2d1e4e2a990d007fcdc7bf87c8a689388cca8294b87ba8a7e85f0ac36c00` |
| `d2speech.mpq` | `7a238f808be9fbc74da55c98dc629ab7fac9a4f40c537cec3c1b042fa45d211a` |
| `d2video.mpq` | `7bf1bbcd6e73a415775444ff78e1bfcce83ca1af75c52b1f33998526e6e186b6` |
| `d2xmusic.mpq` | `4aae5a0c456236693226380d062daa3f5cd36a90a9010d036a7da0ba132f71a1` |
| `d2xtalk.mpq` | `305a35331629e7054c34682774e18398f5cbcbed293ddf0ce3c16e25c3f0463c` |
| `d2xvideo.mpq` | `209c7a250e2117bac2720e40f0c3687549678cf5e993e5f74a6dbb2914c97591` |
| `patch_d2.mpq` | `918ab73631e95ca6e652df939e808380856c79265068d7c9e7c9fa82ecc0c10f` |

## Result

180 members checked (evenly-spaced sample: ≤10 per kind per archive).

CLI output (verbatim tail):

```
{"outcomes": {"dc6_fail": 10, "dc6_pass": 20, "font_pass": 8, "font_unsupported": 2,
"pal_pass": 12, "raw_fail": 10, "raw_pass": 52, "wav_fail": 10, "wav_pass": 56},
"totals": {"adpcm_mono": 1462, "adpcm_stereo": 59969, "bytes": 844380280, "bzip2": 0,
"frames": 274, "glyphs": 2048, "huffman": 61431, "pkware": 925, "samples": 125893446,
"stored": 143867, "zlib": 0}}
failures: 30 unsupported: 2
```

Per archive: d2char 10 pass · d2data 38 pass + 2 unsupported · d2exp 32 pass ·
d2music 16 pass + 2 fail · d2sfx 10 pass · d2speech 10 pass · d2video 10 pass ·
d2xmusic 9 pass + 1 fail · d2xtalk 9 pass + 1 fail · d2xvideo 4 pass ·
patch_d2 26 fail.

Totals: **148 pass / 30 fail / 2 unsupported** (180 attempted).
Sweep exit is nonzero by construction (any nonpassing member fails the
sweep); the tool's exit rule evaluated on the retained `summary.json`
(30 failures OR 2 unsupported) is **1**. Honesty note: the launch pipeline
piped through `tee`, so the shell captured `tee`'s status instead of the
tool's; the retained summary is the evidence and no rerun was performed
(one-run brief).

All 30 failures are runner exit 255 — upstream AbyssEngine aborts, identical
in kind to the historical taxonomy: 26 × `patch_d2.mpq` members where
upstream `MPQHeader.c` rejects the BNUpdate patch archive ("invalid
header"), 4 × WAV where upstream `MpqStream.c` aborts on "Compression Type
$80" (ADPCM). These are upstream oracle limitations; none is scored as a
native pass.

The 2 unsupported members (runner exit 4, non-Woo-v1 font layout precheck —
previously merged into the fail bucket before wave 13's classification fix):

| archive | member | runner rc | bytes | sha256 |
|---|---|---|---|---|
| `d2data.mpq` | `data\local\font\latin\DEFAULT.TBL` | 4 | 8922 | `5656163076988ab595f311e1aa0b067d13fba8c672f820745093ebaaf20a08d8` |
| `d2data.mpq` | `data\local\font\latin\FONTER.TBL` | 4 | 2304 | `847c5282458ad8adef30eadc282876fbc78541944b2410770555c8d0ac32050f` |

All 30 failing members with exact bytes/sha256 are tabulated in the retained
manifest (`build/w15-xcheck-sample/limit10-gcc-20261007/member-hashes.jsonl`);
their per-member hashes are facts-only records of the exact decoded bytes
compared, no game bytes are reproduced here.

### Member hashes

Every one of the 180 checked members was re-decoded through the same native
reader (`runtime/src/mpq.c`, via the private `member_sha` helper,
gcc+clang `-Wall -Wextra -Werror` clean) and SHA-256 hashed: 860,079,752
bytes total, **180/180 hashed, 0 failures, every hash's byte count equal to
the runner's measured `bytes`**. Complete table:
`build/w15-xcheck-sample/limit10-gcc-20261007/member-hashes.jsonl`
(gitignored evidence; `members.jsonl` and `summary.json` alongside).
Dumper cross-validated against the independent clean-room Python reader
(`tools/mpq.py extract`) on a member both support: identical sha256
`56561630…a08d8` (the DEFAULT.TBL row above).

## Taxonomy comparison (no inflated successes)

Reference taxonomy retained from the pre-classification full-corpus run
(`build/abyss-harvest/real-final`, limit 40, 552 members, same 11 archives,
same source hashes): reported **457 pass / 95 fail / 0 unsupported**. Re-read
under the corrected classes (exit 4 out of the fail bucket) it is **457 pass
/ 93 fail / 2 unsupported** — exactly the wave 13 prediction (93+2).

Comparison of this run's 180 member verdicts against the historical
per-member runner return codes (`build/w15-xcheck-sample/tools/
compare_taxonomy.py`):

- **180/180 agreement; 0 disagreements.** No member flipped pass↔fail;
  nothing that failed historically passed here, and vice versa.
- The 2 sampled exit-4 members are reported `unsupported`, not fail and not
  pass — the corrected classification working on real data.
- All 30 sampled failures are a strict subset of the 93 historical genuine
  failures (all upstream rc-255 aborts).
- **63 historical genuine failures were not resampled** at limit 10
  (60 `patch_d2.mpq` rc255, 2 `d2music.mpq` rc255, and the corpus's single
  rc=2 genuine decoder mismatch in `d2data.mpq`). The bounded run neither
  confirms nor overturns those; the historical record stands for them, and
  this run claims no verdict on unsampled members.
- Counting invariant holds in both directions: 148 sampled passes ⊂ 457
  historical passes; 30 + 2 sampled nonpasses ⊂ 93 + 2 historical
  nonpasses. No success was inflated; unsupported was never counted as a
  pass; the sweep still exits nonzero.

## Limitations (explicit)

- This is a **sample** (limit 10 per kind per archive), not a full-corpus
  rerun; per-kind totals above are sample totals, not corpus totals.
- No code change: `tools/xcheck/**` and `tests/xcheck/**` hash-identical
  before/after (see drift note); the only new source is the private
  gitignored hash helper under `build/w15-xcheck-sample/`.
- Font remains a layout-only precheck (no native TBL decoder); wav
  comparison covers MPQ-decoded PCM vs SDL2, not audio perception.
- No gameplay, boot, device, Apple or determinism claims are made or
  implied by this document.

## VERIFY

```sh
# 1. inputs frozen / no drift (26 common inputs)
python3 build/w15-xcheck-sample/tools/compare_taxonomy.py   # includes summary eval
# expected tail: member agreement 180/180, unsupported reclassified: 2,
#                failures=30 unsupported=2, tool exit rule: 1

# 2. member hash manifest consistency
python3 - <<'EOF'
import json
rows=[json.loads(l) for l in open("build/w15-xcheck-sample/limit10-gcc-20261007/member-hashes.jsonl")]
print(len(rows), sum(1 for r in rows if r["sha256"]),
      sum(r["bytes"] or 0 for r in rows),
      all(r.get("matches_runner_bytes") is not False for r in rows))
# expected: 180 180 860079752 True
EOF
```

Note: member-hash `bytes` sum (860,079,752) exceeds sweep `totals.bytes`
(844,380,280) because failing members produce no measurement JSON (their
bytes are recorded only in the hash manifest).

## Reproduce

A rerun under the same frozen inputs would re-execute the same bounded
comparison (~2 min of one nice-10 compiler). It was **not** rerun (one-run
brief); no byte-for-byte determinism claim is made here.

```sh
XCHECK_BUILD_ROOT=$PWD/build/w15-xcheck-sample/limit10-gcc-20261007-rerun \
  nice -n 10 python3 tools/xcheck/abyss_xcheck.py \
  --assets priv/game/1.14d --limit 10 --cc gcc --timeout 15 \
  --out build/w15-xcheck-sample/limit10-gcc-20261007-rerun/out
```
