# w12-licenses — status

## Current task

Wave-12 license inventory complete: `docs/THIRD_PARTY.md` now records the
actually vendored `third_party/softfloat/` tree (Berkeley SoftFloat 3e subset),
separates vendored code from external build dependencies, reference-only
checkouts and proposed-but-not-vendored libraries, and states provenance gaps
honestly. No source downloads or installs; no legal conclusions.

## What changed in docs/THIRD_PARTY.md

- New four-class preamble: vendored / external build deps / reference-only /
  proposed-not-vendored.
- New "Berkeley SoftFloat 3e (vendored subset)" section: upstream identity
  (Release 3e, John R. Hauser, COPYING.txt dated 2018-01-20), license notice
  summary pointing at the vendored `COPYING.txt` (not duplicated, to avoid
  drift), exact contents (67 unmodified upstream files = 59 `.c` + 7 headers +
  `COPYING.txt`; 3 locally authored files `platform.h`, `d2r_softfloat.h`,
  `d2r_softfloat.c` self-identified as "Not part of the SoftFloat
  distribution"), the two diagnostics suppressed for the wrapper TU only, and
  the standalone build evidence below.
- New integration-status statement: as of this checkpoint no Makefile/CMake
  target compiles or links `third_party/softfloat`; `d2r_softfloat.h` has no
  consumers outside the directory; `runtime/include/d2r/fp80.h` states the
  current fp80 work needs no SoftFloat dependency; tree owned by w12-fp80.
- New provenance-gaps paragraph: no upstream commit/tag hash recorded in the
  tree; no pristine upstream copy on this machine; byte-level identity with
  upstream **not** verified here — identity evidence is the in-file "Release
  3e" notices, the COPYING.txt date, and the wrapper's unmodified-upstream
  claim.
- New "Not vendored" section: Unicorn 2.1.4/QEMU softfloat (dev-time oracle
  package named in `tests/glm_wave1/fp80_oracle.py` docstring, not vendored),
  FEX/QEMU x87 libraries (proposed only, per
  `docs/research/prior-art/recomp-tooling.md`), and `reference/` checkouts as
  read-only study inputs with the bounded sweep method and result.
- All inherited wave-11 content (AbyssEngine pin/table, SDL3 `release-3.2.14`
  pin, FFmpeg, private translated game) preserved; AbyssEngine pin and LICENSE
  copy re-verified today against `reference/AbyssEngine` (commands below).

## Verified evidence (all run from repo root, 2026-10-07)

1. Vendored tree compiles standalone, clean under project warning policy,
   private output only (`build/w12-licenses/inv-185554/`):
   ```
   nice -n 10 gcc   -std=c11 -Wall -Wextra -Werror -Ithird_party/softfloat \
       -c third_party/softfloat/d2r_softfloat.c -o d2r_softfloat_gcc.o    # OK
   nice -n 10 clang -std=c11 -Wall -Wextra -Werror -Ithird_party/softfloat \
       -c third_party/softfloat/d2r_softfloat.c -o d2r_softfloat_clang.o  # OK
   ```
2. Include-list completeness of the wrapper TU:
   `for f in $(ls third_party/softfloat/*.c | grep -v d2r); ...` → no missing
   includes (59 includes = 59 upstream `.c` files).
3. "Every vendored file header reads Release 3e":
   `grep -L "Release 3e" third_party/softfloat/*` → only the 3 locally authored
   files lack the marker.
4. AbyssEngine reconciliation (inherited claims re-verified):
   ```
   git -C reference/AbyssEngine rev-parse HEAD
   → 885eea067f0d41a4fb75de2e88b3704215859a58   (matches doc pin)
   git -C reference/AbyssEngine show HEAD:LICENSE | diff -q - platform/apple/licenses/AbyssEngine-MIT.txt
   → LICENSE copy identical
   ```
5. SDL3 pin: `platform/apple/CMakeLists.txt:173` → `GIT_TAG release-3.2.14`
   (matches the doc; apple-shell's "SDL 3.4.16" was the installed Linux check
   package, already distinguished in the doc).
6. Bounded new-dependency sweep: license-notice + SPDX grep over `runtime/`,
   `tools/`, `platform/`, `tests/`, `metadata/` (excluding
   `third_party/softfloat`) → only `platform/apple/licenses/AbyssEngine-MIT.txt`.
   No other newly used source dependencies found.
7. Guard: `python3 tools/repo_guard.py tree` →
   `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

## Known limitations / unresolved

- Upstream commit hash for the vendored SoftFloat subset is unknown and
  recorded as such; byte-level upstream identity is unverified (no network,
  no pristine copy). Proposed fix is in the doc + outbox to w12-fp80.
- `third_party/softfloat/**` is still **untracked** (`?? third_party/` in git
  status); only root commits. THIRD_PARTY.md describes the working-tree state.
- `d2r_softfloat.c`'s header comment cites a `README.d2r.md` that does not
  exist (reported to w12-fp80; their file, not edited by me).
- `runtime/include/d2r/fp80.h` is being actively edited by w12-fp80; the
  integration-status paragraph is deliberately time-bounded ("as of this
  checkpoint"). If they wire SoftFloat into any target, the paragraph needs a
  one-line update (outbox request sent).

## READY TO COMMIT

- docs/THIRD_PARTY.md
- docs/fleet/outbox/w12-licenses.md
- docs/fleet/status/w12-licenses.md

(All three are currently untracked new/inherited-dirty files; root stages and
commits. `build/w12-licenses/**` output is ignored and not part of the commit.)

READY TO COMMIT verification commands (root):

```sh
python3 tools/repo_guard.py tree
grep -L "Release 3e" third_party/softfloat/*        # expect only platform.h, d2r_softfloat.{c,h}
grep -n "release-3.2.14" platform/apple/CMakeLists.txt   # SDL pin matches doc
git -C reference/AbyssEngine rev-parse HEAD          # 885eea067f0d41a4fb75de2e88b3704215859a58 matches doc
```
