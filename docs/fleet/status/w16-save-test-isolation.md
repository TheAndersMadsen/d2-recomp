# w16-save-test-isolation status

Current task: complete. Packaged reproducible isolated GCC/Clang
normal/sanitized d2s test verification in
`tests/astra_wave16/save_test_verify.py` (Python stdlib only). Fixes the
wave12 runner's shared `build/d2s_test` reuse: unique per-run output dirs,
frozen+hashed inputs, full drift manifest, and a hard cross-compiler
distinct-binary requirement. No save runtime source edited (see the
smoke-path defect found and proposed in the outbox — fixed on my side by
pre-creating the unique smoke output dir, exactly mirroring the verified
wave12 usage).

## Verified (2026-10-07, git 80c922e556af)

`python3 tests/astra_wave16/save_test_verify.py` (run
`build/w16-save-test-isolation/20261007T172847Z-313993-74f5e9`, manifest +
all build/run/smoke logs inside):

- gcc + clang, normal (-O2) and sanitized (-O1 ASan+UBSan, leak detect),
  all at `-std=c11 -Wall -Wextra -Werror`, serial builds under `nice -n 10`:
  `d2s_test: 113 checks, 0 failures` in all 4 configs;
- real-schema smoke (frozen read-only
  `build/asset-finisher/data/ItemStatCost.txt`, sha256 in manifest):
  `d2s smoke: 7 checks, 0 failures` in all 4 configs;
- distinct binaries enforced: gcc-normal/clang-normal,
  gcc-sanitize/clang-sanitize, normal/sanitize per compiler — all
  different sha256, verified ok;
- inputs frozen: 44 files (3 sources + all `runtime/include/d2r/*.h`)
  hashed before/after each run, unchanged;
- drift manifest written per run; `latest.json` points at newest;
- concurrency proof: two simultaneous full runs both PASS in unique dirs
  (`20261007T172934Z-314571-45301a`, `20261007T172934Z-314572-ad14b6`);
- negative control: `--cc gcc --clang gcc` FAILs exit 1 with
  "IDENTICAL binaries ... two-toolchain claim would be false" (kept under
  `build/w16-save-verify-negative/`);
- `python3 tools/repo_guard.py tree` → clean, 0 violations; my build
  outputs confirmed gitignored.

An earlier run (`20261007T172241Z-309574-3e2907`) deliberately shows the
runner failing (verdict FAIL) when smoke output dirs are absent: normal
builds crash in `d2r_d2s_free` on an uninitialized doc — latent UB in
`run_smoke`, reported to the save lane, not a regression in the suite.

No boot/canonical-build/game-execution/real-save/Apple claims — none
exercised (not my lane). No d2s source edits.

## READY TO COMMIT

Files:

- tests/astra_wave16/save_test_verify.py   (new: verification runner)
- docs/fleet/SAVE_TEST_VERIFICATION.md     (new: package doc + evidence)
- docs/fleet/status/w16-save-test-isolation.md
- docs/fleet/outbox/w16-save-test-isolation.md

Verify (re-run, ~40 s, writes only under gitignored
build/w16-save-test-isolation/):

    python3 tests/astra_wave16/save_test_verify.py
    # -> verdict : PASS (exit 0); manifest at
    #    build/w16-save-test-isolation/<run-id>/manifest.json

Negative control (must FAIL exit 1):

    python3 tests/astra_wave16/save_test_verify.py --cc gcc --clang gcc \
      --out build/w16-save-verify-negative

## Blockers / remaining

- None blocking. Outbox proposal to w16-save-db: one-line UB fix for the
  `run_smoke` failure path in `runtime/src/d2s_test.c` (unowned by me).
- Smoke stage auto-skips (reported as skipped, never as passed) when the
  ignored extracted ItemStatCost.txt is absent.
