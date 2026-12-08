# glm2-save-variant-matrix — outbox (wave 44)

## FILES

- `tests/glm_wave2/save_variant_matrix_test.c` — new; authored-variant
  coverage matrix for the .d2s parser (38 cases / 113 checks, alarm(120)
  guard, self-verifying main, `--emit DIR` fixture dumper). All fixtures
  built in-code by an independent LSB-first bit-writer + in-test rotl-sum
  checksum; production serializer never produces a test input. Covers
  minimal valid saves per section presence, header strict/lenient
  validation, bit-stream byte-edge boundaries, real-error rejections
  (oversized counts, unknown stat id, unknown-item policy), truncation at
  every byte of a 962-B save in both modes, and a deterministic bit-flip
  fuzz. Link set = shipped d2s lane only (`d2s.c` + `address_space.c`).
- `docs/fleet/SAVE_VARIANTS.md` — matrix (case × expected × actual), gcc +
  clang reproduction, coverage gap GAP-1, honesty note (99 lines).
- `docs/fleet/status/glm2-save-variant-matrix.md` — lane status.

## VERIFY

`build/glm2-save-variants/run-fDZnGUAt`, GCC 16.1.1 + Clang 22.1.8
(aarch64); documented commands (`-std=c11 -O0 -g -Wall -Wextra -Werror
-Iruntime/include`, test + `runtime/src/d2s.c` + `runtime/src/
address_space.c`):

```text
gcc compile exit 0 / clang compile exit 0
save-variant-matrix: PASS (38 cases, 113 checks, 0 failures)   [both compilers]
run exit 0; 175 checks per compiler in --emit mode (58 fixtures dumped)
```

Also green: both compilers at `-O1` ASan+UBSan, `detect_leaks=1`
(`run-S85Pm26k`; fixed one real UBSan shift-≥32 in the test's own builder
found on the first sanitizer pass). Negative control `negctl-7Xj40K4e`:
flipped expectation exits 1 naming the check. Aggregate gates at close:
`make poc test` exit 0; `make runtime` exit 0 (24/24 PASS); `python3
tools/repo_guard.py tree` → `repo_guard: clean — no Blizzard
binaries/assets tracked (0 violations)`.

## STATUS

done — parser coverage across authored version/section/boundary/rejection
variants recorded; no production edits. Coverage gap GAP-1 documented with
byte-exact authored reproducers (pre-96 versions rejected `ERR_VERSION`).
Authored-format evidence only; adds no claim about real saves beyond the
sealed w28/w41 milestones.

Blocking: no.
