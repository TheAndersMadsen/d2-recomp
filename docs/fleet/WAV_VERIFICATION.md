# WAV verification — w18-wave-fixtures

Isolated, reproducible verification of the **existing**
`runtime/src/wavfile_test.c` suite (host-side RIFF/WAVE parser) under GCC and
Clang, normal and ASan/UBSan, with frozen inputs, unique per-run outputs and a
sha256 dependency manifest. **No runtime source was edited.**

## What this verifies — and what it does not

Verified (this and nothing more):

- The in-memory WAV parser (`runtime/src/wavfile.c`) and its suite on
  **synthetic in-code fixtures**: exact PCM 8/16-bit decode, chunk walking
  (unknown/odd/lying sizes), unsupported-format rejection, IMA ADPCM
  mono/stereo block decode against hand-computed values plus an independent
  test-side reference decoder, truncated inputs, and a deterministic 4000-case
  mutation fuzz loop.
- Compilation at `-std=c11 -Wall -Wextra -Werror` under both compilers, and
  clean execution under ASan+UBSan with leak detection and
  `halt_on_error`.

Explicitly **not** verified or claimed:

- **No actual game audio.** No game `.wav` asset is read; nothing here proves
  any in-game sound plays. Game audio path (MPQ decode → mixer → SDL /
  DirectSound / Apple output) is out of scope and owned elsewhere.
- Not an exhaustive parser-safety proof (the header itself says the same).
- The canonical `make runtime` aggregate is not rerun here (w18-build owns
  aggregates); this is the focused wavfile module only.

## Output-path inspection of the existing suite

The mission requires knowing whether the existing test writes to fixed paths.
Evidence, re-proved automatically on every run (word-boundary scan for
`fopen/freopen/open/creat/mkstemp/mkdtemp/remove/unlink/rename/getenv/putenv/
setenv/TMPDIR//tmp/` over the frozen sources):

```text
output-path scan runtime/src/wavfile_test.c: no file-output/env APIs found
output-path scan runtime/src/wavfile.c: no file-output/env APIs found
output-path scan runtime/src/address_space.c: no file-output/env APIs found
```

The suite writes **only to stdout**. Its summary line is
`wavfile_test: <N> checks, <F> failures` with exit status `F != 0`; the runner
requires exit 0 **and** `F == 0`. Even so, the runner executes every variant
binary with its own private per-variant `cwd/` directory inside the unique run
directory, so any future file output would still be isolated; after each run
the runner records `cwd_stray_files` (all empty in the recorded run).

## How to run

```sh
python3 tests/astra_wave18/wav_verify.py
```

Stdlib-only; derives the repo root from its own location; accepts
`--repo-root` to override. Each invocation creates a fresh
`build/w18-wave-fixtures/run-<UTC timestamp>-<random>/` containing:

- `snapshot/src/` + `snapshot/include/d2r/` — the frozen dependency closure,
- `out/<compiler>-<mode>/` — binary, `compile.log`, `run.log`, private `cwd/`,
- `manifest.json` — hashes, toolchain, scan results, per-variant commands,
  post-run drift check,
- `summary.json`, `transcript.log` — verdict and full command transcript.

The build mirrors the shared Makefile's generic runtime-test rule
(`wavfile_test.c` + `wavfile.c` + always-linked `address_space.c`, all d2r
headers as prerequisites, no extra `LDLIBS_wavfile`):

- normal: `-std=c11 -O0 -g -Wall -Wextra -Werror` (Makefile `CFLAGS`)
- sanitized: `-std=c11 -O1 -g -Wall -Wextra -Werror -fno-omit-frame-pointer
  -fsanitize=address,undefined -fno-sanitize-recover=all` plus
  `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`
  (Makefile `runtime-sanitize`)

Compiles and runs are sequential (one `nice -n 10` compiler at a time).

## Dependency hash manifest (run-20261007T174331Z-zTHZpM, 2026-10-07)

Linked sources (frozen bytes actually compiled):

| path | sha256 | bytes |
|---|---|---|
| `runtime/src/wavfile_test.c` | `e83251228b4f6846f80549963f5ab03d0990edc43163933d3bf511be38b3d5b1` | 21494 |
| `runtime/src/wavfile.c` | `8bcf01b79c17c215194ddc2cb630e7f8237f55028ecdae91fafa421753d32305` | 12329 |
| `runtime/src/address_space.c` | `dd64685959b4d1781be34631ec596908498c003fc5a1bebd51966a6503e3656d` | 30338 |
| `runtime/include/d2r/wavfile.h` | `add53fed55221249ae570c10b33dcdcf539f981a459baed607cae881f95438da` | — |
| `runtime/include/d2r/address_space.h` | `48aebf399bb462e5fe060a06cea9d3d7c7e18e7f4769a81a88c9268b256b5e1c` | — |

Plus the full 42-file `runtime/include/d2r/*.h` header closure and the runner
itself (`sha256 c619d3b57e7e0ea78fbc96d71428757f4316bb4c87a3d2de7974b397e7ca8675`);
see `manifest.json` in the run directory for all entries.

Toolchain: `gcc (GCC) 16.1.1 20260430` (`/usr/bin/gcc`),
`clang version 22.1.8` (`/usr/bin/clang`), aarch64 Linux.

## Exact result

Command:

```sh
python3 tests/astra_wave18/wav_verify.py
```

Output (abridged; full transcript in the run directory):

```text
output-path scan runtime/src/wavfile_test.c: no file-output/env APIs found
output-path scan runtime/src/wavfile.c: no file-output/env APIs found
output-path scan runtime/src/address_space.c: no file-output/env APIs found
== summary
  gcc/normal: PASS (checks=59, failures=0, run_rc=0, binary sha256=7916327595cbc1d8d0dce36dfa5b147b32cbf305e7d3a8e30ab497afce1747c2)
  gcc/sanitized: PASS (checks=59, failures=0, run_rc=0, binary sha256=f6b3907cc539ac5755a5cb0607dc5e46034ef63bf033024e2778aac8bb1aefc0)
  clang/normal: PASS (checks=59, failures=0, run_rc=0, binary sha256=6ebdf721204ae2002d7cec7efce8a5852b77fc8ce5db755b70ceeee5086fb118)
  clang/sanitized: PASS (checks=59, failures=0, run_rc=0, binary sha256=8983da44afbb00968da9d1c57582f259dd894759ccd46783f91c854fd40dc997)
  peer drift: none (live inputs still match frozen hashes)
WAV_VERIFY RESULT: PASS  run_dir=.../build/w18-wave-fixtures/run-20261007T174331Z-zTHZpM
```

Every variant's own summary line: `wavfile_test: 59 checks, 0 failures`,
exit status 0 (sanitized variants with leak detection active).

## Drift and limits

- `runtime/src/wavfile{,_test}.c` and `runtime/include/d2r/wavfile.h` are
  currently **untracked** in git (retained prior-wave work awaiting root
  commit); they are dirty-worktree state, preserved as-is.
- The always-linked `runtime/src/address_space.c` and
  `runtime/include/d2r/address_space.h` are **peer-owned and modified** in the
  shared worktree. They were tested as-frozen (hashes above); the post-run
  re-hash found no further mid-run change. If the memory owner lands new
  edits, rerun this script — the aggregate closure is re-validated by
  w18-build/root, not claimed here.
- No Blizzard bytes are involved anywhere in this package (synthetic fixtures
  only), and no canonical build, aggregate gate, or other agent's harness was
  run or modified.
