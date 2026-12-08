# w15-xcheck-sample — wave 15

State: **DONE — READY TO COMMIT** (2026-10-07).

Task: use the wave-13 corrected unsupported classification in ONE bounded
existing-local real-corpus run (`--limit 10`), no 1.4 GB default sweep, no
downloads, no code edit; record exact archive/member hashes and
pass/fail/unsupported; compare against the existing failure taxonomy without
inflating successes. Predecessor w13-xcheck left the follow-up explicitly
authorized in its outbox ("suggest a reduced --limit (e.g. 10)").

## Completed and verified

- One real sweep, one compiler (`gcc 16.1.1`, `nice -n 10`), isolated output
  root `build/w15-xcheck-sample/limit10-gcc-20261007/`
  (`XCHECK_BUILD_ROOT`); nothing written to shared `build/abyss-harvest`.
- Corpus: the existing local `priv/game/1.14d` (11 MPQ archives, sha256
  frozen before the run and re-verified after — **zero drift** across all 26
  snapshotted inputs: archives, `tools/xcheck/*`, decoder sources/headers,
  AbyssEngine clone HEAD `885eea06…9a58`).
- Result: **180 members — 148 pass / 30 fail / 2 unsupported.** All 30
  failures are upstream AbyssEngine rc-255 aborts (26 × patch_d2 "invalid
  header", 4 × WAV "Compression Type $80"), same archetypes as history; the
  2 unsupported are the non-Woo font tables (`DEFAULT.TBL`, `FONTER.TBL`,
  runner exit 4) — reported `unsupported`, never pass, sweep exit nonzero
  (tool exit rule on retained summary.json: 1).
- Member provenance: all 180 members SHA-256 hashed (860,079,752 bytes)
  through the same native reader via a private gitignored helper
  (`member_sha`, gcc+clang `-Wall -Wextra -Werror` clean; cross-validated
  against `tools/mpq.py extract` — identical hash). 180/180 hashed, byte
  counts equal the runner's measurements. Full manifest:
  `build/w15-xcheck-sample/limit10-gcc-20261007/member-hashes.jsonl`.
- Taxonomy comparison vs retained `build/abyss-harvest/real-final`
  (limit 40, 552 members): **180/180 member agreement, 0 disagreements**;
  historical 457/95/0 re-reads under the corrected classes as
  **457 pass / 93 fail / 2 unsupported** — exactly the wave-13 prediction.
  Sampled passes ⊂ historical passes; sampled failures strict subset of
  historical failures; 63 historical genuine failures (incl. the corpus's
  single rc=2 decoder mismatch) were not resampled and are claimed no
  verdict on. No success inflated.
- Honest notes: pipeline captured `tee`'s exit status instead of the tool's
  (documented; exit evaluated on retained summary, no rerun); synthetic
  suite re-verified 15/15 under my private build root before the real run;
  no gameplay/boot/Apple/determinism claims; rerun determinism NOT claimed.
- `python3 tools/repo_guard.py tree` clean. Inherited dirty work untouched;
  no git writes; no edits to any file outside my ownership.

## READY TO COMMIT — exact file list

1. docs/fleet/XCHECK_BOUNDED_REAL.md (new)
2. docs/fleet/status/w15-xcheck-sample.md (new, this file)
3. docs/fleet/outbox/w15-xcheck-sample.md (new)

Excluded: `build/w15-xcheck-sample/**` (gitignored evidence: run outputs,
hash manifests, logs, private helper sources/binaries).

## VERIFY commands + actual outputs

```sh
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

nice -n 10 python3 build/w15-xcheck-sample/tools/compare_taxonomy.py | tail -6
# historical taxonomy re-read under new classes: pass=457 fail=93 unsupported=2
# this run summary: pass=148 fail=30 unsupported=2
# sampled failures are a subset of historical failures: True
# summary.json buckets: failures=30 unsupported=2 (unsupported_note present: True)
# tool exit rule evaluated on retained summary.json (no rerun): 1

python3 - <<'EOF'
import json
rows=[json.loads(l) for l in open("build/w15-xcheck-sample/limit10-gcc-20261007/member-hashes.jsonl")]
print(len(rows), sum(1 for r in rows if r["sha256"]),
      sum(r["bytes"] or 0 for r in rows),
      all(r.get("matches_runner_bytes") is not False for r in rows))
EOF
# 180 180 860079752 True

XCHECK_BUILD_ROOT=$PWD/build/w15-xcheck-sample/suite-gcc nice -n 10 \
  python3 -m unittest discover -s tests/xcheck -v 2>&1 | tail -3
# Ran 15 tests in 2.224s — OK
```

Full evidence: `docs/fleet/XCHECK_BOUNDED_REAL.md` (command, archive hashes,
nonpassing member hashes, comparison tables, limitations).

## Limitations (honest)

- Sample only (limit 10 per kind per archive): per-kind counts are sample
  totals, not corpus totals; 63 historical genuine failures not resampled.
- Exit-status capture quirk documented above (evidence is the retained
  summary.json; no rerun performed).
- No new decoder capability, no taxonomy entry changed: classification code
  is hash-identical before/after.

## NEXT

Root commits the 3 files above. Optional later wave: full-corpus rerun under
the corrected classification (root authorization; ~limit 40, est. ~75 s
based on the historical run) to regenerate the canonical summary.json as
457/93/2 and archive it under a tracked evidence path.
