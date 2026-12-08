# w12-saves status

Current task: complete. Inherited version96 save reader/writer verified
against the 87-check baseline and packaged with focused boundary/checksum/
roundtrip regressions + the missing format doc. No implementation errors were
demonstrated this wave, so `runtime/src/d2s.c` and `runtime/include/d2r/d2s.h`
are unchanged inherited content (both still untracked — they must be staged
with this package).

## Verified (2026-10-07)

Baseline before any edit (inherited files, all 4 configs):

- `make BUILD_DIR=build/w12-saves/mk-gcc build/w12-saves/mk-gcc/d2s_test` →
  `d2s_test: 87 checks, 0 failures`
- same with `CC=clang` → 87/0
- both compilers at `-O1 -fsanitize=address,undefined` with
  `detect_leaks=1` → 87/0

After adding `test_boundaries` (26 new checks; drafted privately under
build/w12-saves/draft first, then promoted):

- `make build/d2s_test && ./build/d2s_test` → `d2s_test: 113 checks, 0 failures`
- `make CC=clang -B build/d2s_test && ./build/d2s_test` → `113 checks, 0 failures`
- clang/gcc `-O1` ASan+UBSan private builds → `113 checks, 0 failures`, no
  leak reports (draft and promoted file byte-identical, diff-clean)
- `make runtime-module-d2s` → `PASS runtime/d2s`
- Real-schema smoke (fixture read-only, inherited):
  `./build/d2s_test --smoke build/w12-saves/smoke-r1 build/asset-finisher/data/ItemStatCost.txt`
  → 359 schema ids; `synthetic.d2s 1256 bytes ... round trip identical`;
  `d2s smoke: 7 checks, 0 failures`
- Mutation checks (private mutants of d2s.c, new tests must FAIL):
  - save capacity `cap < need` → `cap + 1 < need`: 3 new checks fail
    (the mutant also writes 1 byte past the caller buffer — the boundary is
    load-bearing);
  - mod cap `cap >= D2R_D2S_MAX_MODS` disabled: `257 mods rejected as limit`
    fails;
  - fix_checksum zeroed: repair + verify checks fail (14 failures overall).
- `python3 tools/repo_guard.py tree` → `clean — 0 violations`

New checks pin: save capacity/argument bounds (`cap=need-1` → ERR_TRUNCATED,
writes nothing; NULL buf/written → ERR_ARG), strict-mode every-truncation
sweep, checksum repair (stored-checksum corruption → fix → byte-exact
original; body-bit corruption → fix → loadable, re-save stable),
`D2R_D2S_MAX_MODS` boundary (256 round-trips, 257 → ERR_LIMIT), writer
structure validation (golem flag without golem item / tree missing a child
→ ERR_ITEM).

Known non-issue documented (docs/reversing/D2S.md): FILE-digest mode parses
without an item db by design, so saves with armor/weapon/quest items end in
`DIGEST-ERR stat id not in ItemStatCost schema`; not a parser defect
(smoke/db-backed parse round-trips identically).

No boot/canonical-build/game-execution claims — none run (not my lane).
No real user saves touched; all fixtures synthetic or read-only extracted
text under ignored build/.

## READY TO COMMIT

Files:

- runtime/include/d2r/d2s.h          (inherited, untracked — stage)
- runtime/src/d2s.c                  (inherited, untracked — stage)
- runtime/src/d2s_test.c             (modified: +26 boundary/checksum checks)
- docs/reversing/D2S.md              (new: format doc, facts + evidence)
- docs/fleet/status/w12-saves.md
- docs/fleet/outbox/w12-saves.md

Verify (re-run):

    make build/d2s_test && ./build/d2s_test
    # -> d2s_test: 113 checks, 0 failures
    make CC=clang -B build/d2s_test && ./build/d2s_test
    # -> d2s_test: 113 checks, 0 failures
    make runtime-module-d2s
    # -> PASS runtime/d2s

Optional (needs the ignored extracted ItemStatCost.txt):

    ./build/d2s_test --smoke build/w12-saves/smoke-r2 \
      build/asset-finisher/data/ItemStatCost.txt
    # -> round trip identical / d2s smoke: 7 checks, 0 failures

## Blockers / remaining

- None blocking this package.
- Save import/export for the app still needs a txt-backed item db
  (Armor/Weapons/Misc/ItemTypes) — new scope, needs an owner assignment;
  not a defect in this package.
