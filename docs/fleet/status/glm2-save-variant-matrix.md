# glm2-save-variant-matrix — lane status (wave 44)

Owner: glm2-save-variant-matrix (flash). Parser-coverage lane; `d2s.c` /
`d2s_itemdb.c` and all production sources read-only; no git writes, no boot,
no real save files in tracked files (authored fixtures only).

## Delivered

`tests/glm_wave2/save_variant_matrix_test.c` — authored-variant coverage
matrix for the .d2s parser: 38 table-driven cases, 113 checks, every fixture
built in-code by an independent LSB-first bit-writer against the documented
format (formats.md §8, `d2r/d2s.h` constants). The production serializer is
never used to make an input; checksums come from an in-test rotate-left sum
cross-checked once against `d2r_d2s_checksum`. Covers: minimal valid saves
(classic 811 B / expansion 816 B, exact lengths), every parsed section
present/absent (stats, skills, item list, corpse, merc, golem), header
validation (version/magic/size/checksum/npc tag, strict vs lenient),
bit-stream boundaries (attribute stream ending exactly on a byte edge at
844 B, item alignment pads, 12-char ear ending on the byte edge, empty vs
chained vs param-carrying mod lists, ear-name cap), real-error rejections
(oversized item counts 8193/0xFFFF, corpse 2, 513 stats, unknown stat id,
quality 0/10, unknown-item policy both modes), truncation at EVERY byte of a
962-B full-featured save in both modes (1922/1922 cuts rejected cleanly,
spot boundaries 764→ARG, 765→TRUNCATED) and a 2000-iteration deterministic
bit-flip fuzz. A failed parse leaves a zeroed doc; all field assertions go
through NULL-safe accessors so the matrix reports instead of crashing.
`--emit DIR` dumps all 58 authored fixtures as byte-exact reproducers.

`docs/fleet/SAVE_VARIANTS.md` — the matrix (case × expected × actual),
reproduction commands, coverage gap GAP-1 (pre-96 versions rejected), and
the honesty note: authored-format coverage, not evidence about real saves
beyond the sealed-run milestones.

## Verification (2026-10-08, build/glm2-save-variants/run-fDZnGUAt)

GCC 16.1.1 + Clang 22.1.8 (aarch64), documented commands, both compilers:

```text
gcc compile exit 0 / clang compile exit 0
save-variant-matrix: PASS (38 cases, 113 checks, 0 failures)
run exit 0 (identical PASS line both compilers; 175 checks in --emit mode)
```

Also green: both compilers at `-O1` ASan+UBSan with leak detection
(`run-S85Pm26k`; one real UBSan finding in the test's own builder — a
shift ≥ 32 — was fixed and re-verified clean). Negative control: private
copy with one flipped expectation exits 1 naming the check
(`negctl-7Xj40K4e`). Aggregates at close: `make poc test` exit 0,
`make runtime` exit 0 (24/24 modules PASS), `python3 tools/repo_guard.py
tree` clean.

## Findings

- No suspected parser bug in the authored 1.10+ format space → no
  production proposal from this lane.
- GAP-1 (documented, by design): version gate accepts only 96; valid-shaped
  1.09d-era (92) / 1.08-era (89) saves are rejected `ERR_VERSION`. Recorded
  with byte-exact reproducers in case legacy-save import ever becomes a
  goal.

## Status

done — authored-variant coverage matrix delivered for the .d2s parser at
the test layer. This is authored-format evidence only; real-save acceptance
remains exactly the sealed milestones (w28 REAL_SAVE_PARSE, w41 12/12
parses/round-trips per compiler).
