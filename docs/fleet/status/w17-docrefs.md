# w17-docrefs — status

## Current task

Wave-17 docrefs mission complete. Both inherited dangling references are
resolved; the license checker's known-dangling registry entry for
`README.d2r.md` is now inert (verified). No upstream/vendored file was
touched; no byte-identity or legal claim is made anywhere.

## What changed

1. `runtime/include/d2r/cof.h` — **comment-only** one-line fix: line 5
   `docs/reversing/UNIT_ANIM.md` → `docs/reversing/UNIT_ASSETS.md` (the real
   wave-13 doc; confirmed present). No code, no ABI, no API change; both
   compilers build the header and `runtime/src/cof.c` clean at
   C11 `-Wall -Wextra -Werror`.
2. `third_party/softfloat/README.d2r.md` — **new**, resolves the pointer
   cited at `d2r_softfloat.c:2` (predecessor-reported by w12-licenses,
   checker-registered known-dangling by w15-license-check). Small, accurate:
   67 upstream files vs 4 locally authored files; license pointer to
   `COPYING.txt` (Regents, applies whole-release and per-file; not
   reproduced, to avoid drift); the one-command build with its two suppressed
   diagnostics; integration limits (no build target compiles/links the
   directory, `d2r_softfloat.h` has no consumers outside `third_party/`,
   shipped fp80 explicitly needs no SoftFloat — re-verified by grep today);
   open provenance (no upstream commit hash, no pristine copy → byte-level
   identity **not** verified). Self-identifies "Not part of the SoftFloat
   distribution". Vendored upstream sources and the 3 wrapper files
   themselves were not edited.
3. `docs/THIRD_PARTY.md` — the follow-up w15-license-check outboxed ("ping
   me" trigger: README added): contents line 70 → 71 files, 3 → 4 locally
   authored with a README bullet; integration-status paragraph re-verified
   2026-10-07 and ownership pointers updated (this doc + README now wave-17
   w17-docrefs per FLEET_WAVE17; vendored tree remains fp80 lineage, no
   wave-17 fp80 agent); section retitled "Executable checks and the README
   reference" with the resolution/inert-registry history. Checker and test
   mentions plus the AbyssEngine pin preserved (live consistency tests
   depend on them — green).

## Verified evidence (repo root, 2026-10-07; run dir `build/w17-docrefs/run-20261007-193023-a/`, ignored)

```
nice -n 10 python3 tools/check_third_party.py
→ OK — 12 checks passed, 0 violation(s), 0 documented known-dangling
  reference(s), 0 skipped
  ([note] third_party/softfloat/README.d2r.md present — registry entry
   resolved; [ok] census: 59 upstream .c + 7 upstream headers + COPYING.txt
   + 3 locally authored = 71 files; [ok] d2r_softfloat.c reference
   README.d2r.md resolves)
nice -n 10 python3 -m unittest tests.test_third_party
→ Ran 21 tests ... OK (exit 0)
nice -n 10 python3 tools/check_doc_links.py --root .
→ scanned: 771 files (268 markdown, 308 C/H); 619 links/references checked
  ok: 230 (code-doc: 133, inline: 97)  broken: 0   EXIT=0
  (baseline before my edits: broken: 2 — exactly the two assigned findings;
   the cine/STORM findings had already self-resolved when their owners
   landed docs/reversing/CINEMATICS.md and STORM_HARNESS.md)
nice -n 10 python3 tests/test_doc_links.py
→ Ran 27 tests ... OK (exit 0)
python3 tools/repo_guard.py tree
→ repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
checker run twice + diff → DETERMINISTIC: outputs identical

nice -n 10 gcc   -std=c11 -Wall -Wextra -Werror -Iruntime/include \
  -c <TU incl. d2r/cof.h> -o cof_include_gcc.o    # OK
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -Iruntime/include \
  -c <TU incl. d2r/cof.h> -o cof_include_clang.o  # OK
nice -n 10 gcc/clang (same flags) -c runtime/src/cof.c   # OK ×2
nice -n 10 gcc/clang -std=c11 -Wall -Wextra -Werror -Ithird_party/softfloat \
  -c third_party/softfloat/d2r_softfloat.c -o d2r_softfloat_{gcc,clang}.o  # OK ×2
  (proves the README's documented build command verbatim; object sha256s in
   run dir objects.sha256)
```

Input hashes (unchanged from predecessor records): COPYING.txt
`145ea96b4a4a04a1…`, AbyssEngine-MIT.txt `5abb047b19f83721…`.
Pre-edit cof.h sha256 `2ca68476da8f6780…` → post-edit
`1c62a82598809e8e…` (comment-only diff). Deliverables: README.d2r.md
`95dfc8737dc004d9…`, THIRD_PARTY.md `06e8ab0c9ffb41e6…`.

## Known limitations / honesty notes

- check_doc_links exit 0 is a working-tree snapshot; peers edit
  concurrently, so totals drift (771 files at this run vs 728 at w15).
- The license checker's census `[ok]` string still says "+ 3 locally
  authored = 71 files": its static wording counts the 3 wrapper-class files
  (SOFTFLOAT_LOCAL_FILES) while README.d2r.md rides in as the
  expected-optional 4th. Tool is not mine; proposed in outbox.
- The now-inert `KNOWN_DANGLING` registry entry in
  `tools/check_third_party.py` stays in place (checker owner lineage's call;
  harmless, keeps old fixtures valid).
- Upstream SoftFloat commit hash remains unknown; byte-level upstream
  identity unverified and explicitly **not** claimed (stated in README and
  doc "Provenance gaps").
- No new C beyond two throwaway compile TUs under the ignored run dir; no
  gameplay, device or determinism claims made or implied.

## READY TO COMMIT

- runtime/include/d2r/cof.h          (comment-only edit)
- third_party/softfloat/README.d2r.md (new)
- docs/THIRD_PARTY.md
- docs/fleet/status/w17-docrefs.md
- docs/fleet/outbox/w17-docrefs.md

(`build/w17-docrefs/**` is ignored, not part of the commit.)

READY TO COMMIT verification commands (root):

```sh
nice -n 10 python3 tools/check_third_party.py   # expect OK, 0 violations, 0 known-dangling, [note] registry entry resolved
nice -n 10 python3 -m unittest tests.test_third_party   # expect: Ran 21 tests ... OK
nice -n 10 python3 tools/check_doc_links.py --root .    # expect: broken: 0, EXIT=0
nice -n 10 python3 tests/test_doc_links.py              # expect: Ran 27 tests ... OK
python3 tools/repo_guard.py tree                        # expect: clean
```
