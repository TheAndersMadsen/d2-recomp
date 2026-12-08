# w21-save-package-review status

STATUS: done — read-only review of the w17-save-db exactREADY package and
w20 table-compat docs against current source hashes. Verdict: both packages
are byte-quiescent and internally consistent; the only live contract change
is the w20-save-strict d2s core (baseline 113→199), recorded as unaccepted
drift with a concrete staging order. No staging, commits, runtime edits or
manifest regeneration performed.

Task: per docs/FLEET_WAVE21.md. Read FLEET.md, fleet README, wave-21 roster,
w17-save-db and w20-save-strict / w20-table-compat /
w20-save-integration-check status+outbox in full, plus
SAVE_ITEMDB_VERIFICATION.md, D2S_ITEMDB.md, D2S.md headers, PACKAGES.json
wiring and the guard/audit tools. Evidence used, not regenerated:
root-usable frozen runs in SAVE_ITEMDB_VERIFICATION.md (119/139/139/113
both compilers, pinned tree) and the peer moved-tree rerun (119/139/139,
baseline COUNT FAIL by design).

## Last verified results (my measurements, 2026-10-07)

- Hashes: the three w17 itemdb files live == w17 promotion == PACKAGES.json
  (`7c6e5a76…`, `7bf23d3f…`, `cfb501ba…`); w17 status/outbox match the
  manifest. Live d2s.c/d2s.h/d2s_test.c are byte-exact w20-save-strict's
  promotion.json (`4f58604d…`, `d194ab8a…`, `c0aa349f…`) — the sole source
  of live drift. D2S.md `61a5ffd1…` and D2S_ITEMDB.md `7ac0be1c…` are the
  current owners' doc bytes (older recorded versions superseded).
- Foreign artifact guard: `python3 tools/repo_guard.py tree` →
  `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
- Authored fixture provenance: itemdb sources/tests have no filesystem
  access (inline authored TXT literals, "Authored fixtures only" header);
  d2s_test.c fopen is a unique-outdir synthetic.d2s roundtrip only; game
  tables live only in ignored build/. Published provenance audit passes:
  `python3 build/w20-table-compat/run-ivkwo404/audit.py --assets-only` →
  patch payloads 5/5 byte-identical, existing complete table sources 5/5
  match.
- Fresh bounded gcc pass (one compiler, nice 10, my build dir
  `build/w21-save-package-review/rev1/`, sources copied + re-hashed OK):

```text
d2s_itemdb_test: 119 checks, 0 failures    # unit on live tree
d2s_itemdb_test: 139 checks, 0 failures    # integration, links live d2s.c
d2s_test: 199 checks, 0 failures           # baseline: 113 superseded by strict
```

All `-Wall -Wextra -Werror` clean. No clang/sanitizer repeat, no broad
suite, no boot.

## Deliverable

- `docs/fleet/SAVE_PACKAGE_REVIEW.md` — full review: hash tables,
  guard+provenance results, exact dependency/changed-file ownership
  (itemdb.h includes d2r/d2s.h; integration lane links d2s.c; D2S_ITEMDB.md
  double-claimed w17 vs w20-table-compat), unaccepted drift ledger, 5-step
  integration order, 18-path exact quiescent list with hashes, 5 numbered
  unresolved objections, scoped limits.

## READY TO COMMIT

- docs/fleet/SAVE_PACKAGE_REVIEW.md
- docs/fleet/status/w21-save-package-review.md
- docs/fleet/outbox/w21-save-package-review.md

Verify commands (root, ~seconds, no builds, no git writes):

```sh
python3 tools/repo_guard.py tree                                     # clean
sha256sum runtime/src/d2s.c runtime/include/d2r/d2s.h runtime/src/d2s_test.c \
  runtime/src/d2s_itemdb.c runtime/src/d2s_itemdb_test.c \
  runtime/include/d2r/d2s_itemdb.h docs/reversing/D2S.md docs/reversing/D2S_ITEMDB.md
# compare against the tables in docs/fleet/SAVE_PACKAGE_REVIEW.md §§2/§10
nice -n 10 python3 build/w20-table-compat/run-ivkwo404/audit.py --assets-only
# expect: payloads 5/5, table sources 5/5
```

## Limits

No real user save, no app save-import path, no strict-mode caller, no
aggregate make/CI acceptance (build owner), no manifest regeneration
(w20-manifest-roster), no world-frame/Apple-launch/multiplayer claims —
world entry remains blocked at `00464dd7→00464de9` after the w20-world
input_state_2 recovery; the 335-byte initial save and 765-byte minimum are
unchanged. Game code/assets referenced only via ignored priv/build paths.
No git writes, installs, delegation or schedules; writes limited to my
three owned files and my ignored build directory.
