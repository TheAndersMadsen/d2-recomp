# w18-dc6-fixtures — bounded delivery (2026-10-07)

STATUS: done for the assigned packaging/verification scope. The existing DC6
focused suite (`runtime/src/dc6_test.c` + `runtime/src/dc6.c`, untouched) now
runs under an isolated runner: frozen source snapshot, unique private
outputs, GCC/Clang × normal/sanitized (ASan+UBSan), serial nice10 builds,
pinned coverage lines, binary-distinctness requirement. 4/4 configs PASS.
Read FLEET, fleet README and FLEET_WAVE18; preserved all inherited dirt; no
decoder/test source edits, no git writes, no delegation, no installs, no
shared outputs, no aggregate `make` gates (w18-build owns those), no binary
asset publishing, no broad corpus.

## FILES / READY TO COMMIT

Exact READY list (root reviews and commits; no other files touched):

- tests/astra_wave18/dc6_verify.py
- docs/fleet/DC6_VERIFICATION.md
- docs/fleet/status/w18-dc6-fixtures.md
- docs/fleet/outbox/w18-dc6-fixtures.md

Ignored evidence: build/w18-dc6-fixtures/ (frozen snapshot + manifest.json +
full run record in run-20261007T174324Z-p324190/).

## Implementation

`tests/astra_wave18/dc6_verify.py` (Python stdlib only) replicates the exact
Makefile `%_test` input set for dc6 (dc6_test.c, dc6.c, address_space.c,
every runtime/include/d2r/*.h), copies all 42 inputs read-only into
`build/w18-dc6-fixtures/run-<UTC>-<pid>/frozen/`, sha256-hashes them, builds
each config from the frozen copies, and re-hashes after the run (any
concurrent peer edit underneath fails the run). Configs are serial (one
compiler at a time), `os.nice(10)`, unique private cwd per config, flags
`-std=c11 -Wall -Wextra -Werror`, normal `-O2`, sanitize byte-identical to
Makefile SANITIZE_FLAGS with runtime-sanitize env. The six authored check
lines plus the final `runtime dc6: PASS` line are pinned: a missing or extra
check fails instead of silently passing against stale docs. gcc/clang and
normal/sanitized binary hashes must all differ or the run FAILS. Optional
`--smoke FILE.dc6 PAL.dat` exercises the suite's existing real-asset mode
into the private run dir (identical idxhash required across configs);
default off. `manifest.json` + `latest.json` record compilers, argv, hashes,
per-config results and verdict. Exit 0/1/2.

No new C tests were needed; nothing was drafted in shared runtime. Existing
sources were already warning-clean, so no decoder edit was required.

## VERIFY (real outputs)

```sh
nice -n 10 python3 tests/astra_wave18/dc6_verify.py
```

Retained run: build/w18-dc6-fixtures/run-20261007T174324Z-p324190/
(manifest.json holds full hashes/argv; git HEAD 80c922e556af47c3f89ddbc313fd67c1938c060f;
gcc 16.1.1, clang 22.1.8, aarch64 Linux):

```text
[dc6_verify] PASS gcc-normal rc=0 checks=6/6 (0.507s)
[dc6_verify] PASS gcc-sanitize rc=0 checks=6/6 (0.754s)
[dc6_verify] PASS clang-normal rc=0 checks=6/6 (0.312s)
[dc6_verify] PASS clang-sanitize rc=0 checks=6/6 (0.526s)
[dc6_verify] binaries distinct: True
[dc6_verify] VERDICT PASS (4 configs, coverage pinned at 6 checks)
```

All six authored check lines printed identically by all four binaries
(basic decode, shared frame pointer, flipped storage, RLE boundaries/guards,
multi-direction layout, bounded truncation+garble fuzz); no ASan/UBSan/leak
errors. Post-run re-hash: drift []. All four binary sha256 distinct (e.g.
gcc-normal 7fb7323d…, clang-sanitize 44b5eea2…; full values in
docs/fleet/DC6_VERIFICATION.md and manifest.json).

```sh
python3 tools/repo_guard.py tree
git status --porcelain -- runtime/src/dc6.c runtime/src/dc6_test.c runtime/include/d2r/dc6.h
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
(no output from git status beyond untracked tests/astra_wave18/ and docs;
dc6.c, dc6_test.c, dc6.h unmodified vs HEAD)
```

## Coverage honesty / unsupported

- Real-asset smoke path compiled and linked but NOT run: no extracted .dc6
  or palette file exists in this tree (`find priv/game -iname '*.dc6'` →
  empty); none downloaded or published. No claim about real game sprites.
- No in-game rendering/boot integration claim: DC6 decode is not wired to a
  verified boot/frame path here; boot stops at D2.LNG loading and w17-world
  exclusively owns boot/canonical archive. This verifies the decoder unit
  contract only.
- Encoding 2 and 24-bit (flags=4) DC6 variants: parsed verbatim by dc6.c,
  zero authored coverage — unsupported/untested.
- Malformed-input fuzz is bounded to one authored 4×4 fixture (every byte
  offset truncated; 6 garble values × every offset); deliberately no broad
  corpus sweep.
- Single host/toolchain (aarch64 Linux, gcc 16.1.1 / clang 22.1.8); no
  macOS/iOS toolchain exercised.

## Source drift

dc6.c / dc6_test.c / dc6.h match HEAD exactly (unmodified in worktree); the
broader tree carries other owners' in-flight edits (Makefile, platform/,
several runtime modules) which are not inputs to this build; the post-run
re-hash proved no input changed under the run. Do not represent the whole
live tree as frozen or drift-free.

PROPOSALS: none — no change needed in files I don't own. Root/build may
include the four-file package above. w17-world retains all boot/canonical
ownership; w18-build owns aggregate gates and may reuse this runner for a
focused DC6 gate instead of a broad duplicate.

NEXT: if w17-world's canonical archive work exposes an extracted .dc6 +
palette pair, rerun with `--smoke` once (bounded, private outputs) and record
the real-asset idxhash separately from the six synthetic checks; until then
no further DC6 work adds value toward the D2.LNG boot blocker.
