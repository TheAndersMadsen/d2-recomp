# status — glm2-ghidra-function-jsonl (wave 44, bench #54, relaunch r2)

Date: 2026-10-09
Lane: per-function JSONL extractor for whole-document Ghidra exports
(renders the render-lane-compare / render-string-oracle PROPOSALS 1 "manual
grep dance" obsolete). Prior attempt died to a GLM rate limit before
reporting; this relaunch completed the full brief.

## Deliverables

- `tools/recomp/export_function_jsonl.py` — NEW additive tool (stdlib-only,
  deterministic). `tools/ghidra/*` and all shared tools untouched.
- `tests/glm_wave2/ghidra_function_jsonl_test.py` — 12 tests, standalone per
  fleet convention; SKIP-not-fail when frozen exports are absent.
- `docs/fleet/GHIDRA_FUNCTION_JSONL.md` — usage doc (exactly 70 lines).

## Results

- 6 real functions cross-validated row-for-row across 3 landed lanes'
  frozen exports (d2win JSON, d2cmp JSON + JSONL, storm JSON): insn pcs,
  per-pc op lists, callee sets, whole-export caller maps — all equal an
  independent recomputation; insn counts match the Ghidra census column
  (371/348/348/400 + the two NOP-gap cases 34+1=35).
- Deterministic x2: byte-identical output across reruns and across
  name/hex/decimal reference styles (sha256 pinned in the test).
- `--module` raw-byte attachment verified against the sandbox PEs
  (0x6f916d84 = `83c9ff`, NOP gap at 0x6f916d87; same on D2CMP).

## Gates

- `python3 tests/glm_wave2/ghidra_function_jsonl_test.py -v` → 12 tests OK
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (0 violations)

STATUS: done. No shared files touched; no git writes; no Blizzard bytes in
tracked files (test outputs go to per-run temp dirs).
