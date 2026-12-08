# w15-license-check — status

## Current task

Wave-15 mission complete: added small deterministic local checks for the
license files and source notice references documented in
`docs/THIRD_PARTY.md`, and repaired the dangling SoftFloat `README.d2r.md`
reference **by doc explanation** (the vendored `third_party/softfloat/` tree
itself was not touched — owned by the fp80 lineage). No downloads, no legal
conclusions, no "unmodified upstream" assertion (no pristine copy exists on
this machine; the doc's Provenance-gaps statement stands).

## Files (all owned)

- `tools/check_third_party.py` — new, stdlib-only, deterministic (fixed order,
  no timestamps). Checks, against the live checkout:
  census of `third_party/softfloat/` (59 upstream `.c` + 7 upstream headers +
  `COPYING.txt` + 3 locally authored wrappers = 70 files, exact classes),
  "Release 3e" notice in all 67 upstream files (incl. COPYING.txt), the
  locally authored files' "Not part of the SoftFloat distribution"
  self-identification, the Regents copyright notice in COPYING.txt (matched
  after whitespace normalisation — the notice is line-wrapped), the exact
  include list of `d2r_softfloat.c` (no missing/stale), existence of the two
  documented license files with sha256 prefixes, byte equality of
  `platform/apple/licenses/AbyssEngine-MIT.txt` vs
  `reference/AbyssEngine/LICENSE` (skipped if the checkout is absent), the
  `GIT_TAG release-3.2.14` SDL3 pin, the AbyssEngine reference HEAD vs the
  pinned `885eea067f0d…` (skipped if not a git checkout), and `.md`/`.txt`
  references in the three wrapper files. `README.d2r.md` is a registered
  known-dangling reference (`[known]`, non-fatal); any other missing
  document reference fails. Exit codes 0 clean / 1 error / 2 violations.
- `tests/test_third_party.py` — new, 21 unittest cases over synthetic
  fixture trees in unique per-run temp dirs (no live-tree mutation, no
  races): passing tree, determinism, known-dangling reported-not-fatal,
  registry-resolved-becomes-inert, skip paths, census/notice/include-list/
  license-drift/pin-drift/undocumented-reference failures, CLI exit codes,
  and read-only live-doc↔tool consistency (pin + checker mention).
- `docs/THIRD_PARTY.md` — edited; all inherited wave-11/12 content preserved
  verbatim except two owned updates: (1) the vendored-tree owner pointer now
  names the fp80 lineage (w12-fp80, still active as w13-fp80-lifter) plus the
  wave-15 owner of this doc; (2) new subsection "Executable checks and the
  dangling README reference" documenting what the checker covers, that it
  asserts no upstream identity, and the README.d2r.md repair-by-explanation
  (reference left in place for the fp80 owners; content a README would carry
  is the SoftFloat section itself; registry semantics).

## Verified evidence (2026-10-07, repo root; full log `build/w15-license-check/run-191607-298448/outputs.txt`)

```
python3 -m unittest tests.test_third_party -v   → Ran 21 tests ... OK (exit 0)
python3 tools/check_third_party.py              → OK — 11 checks passed,
  0 violation(s), 1 documented known-dangling reference(s), 0 skipped
  (includes: census 70 files; Release-3e in 67; Regents notice
  sha256 145ea96b4a4a04a1…; AbyssEngine-MIT.txt sha256 5abb047b19f83721…
  byte-identical to reference/AbyssEngine/LICENSE; HEAD 885eea067f0d… matches pin)
run twice + diff                                → DETERMINISTIC: outputs identical
python3 tools/repo_guard.py tree                → clean (0 violations)
```

Input hashes (frozen at checkpoint): COPYING.txt
`145ea96b4a4a04a1a7738d2a2bf9e830f861971e69606187b018d9e8fc0b95c7`,
AbyssEngine-MIT.txt / reference LICENSE
`5abb047b19f83721323dc791acc89252f5fa6ea67a76ce2e742562d08dbfdf48`.
Deliverable sha256: check_third_party.py `b2934fc5887d45b8…`,
test_third_party.py `01c2413427785ed4…`, THIRD_PARTY.md `5f0e54a5bd849116…`.

No new C was added (checks are Python), so no compiler run was needed this
wave; the vendored tree's GCC/Clang build evidence from w12-licenses is
inherited unchanged and the vendored sources were not modified by me.

## Known limitations / unresolved

- Upstream commit hash for the vendored SoftFloat subset still unknown;
  byte-level upstream identity unverified (no network, no pristine copy) —
  stated in the doc, outboxed to the fp80 owners (carried over from w12).
- `third_party/softfloat/**` remains untracked; only root stages/commits.
- If the fp80 owners add `README.d2r.md`, the checker notes the registry
  entry resolved and the doc's "does not exist as of this checkpoint"
  wording plus the census line will want a one-line follow-up (outboxed).
- `make test` uses an explicit file list; my tests are invoked as
  `python3 -m unittest tests.test_third_party`. Adding them to the Makefile
  list is w15-build's call (proposed in outbox).

## READY TO COMMIT

- tools/check_third_party.py
- tests/test_third_party.py
- docs/THIRD_PARTY.md
- docs/fleet/outbox/w15-license-check.md
- docs/fleet/status/w15-license-check.md

(`build/w15-license-check/**` output is ignored and not part of the commit.)

READY TO COMMIT verification commands (root):

```sh
python3 -m unittest tests.test_third_party
python3 tools/check_third_party.py        # expect OK, 1 known-dangling, 0 violations
python3 tools/repo_guard.py tree          # expect clean
```
