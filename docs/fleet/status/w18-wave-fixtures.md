# w18-wave-fixtures status

Task: package and run the existing `runtime/src/wavfile_test.c` suite in
isolation — GCC/Clang, normal + ASan/UBSan — with unique outputs, frozen
dependency hashes and the exact result. No runtime source edits.

State: COMPLETE for the owned scope. Runner
`tests/astra_wave18/wav_verify.py` (stdlib-only) freezes the exact Makefile
link closure (wavfile_test.c + wavfile.c + always-linked address_space.c +
all 42 d2r headers), scans the frozen sources for file-output/env APIs
(none found — the suite writes stdout only), builds 4 variants sequentially
at nice-10 (normal `-O0 -Wall -Wextra -Werror`; sanitized `-O1
-fsanitize=address,undefined -fno-sanitize-recover=all` with leak
detection), runs each binary in its own private cwd, parses the suite's
summary line, and re-hashes live inputs for peer drift.

Last verified result (run-20261007T174331Z-zTHZpM, 2026-10-07, aarch64):

```text
gcc/normal: PASS (checks=59, failures=0, run_rc=0)
gcc/sanitized: PASS (checks=59, failures=0, run_rc=0)
clang/normal: PASS (checks=59, failures=0, run_rc=0)
clang/sanitized: PASS (checks=59, failures=0, run_rc=0)
peer drift: none
WAV_VERIFY RESULT: PASS
```

Toolchain: gcc 16.1.1, clang 22.1.8. Full manifest/hashes/logs in
`build/w18-wave-fixtures/run-20261007T174331Z-zTHZpM/` (manifest.json,
summary.json, transcript.log). Written up in
`docs/fleet/WAV_VERIFICATION.md`.

Scope honestly bounded: synthetic in-code fixtures only; verifies the
host-side in-memory WAV parser. **No game audio, no game .wav asset, no
MPQ/mixer/SDL/DirectSound/Apple-output claim.** address_space.{c,h} are
peer-owned and modified in the shared tree; tested bytes were frozen and
recorded. The canonical `make runtime` aggregate was deliberately not rerun
(w18-build owns aggregates).

## READY TO COMMIT

Files (all complete and green):

- tests/astra_wave18/wav_verify.py
- docs/fleet/WAV_VERIFICATION.md
- docs/fleet/status/w18-wave-fixtures.md
- docs/fleet/outbox/w18-wave-fixtures.md

Verify commands (from repo root):

```sh
python3 tests/astra_wave18/wav_verify.py          # expect: WAV_VERIFY RESULT: PASS
python3 tools/repo_guard.py tree                  # expect: clean
```

(`build/w18-wave-fixtures/` is gitignored evidence; nothing under build/ is
committed.)
