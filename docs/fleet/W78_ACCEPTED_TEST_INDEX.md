# W78 accepted focused-test index (range d9e0ded..60335ed, HEAD 60335ed)

Source-grounded index of the accepted focused test commands delivered by the
16 commits from `d9e0ded` ("Add checked bridge for parsed Excel table inputs")
through `60335ed` (HEAD). It extends, and should be read next to,
`docs/fleet/W64_ACCEPTED_TEST_INDEX.md` (anchor `863156c`), which carries the
full matrix detail for the three pre-existing lanes. This is a documentation
index only: it re-verifies Make wiring, byte identity against landing commits,
registration census, and private-evidence availability by text — it does **not**
re-run compilers, CMake, fixtures, or matrices. The acceptance *execution*
evidence stays in the wave reports cited per lane.

## Accepted Make targets (all verified at HEAD bytes)

| Target | Exact command | Fixture/recipe (landing commit) | Prerequisites | Acceptance evidence | Scope |
|---|---|---|---|---|---|
| `test-primary-adapter` | `make test-primary-adapter` | `tests/astra_wave55/primary_adapter_test.c` + `recipe.py` (`1bca787`; registered `863156c`) | `pkg-config sdl3` | `W61_BUILD_REGISTRATION.md`, W64 index | authored closure, GCC+Clang+ASan/UBSan, `--wrap` fault injection |
| `test-cine-install` | `make test-cine-install` | `tests/astra_wave50/cine_install_test.c` + `cine_install_recipe.py` (`20ffe9a`; registered `863156c`) | none | same | authored decoder seam (NOT codec evidence), legacy-default lane |
| `test-build-registration` | `make test-build-registration` | `tests/astra_wave61/registration_test.py` (`863156c`) | none | same | text/probe wiring gate; `--execute` reruns the two matrices above |
| `test-primary-host` | `make test-primary-host` | `tests/astra_wave62/primary_host_test.c` + `primary_host_recipe.py` (`5e26aa0`; registered `e644657`) | `pkg-config sdl3` | `W64_PRIMARY_STOP_ORIGIN_FIX.md` / `W65_PRIMARY_ORIGIN_REVIEW.md` | authored lifecycle + stop attribution; self-matrixing GCC/Clang+ASan/UBSan |
| `test-apple-resource-transfer` | `make test-apple-resource-transfer` | `tests/astra_wave62/resource_transfer_test.c` + `resource_transfer_recipe.py` (`119e6cc`; registered `e644657`) | none | `W63_RESOURCE_TRANSFER_REVIEW.md` | authored Apple arena transfer; self-matrixing |
| `test-excel-preflight` | `make test-excel-preflight` | `tests/astra_wave71/preflight_test.c` + `recipe.py` (`cfaded1`; registered `43ceafb`) | none | `W71_EXCEL_PREFLIGHT.md` + `W72_PREFLIGHT_REVIEW.md` (hash-bound ACCEPT) | authored standalone scratch compilability; GCC/Clang each +ASan/UBSan |
| `test-apple-primary-library-build` | `make test-apple-primary-library-build` | `tests/astra_wave71/apple_library_build_test.py` (`93c51dc`; registered `43ceafb`) | Linux-only (GNU ld wraps); CMake >= 3.24; system SDL3/zlib/bzip2 dev | `W71_APPLE_LIBRARY_BUILD.md` + `W74_APPLE_LIBRARY_PORTABILITY.md` | default-OFF `D2R_APPLE_BUILD_PRIMARY_HOST` CMake graph + authored consumer, GCC and Clang |

Scheduling facts (verified in `Makefile` and `tools/check_all.sh`, both
byte-identical to `43ceafb`): `test-excel-preflight` is the only one of these
that is a `check_all.sh` **default** lane (`single_pass`: the self-matrixing
recipe runs exactly once per default run — four compile+run lanes total).
`test-apple-primary-library-build` is classified **external**: explicit
`bash tools/check_all.sh --target test-apple-primary-library-build` only,
never a `--list` default. The other five are explicit Make opt-ins outside
check_all scheduling. Every fixture above is `ci_covered = false` (census):
none of this is CI-reliant, and no aggregate `make test` / `make runtime`
green is claimed or implied by any of it.

## Direct-run accepted scripts (no Make target, not in check_all)

- **Composed real-corpus consumer** — `e7e512c`:
  `nice -n 10 python3 tests/astra_wave74/excel_composed_corpus_test.py`
  (`W74_EXCEL_COMPOSED_CORPUS.md`). Feeds the *retained* W50 corpus
  (`build/w50-excel-real/run-cqiyc_13/`, manifest pinned to
  `2be1ed01aa0dc32e9c1c271db2a008ab0fddec281e5d92c741c2d29194fcf8bf`) through
  the accepted parsed/schema bridges + compiler + preflight; compares whole
  bins against W50 oracle bytes (monmode 68 B, monseq 6064 B, gcc and clang).
  **Missing-data skip is part of the contract**: absent/corrupt retained
  inputs exit 77 `SKIP (not acceptance)`; hash mismatch exits 1. Evidence
  scope: retained-corpus, ctypes shared-library lanes only — no sanitizer
  claim, no original-engine execution.
- **Source/configure Apple review** — `cdde3b2`:
  `nice -n 10 timeout 150 python3 tests/astra_wave74/apple_portability_test.py`
  (optional `--socket-header <retained xnu socket.h>`)
  (`W74_APPLE_LIBRARY_PORTABILITY.md`). Re-checks the 11-target / 47-TU
  primary-host library closure against `93c51dc`, coexistence configure, and
  Apple header conditional probes. Evidence scope: source/configure review;
  **Apple SDK builds are unavailable on this host** (its `SDK_DISCOVERY`
  reports no Xcode/SDK/osxcross) — no native link or device proof exists.
- **Wave-75 registration gate** — `43ceafb`:
  `nice -n 10 python3 -B tests/glm_wave75/registration_test.py`
  (`W75_ACCEPTED_CHECK_REGISTRATION.md`). Text/probe gate for the two wave-71
  Make lanes (wiring, PROBE_EXIT propagation, byte identity to `cfaded1`/
  `93c51dc`, census, runner parity). No compilation.

## Production-source acceptance pins (still live-verified)

`W72_PREFLIGHT_REVIEW.md` hash-bound the Excel bridge closure; all eight
SHA256 pins match the working tree at HEAD:

```text
9404ee8bc708047e…  runtime/include/d2r/excel_preflight.h
87e977f461b665f0…  runtime/src/excel_preflight.c
7dd724182d8550ff…  runtime/include/d2r/excel_parsed_input.h
b11c654cb43b0e75…  runtime/src/excel_parsed_input.c
30aa9b51a7b49387…  runtime/include/d2r/excel_schema_input.h
88860ce36e7c6804…  runtime/src/excel_schema_input.c
8c17f67db6f41088…  runtime/include/d2r/excel_compile.h
beb357d47e913607…  runtime/src/excel_compile.c
```

Changes to any pinned file void the corresponding lane's acceptance until
re-reviewed.

## Private image-binding verifier (W76)

`docs/fleet/W76_EXCEL_IMAGE_BINDING.md` ships a **private retained** recipe
(gitignored, not a tracked deliverable):
`python3 -B build/w76-excel-image-binding/verify.py` — stdlib-only, read-only;
hashes 38 pinned files (image, retained Ghidra exports/index, W45/W52 chain,
production sources) and re-derives the 1.14b schema stores. Its evidence scope
is **static binding only** (addresses are specific to `Game.exe`
SHA256 `0680e266…`; W55's 1.14d addresses do not apply). Availability of the
recipe and its evidence is a property of this machine's `build/` retention,
**not** a clean-checkout guarantee: if the retained inputs are pruned, the
verifier fails closed, which is a missing-data skip, not a regression.
Current availability: PRESENT (see verification below).

## Evidence-scope summary

- **Authored-only** (no game bytes): all seven Make lanes and the wave-75 gate.
- **Retained-corpus**: composed corpus script only; designed missing-data skip.
- **Static-binding**: W76 private verifier only; no execution/activation claim.
- **SDK unavailable**: `test-apple-primary-library-build` and the portability
  review are Linux evidence; native Apple SDK/library-device builds and app
  launch admission remain unverified (macOS recipe documented in W71, not run).

## Known remaining game-integration gaps (per the accepted reports)

Preflight/corpus/library success certifies none of: guest callback ABI and
cooperative stop; guest slot lifetime/address mapping; pre-existing or
dependent-table linker initialization; direct/indirect interception and
fallback; destination copy and post-compile index building; repeated driver
passes and teardown; production build wiring / runtime binding (W55
integration work, restated by W71/W72/W74). W76 adds: the separate full
monmode loader (`0x0065D230`, stride 52) is excluded — name-only matching is
insufficient, and replacement/fallback routing is unproven. No lane here is a
boot, a translated-game launch, or an aggregate-pass claim.

## Active candidates — NOT accepted

- **W77 Excel guest callbacks**: `docs/fleet/status/w77-excel-guest-callbacks.md`
  says IN PROGRESS with nothing READY TO COMMIT. No accepted evidence exists.
- **W78 replacement/fallback routing**: no accepted deliverable in this range.
- Do not infer current liveness of either from docs or from this index; any
  future acceptance needs its own hash-bound review like W72/W74.

## Verification (this index; stdlib-only, read-only)

Exact command:

```sh
nice -n 10 timeout 300 python3 -B build/w78-acceptance-index/verify.py
```

Output (run 2026-10-08, exit 0; full log `build/w78-acceptance-index/verify-output.txt`,
67 PASS / 0 FAIL; abridged to the non-repetitive lines here):

```text
PASS HEAD is the range end 60335ed | HEAD 60335ed
PASS all 17 range commits d9e0ded..60335ed are ancestors of HEAD
PASS PYTHON default is python3
PASS target test-primary-adapter is .PHONY
PASS target test-primary-adapter prerequisites exist | tests/astra_wave55/primary_adapter_test.c, tests/astra_wave55/recipe.py
PASS target test-primary-adapter dry-run recipe | python3 tests/astra_wave55/recipe.py
… (identical .PHONY/prereqs/dry-run triples PASS for all seven targets) …
PASS tests/astra_wave55/recipe.py byte-identical to 1bca787 | sha256 89de8898124bfafd60a6e4222043d0c8de0e6ffec9627ef17ac5f8f4804f5cca
… (byte-identity PASS for all 23 tracked files vs their landing/acceptance commits) …
PASS Makefile byte-identical to 43ceafb | sha256 cad40f5e73aae394f4c74dfa31778bcc0430545f128890a03f3de66b19b0e501
PASS tools/check_all.sh byte-identical to 43ceafb | sha256 cdcbe4629863788ffcf00dedcc3fa5ceee7b0eaeefca5d4ca67198fc26c6361f
… (W72 pin PASS lines for the eight Excel sources, hashes above) …
PASS census: tests/astra_wave71/preflight_test.c REGISTERED to exactly test-excel-preflight, not CI-covered
PASS census: tests/astra_wave71/apple_library_build_test.py REGISTERED to exactly test-apple-primary-library-build, not CI-covered
… (census PASS for all eight registered fixtures; glm_wave75 gate UNREGISTERED as expected) …
PRIVATE_EVIDENCE availability: present=10 missing=0 (gitignored; retention not guaranteed; not clean-checkout proof)
PASS W76 private verifier recipe currently available
PASS retained W50 corpus manifest matches composed-corpus pin | 2be1ed01aa0dc32e9c1c271db2a008ab0fddec281e5d92c741c2d29194fcf8bf
RESULT_SHA256=8b089e032af82547c83d4bd56dda305217996c59006f5057bae8ef6c46541645
PASS W78 accepted-test index
```

The script makes two classes of statement that must not be conflated:
tracked-file wiring/bytes (PASS/FAIL) and private `build/` evidence
availability (PRESENT/MISSING lines; missing private data is reported, never
scored). W76's verifier itself was also run fresh today and passed:

```text
$ nice -n 10 timeout 110 python3 -B build/w76-excel-image-binding/verify.py
PASS provenance: 38 pinned files; image, retained exports/index, W45/W52 selected chain, production sources
PASS retained Ghidra rows: 10 indexed reads; instruction ranges bound to exact 1.14b PE
PASS direct calls: driver 006116a5/006117ee -> 006bee20; compiler -> 006be8d0/006bec40/006be7d0; both schema loaders -> driver
PASS schemas: monmode code/10 stride4 slot00963c9c; monseq 17/13/4/4/4 stride6 slots009647ec/00963c9c; end/0/0/0/0
PASS ABI: compiler five stack args RET20; packed register stack(object,code) RET8; string ECX/EDX RET; packed lookup stack(object,code,1) RET12
PASS archive: selected W45 members match compile hashes; direct CALL26 relocations match; 7 sorted indirect target entries resolve by ABS64 relocation
PASS W52 executable: command PE hash matches; 2 driver and 3 callback direct BL targets; 7 final indirect pointers equal lifted symbol addresses
PASS scope: static source/PE/archive binding only; no guest execution, builds, writes, network, activation or equivalence claim
```

No compiler, CMake configure/build, fixture, sanitizer, boot, or check_all
matrix was executed for this index; the composed-corpus and portability
scripts were likewise not re-run (their acceptance runs are `e7e512c`/`cdde3b2`
evidence at byte-identical inputs, verified above).
