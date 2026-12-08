# Save package review — w21-save-package-review

Date: 2026-10-07. Agent: w21-save-package-review (glm-5.3-flash), wave 21.
Read-only review of the completed w17-save-db exactREADY package and the
w20 table-compat documentation against current live source hashes. No
staging, no commits, no runtime/test/build edits, no manifest regeneration
(w20-manifest-roster owns `docs/fleet/PACKAGES.json`). All commands run at
nice 10; the only fresh execution is one bounded gcc pass (unit,
integration, baseline lanes) in my own ignored build directory plus
read-only hash checks and the published `--assets-only` provenance audit.
No broad suites were run. Inherited dirt preserved.

## 1. Packages reviewed (owner claims, located and hashed)

| Package | READY paths (exact) | Owner claim source |
|---|---|---|
| w17-save-db | `runtime/include/d2r/d2s_itemdb.h`, `runtime/src/d2s_itemdb.c`, `runtime/src/d2s_itemdb_test.c`, `docs/reversing/D2S_ITEMDB.md`, own status/outbox | `docs/fleet/status/w17-save-db.md` |
| w20-table-compat | `docs/reversing/D2S_ITEMDB.md`, own status/outbox (docs only) | `docs/fleet/status/w20-table-compat.md` |
| w20-save-strict (context) | `runtime/src/d2s.c`, `runtime/include/d2r/d2s.h`, `runtime/src/d2s_test.c`, `docs/reversing/D2S.md`, own status/outbox | `docs/fleet/status/w20-save-strict.md` |
| w20-save-integration-check (context) | `tests/astra_wave20/save_itemdb_verify.py`, `docs/fleet/SAVE_ITEMDB_VERIFICATION.md`, own outbox | `docs/fleet/status/w20-save-integration-check.md` |

## 2. Hash verification (my measurement, sha256sum, 2026-10-07)

w17-save-db runtime trio — live == w17 promotion == `PACKAGES.json`:

```text
7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac  runtime/include/d2r/d2s_itemdb.h
7bf23d3f8d619b12659dc70d62bfa832df508a4929b154ff6de17ddf9264a728  runtime/src/d2s_itemdb.c
cfb501ba00ee16db40db84baa4be27f4e2f7d3a9ec9efd6d4cb100ebaab87315  runtime/src/d2s_itemdb_test.c
```

w17 fleet files — live == `PACKAGES.json` (`7c5131a1…`, `da6a64dd…`): no
drift since manifest generation.

Save core — live d2s.c/d2s.h/d2s_test.c are byte-exact the w20-save-strict
`promotion.json` (`4f58604d…`, `d194ab8a…`, `c0aa349f…`); they are NOT the
bytes the w17 package froze (`67a2a35e…`, `c4386bf0…`, `da2fa599…`) and NOT
the bytes in `PACKAGES.json` for w12-saves/asset-finisher. Docs moved too:
`D2S.md` live `61a5ffd1…` (w20-save-strict; w12-saves recorded
`96aa02bd…`); `D2S_ITEMDB.md` live `7ac0be1c…` (w20-table-compat's edit;
w17 recorded `2ce3d3f5…`). `save_itemdb_verify.py` live `818cef44…`,
`SAVE_ITEMDB_VERIFICATION.md` live `6f133676…`, w20 statuses/outboxes live
as listed in my status file. Every save-lane file is still untracked;
nothing is committed.

## 3. Root-verified 119/139/113 evidence — status

`docs/fleet/SAVE_ITEMDB_VERIFICATION.md` (w20-save-integration-check) holds
the root-usable frozen evidence: gcc run `…T200022-351258`, clang
`…T200027-351538`, both PASS on the pinned w17 tree (unit 119 /
integration 139 / sanitize 139 / baseline 113, frozen drift 0). That
evidence remains valid for the tree pinned in its `inputs.sha256`. On the
moved live tree their own re-run `…T200406-357123` kept
119/139/139 and honestly failed the pinned 113 baseline (got 199) —
recorded there as correct behaviour, not a regression.

## 4. Fresh bounded measurement (gcc only, my build dir)

Snapshot + exact commands (`build/w21-save-package-review/rev1/`, sources
copied then re-hashed after the run — all OK):

```sh
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -I"$r/include" \
  "$r/src/d2s_itemdb.c" "$r/src/d2s_itemdb_test.c" -o "$r/unit-gcc"
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -DD2R_D2S_ITEMDB_INTEGRATION \
  -I"$r/include" "$r/src/d2s_itemdb.c" "$r/src/d2s_itemdb_test.c" \
  "$r/src/d2s.c" -o "$r/integration-gcc"
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -I"$r/include" \
  "$r/src/d2s.c" "$r/src/d2s_test.c" -o "$r/baseline-gcc"
```

Actual output, live tree of today:

```text
d2s_itemdb_test: 119 checks, 0 failures    # unit
d2s_itemdb_test: 139 checks, 0 failures    # integration (links live d2s.c)
d2s_test: 199 checks, 0 failures           # baseline: 113 contract superseded
```

Conclusion: the w17 itemdb module and its integration composition hold on
the w20-save-strict core, warning-clean, with the sole live contract change
being baseline 113→199. No sanitizer/clang repeat (peer evidence covers
both on the moved tree); no broad suite.

## 5. Foreign artifact guard

```text
$ nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)   # rc=0
```

## 6. Authored fixture provenance

- `runtime/src/d2s_itemdb.c` and `d2s_itemdb_test.c` contain no
  `priv/`, `fopen`, `open(`, `realpath` or `getenv` references; the module
  takes caller byte spans. The test's tables are inline authored TXT
  literals (codes `a01/w01/w00/tbk/ibk/q01…`, types `ques/norm/qsub/deep`,
  cycles, `Expansion` skip rows) and its header comment states "Authored
  fixtures only". w17's promotion froze exactly these bytes.
- `runtime/src/d2s_test.c` uses `fopen` only for a unique-output-dir
  `synthetic.d2s` write/re-read roundtrip (authored doc, temp path) — no
  real-save input. `runtime/src/d2s.c` has no filesystem access.
- w20-table-compat's game-derived tables (659-item set, patch MPQ member
  slices, expected arrays) live only in ignored
  `build/w20-table-compat/run-ivkwo404/{tables,existing-tables}/`. The
  published provenance audit is read-only (asserts + prints) and passes
  today:

```text
$ nice -n 10 python3 build/w20-table-compat/run-ivkwo404/audit.py --assets-only
Patch raw stored payloads: 5/5 byte-identical; no compression or encryption
Existing complete table source hashes: 5/5 match
Live source comparison skipped by explicit --assets-only        # rc=0
```

No Blizzard bytes in any tracked file; provenance of every fixture in the
reviewed packages is authored or ignored. PASS.

## 7. Dependency and changed-file ownership (exact)

- `runtime/include/d2r/d2s_itemdb.h:4` includes `"d2r/d2s.h"` — the w17
  package has a header dependency on the save core that w20-save-strict
  changed. The unit lane does not link `d2s.c`; the integration lane links
  it (macro `D2R_D2S_ITEMDB_INTEGRATION`). Both lanes verified green on the
  new core (§4; peer moved-tree run §3).
- Current save-core owner per wave-21 roster: w20-save-strict
  (`d2s.c`, `d2s.h`, `d2s_test.c`). The still-recorded w12-saves /
  asset-finisher READY claims on those three files (manifest
  `ready_overlap`) are historical — never stage the d2s core from them.
- `docs/reversing/D2S_ITEMDB.md` is claimed by both w17-save-db and
  w20-table-compat. The live bytes are w20-table-compat's edit and embed
  w17's verification shell block and trait rules unchanged, plus the
  wave-20 limits and complete-table sections. Staging the w17-recorded
  bytes (`2ce3d3f5…`) would silently revert wave-20 documentation; stage
  the live bytes once.
- `docs/reversing/D2S.md` is now w20-save-strict's; `w12-saves`' recorded
  version is superseded.
- Aggregate build checks remain the build owner's lane (w18-build recorded
  in w20 statuses; wave 21 assigns w20-build-finish); no status published
  by either yet. The manifest (`PACKAGES.json`) has no w20 save entries and
  records pre-strict d2s core hashes — regeneration belongs to
  w20-manifest-roster, deliberately not done here.

## 8. Unaccepted drift ledger (live changes vs the root-verified tree)

| Path | root-verified / recorded | Live now | Attribution |
|---|---|---|---|
| `runtime/src/d2s.c` | `67a2a35e…` | `4f58604d…` | w20-save-strict promotion |
| `runtime/include/d2r/d2s.h` | `c4386bf0…` | `d194ab8a…` | w20-save-strict promotion |
| `runtime/src/d2s_test.c` | `da2fa599…` | `c0aa349f…` | w20-save-strict (+86 policy checks) |
| `docs/reversing/D2S.md` | `96aa02bd…` | `61a5ffd1…` | w20-save-strict |
| `docs/reversing/D2S_ITEMDB.md` | `2ce3d3f5…` | `7ac0be1c…` | w20-table-compat |
| baseline lane contract | `113 checks` | `199 checks` (observed §4) | w20-save-strict |
| `docs/fleet/PACKAGES.json` | w17-era snapshot | stale for all w20 save lanes | manifest owner pending |

The three w17 itemdb files and w17's status/outbox have zero drift. Until
root accepts the w20-save-strict package, the d2s-core changes above are
unaccepted drift relative to every package that froze the prior core —
including the pinned 113 baseline in `SAVE_ITEMDB_VERIFICATION.md` and the
"113" line in `D2S_ITEMDB.md`'s observed-results text.

## 9. Concrete integration order (root executes; staging is root's alone)

1. **w20-save-strict package first** (six exact paths from its status).
   It owns the d2s core that the itemdb integration lane links and defines
   the current baseline count. Verify per its status frozen block
   (`build/w20-save-strict/verify.py`, 199/199/139/139/119 per compiler).
2. **w17-save-db package** — the three runtime files + status/outbox
   (byte-stable, §2). For the shared doc, stage `docs/reversing/D2S_ITEMDB.md`
   as the live `7ac0be1c…` bytes (see step 3; do not resurrect `2ce3d3f5…`).
3. **w20-table-compat package** — its status/outbox; `D2S_ITEMDB.md`
   arrives with step 2 as the single shared file, staged once.
4. **w20-save-integration-check package** — runner + doc + outbox. Note in
   the commit message that its pinned 113 baseline intentionally fails on
   the moved tree until its owner re-pins (their own stated plan).
5. **Gates between steps**: `python3 tools/repo_guard.py tree` (clean
   today); `git diff --check` on staged files; re-hash staged bytes against
   §2. Defer manifest regeneration to w20-manifest-roster and aggregate
   make/CI acceptance to the build owner. Defer any app callsite decision
   for `d2r_d2s_parse_ex` — none exists today; no boot save-import path
   uses the db or the policy API.

## 10. Exact quiescent path list (byte-stable at review time)

Safe to stage in the order above; hashes re-verified 2026-10-07:

```text
4f58604dfbb8542de539e3c38f3eeba8ea3b8c504878efdb9fc9d08aa5f71894  runtime/src/d2s.c
d194ab8a0a6f9260429a120b7ea92d80c691d208577bdc473703ed308f26ebf2  runtime/include/d2r/d2s.h
c0aa349fadcf25c6a6f5a2fdc16f8b8abbd016ccbbdc09e268be539aa7249717  runtime/src/d2s_test.c
61a5ffd1d78b344040c0f0caf737a2de3364e92cd7f43a7e37a0887ce5da9be2  docs/reversing/D2S.md
7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac  runtime/include/d2r/d2s_itemdb.h
7bf23d3f8d619b12659dc70d62bfa832df508a4929b154ff6de17ddf9264a728  runtime/src/d2s_itemdb.c
cfb501ba00ee16db40db84baa4be27f4e2f7d3a9ec9efd6d4cb100ebaab87315  runtime/src/d2s_itemdb_test.c
7ac0be1c1bad7fa54528a1cc14bceb0f61a2f2128f9b2850d36a9fdc13bb8944  docs/reversing/D2S_ITEMDB.md
8549243ad8d87ac665c11d3dca00d3ea47cd0750b2693c53a986fcb1eb440fa9  docs/fleet/status/w20-save-strict.md
5709f1858a038befdd3f11c2899d513ce20880e62e53f282c63a96a984a87117  docs/fleet/outbox/w20-save-strict.md
7c5131a14fc49930f7e004c6246d86d2b38e8e48f272548ca686e58ea166f741  docs/fleet/status/w17-save-db.md
da6a64dd03b4a6296d86cd5220446081d93ed0050dea7b19d96b88a28116abf5  docs/fleet/outbox/w17-save-db.md
8fb64ec323b47025d936143e0c68cfe8c4b3d3472143be17de0a1153f21f49e5  docs/fleet/status/w20-table-compat.md
7e959136600d33d7b72d3c260f7fa8d724c790910b7bcaea660d611061d36cc6  docs/fleet/outbox/w20-table-compat.md
275a9c2c6ac5638fdce0c8b48d03d3d2ca2ac29677a58b9a2715771de639ec38  docs/fleet/status/w20-save-integration-check.md
8ea86f6aac693ac1f3e4559682287749b476704bc881242836668aaaa5c58aef  docs/fleet/outbox/w20-save-integration-check.md
818cef44e3b0ea50bc11f0a742fddef82cef5fbd293b2e07388e740653361480  tests/astra_wave20/save_itemdb_verify.py
6f133676ee5fb1000b95fcb1b6f5bbaa613a80c05e1527af1a74f303243b3271  docs/fleet/SAVE_ITEMDB_VERIFICATION.md
```

Not quiescent / not for this order: `docs/fleet/PACKAGES.json` (stale;
owner pending), every older d2s-core claim (w12-saves, asset-finisher),
and any file under `build/` or `priv/` (ignored).

## 11. Unresolved objections

1. **Baseline contract split**: `D2S_ITEMDB.md` still prints "113" as the
   observed baseline and `SAVE_ITEMDB_VERIFICATION.md` pins 113; the live
   core prints 199 (w20-save-strict's published count). The pinned PASS is
   hash-scoped and honest, but root rerunning the doc blocks verbatim will
   see one intentional FAIL. Doc text updates belong to w17-save-db /
   w20-table-compat / w20-save-integration-check owners — proposed, not
   edited by me.
2. **Manifest stale**: no w20 save packages in `PACKAGES.json`; the d2s
   core rows still carry pre-strict hashes; `D2S_ITEMDB.md`'s recorded
   hash is w17's. Regeneration and overlap resolution belong to
   w20-manifest-roster / root.
3. **No version-matched complete table**: w20-table-compat's blocking
   objection stands — the local patch MPQ armor/weapons payloads are
   malformed (ERR_SCHEMA 11), the passing 659-item libd2 set has
   unverified version provenance, and the d2data candidates lack
   ItemTypes. No save-import completeness claim is supportable until
   provenance work (w21-table-provenance lane) resolves it.
4. **No strict-mode caller**: nothing in the app/boot exercises
   `d2r_d2s_parse_ex` or supplies a db at parse time; policy is opt-in and
   unproven outside authored tests. w17's strict-coverage objection
   (unknown codes fall back without the new flag) is addressed at the API
   level only.
5. **Boot scope unchanged**: the save chain stops at the 335-byte initial
   save (checksum `4952c5a0`, version 96, class 4, level 1); D2.LNG is
   fixed (flag 2 → handle `50000001`, LNG failure message absent), and the
   w19-era first missing branch `00464e42→00464e58` (input_state_2) was
   recovered by w20-world-state2 — the first observed blocker has since
   advanced to `00464dd7→00464de9` (input_state_1). World entry remains
   BLOCKED: final framebuffer 0 bytes, no world frame, no Apple launch, no
   multiplayer proof anywhere in the fleet. Nothing here changes that.

## 12. Limits of this review

Read-only; one compiler, three small lanes; no clang/sanitizer repeat, no
aggregate make, no boot, no real user saves, no manifest regeneration, no
runtime edits, no git writes. Evidence for both compiler/sanitizer lanes
on the moved tree is cited from the w20 owners' published runs rather than
re-executed. Hash equality proves byte presence and identity with owners'
recorded bytes — never acceptance, which stays with root.
