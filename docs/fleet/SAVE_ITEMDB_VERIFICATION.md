# Save itemdb frozen verification runner (w20-save-integration-check)

`tests/astra_wave20/save_itemdb_verify.py` packages the exact verified
verification shellblock from [D2S_ITEMDB.md](../reversing/D2S_ITEMDB.md) as a
reproducible private driver for the completed w17 itemdb module
(`runtime/src/d2s_itemdb.c`) and its composition with `runtime/src/d2s.c`.
It freezes the current sources into a unique per-run directory BEFORE
building, so concurrent fleet agents editing the save modules cannot change
what a run tests. Python stdlib only; writes nothing outside its run
directory; no runtime/, Makefile or user-save changes; authored fixtures
only; no boot/gameplay/device claim.

## Usage (one compiler per run, nice 10)

```sh
python3 tests/astra_wave20/save_itemdb_verify.py               # gcc lane
python3 tests/astra_wave20/save_itemdb_verify.py --cc clang    # clang lane
```

Each invocation creates a fresh unique `build/w20-save-integration-check/run-<stamp>-<pid>/`,
copies the six frozen inputs into it, records `inputs.sha256` +
`inputs.json` (frozen and live-at-freeze hashes), then builds and runs four
lanes with the D2S_ITEMDB.md commands, recording every expanded command,
transcript and binary SHA256 in `verify.log` / `results.json`.

## Published contract (revised 2026-10-07 after stable policy publication)

| lane | sources | expected |
|---|---|---|
| unit | d2s_itemdb.c + d2s_itemdb_test.c | `d2s_itemdb_test: 119 checks, 0 failures` |
| integration | + `-DD2R_D2S_ITEMDB_INTEGRATION` + d2s.c | `139 checks, 0 failures` |
| sanitize | integration + `-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined`, `ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1` | `139 checks, 0 failures` |
| baseline | d2s.c + d2s_test.c (standalone, no address_space.o) | `d2s_test: 199 checks, 0 failures` |

Baseline revision history: the original w17 publication (D2S_ITEMDB.md)
pinned 113 inherited checks. w20-save-strict then promoted the additive
`d2r_d2s_parse_ex` / `D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS` policy API and
declared it stable with **199 = 113 inherited + 86 policy** checks, both
compilers plain + sanitized (evidence `build/w20-save-strict/run-j6npocl0/`;
their outbox entry "stable policy API available"). The baseline lane now
asserts the published 199 and exercises the policy API through its stable
suite — no policy code is duplicated here. The itemdb lanes are unchanged
(w20-table-compat, outbox "preserve existing counts": 119 standalone /
139 integration).

Any other count or a nonzero exit fails the run (exit 1). Frozen inputs are
re-hashed after the run: any change is "FROZEN SOURCE DRIFT" and fails the
run. The live `runtime/` tree is re-hashed too; a change there is reported
as "live tree drift" — the frozen evidence stands, but the hashes no longer
describe the shared tree.

## Verified evidence (2026-10-07, this worktree)

Revision 2 (current, both compiler lanes green on the stable published tree;
`d2s_itemdb.h` 7c6e5a76… and `d2s_itemdb.c` 7bf23d3f… match the w17
promotion hashes byte for byte):

```text
gcc   run: build/w20-save-integration-check/run-20261007T200811-364891
clang run: build/w20-save-integration-check/run-20261007T200815-365077
```

Actual output, each lane, both compilers (full transcripts in each
run's `verify.log`):

```text
d2s_itemdb_test: 119 checks, 0 failures
d2s_itemdb_test: 139 checks, 0 failures
d2s_itemdb_test: 139 checks, 0 failures
d2s_test: 199 checks, 0 failures
Frozen source drift: 0
VERIFY: PASS (unit 119 / integration 139 / sanitize 139 / baseline 199, 0 failures)
```

Frozen inputs pinned by the green revision-2 runs (`inputs.sha256`):

```text
d194ab8a0a6f9260429a120b7ea92d80c691d208577bdc473703ed308f26ebf2  include/d2r/d2s.h
7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac  include/d2r/d2s_itemdb.h
4f58604dfbb8542de539e3c38f3eeba8ea3b8c504878efdb9fc9d08aa5f71894  src/d2s.c
7bf23d3f8d619b12659dc70d62bfa832df508a4929b154ff6de17ddf9264a728  src/d2s_itemdb.c
cfb501ba00ee16db40db84baa4be27f4e2f7d3a9ec9efd6d4cb100ebaab87315  src/d2s_itemdb_test.c
c0aa349fadcf25c6a6f5a2fdc16f8b8abbd016ccbbdc09e268be539aa7249717  src/d2s_test.c
```

Revision 1 (historical, w17 contract 119/139/139/113, before the policy
API landed; hashes preserved in the run dirs):

```text
gcc   run: build/w20-save-integration-check/run-20261007T200022-351258
clang run: build/w20-save-integration-check/run-20261007T200027-351538
```

There the frozen `d2s.h` was c4386bf0…, `d2s.c` 67a2a35e…, `d2s_test.c`
da2fa599…; itemdb files identical to revision 2.

## Negative checks (the assertions bite)

Executed ad hoc against throwaway dirs under the same ignored build root:

```text
# non-unique --out refused (exit 3)
REFUSING: .../negative-stack-352985 already exists (unique per-run dirs only)

# tampered frozen file flagged
FROZEN SOURCE DRIFT (run dir changed during verification):
  src/d2s.c ... (all six listed)
drift detector reported tamper: True

# stackable trait suppressed in frozen d2s_itemdb.c -> count contract fails
d2s_itemdb_test: 129 checks, 5 failures
COUNT FAIL (integration): got d2s_itemdb_test 129 checks, 5 failures; want d2s_itemdb_test 139 checks, 0
```

## Live-tree drift event, resolved by re-pin (recorded 2026-10-07)

Minutes after the revision-1 green freeze, `d2s.h`, `d2s.c` and
`d2s_test.c` changed in the shared tree (w20-save-strict publishing the
additive policy API plus its own new tests). Evidence trail, all under
`build/w20-save-integration-check/`:

- Live hashes after the change: `d2s.h` d194ab8a…, `d2s.c` 4f58604d…,
  `d2s_test.c` c0aa349f…; the three itemdb files unchanged.
- `make runtime-module-d2s BUILD_DIR=build/w20-save-integration-check/make-check-gcc`
  printed `d2s_test: 199 checks, 0 failures` — the first drift sighting;
  the hash comparison above confirmed peer edits (the generic Makefile rule
  also links `address_space.c`, but the count change comes from the peer's
  new tests).
- Re-running the runner on the moved tree while still pinned to the w17
  contract (`run-20261007T200406-357123`): unit/integration/sanitize still
  119/139/139 with 0 failures — the itemdb module is unaffected — and
  baseline honestly failed the pinned contract:

```text
d2s_test: 199 checks, 0 failures
COUNT FAIL (baseline): got d2s_test 199 checks, 0 failures; want d2s_test 113 checks, 0
VERIFY: FAILED
```

That failure was correct behaviour, not a regression: the runner packages a
published contract and must not silently absorb peer changes. Once
w20-save-strict published the stable counts (199 = 113 + 86 policy) in its
outbox, the baseline expectation was deliberately re-pinned and both
compiler lanes re-verified green (revision 2 above). A PASS therefore means
"the tree whose hashes are in `inputs.json` satisfies the currently
published contract". Any future peer change that moves a count will again
fail loudly until the owning agent publishes and the runner is re-pinned.

Policy decision per task brief: the additive `d2r_d2s_parse_ex` API is now
exercised through its stable published suite (86 policy checks inside the
baseline lane). The runner itself calls no policy API directly; w20-save-strict
owns that coverage and stated the frozen itemdb verification need not
duplicate it.

## Makefile registration status (routed to w18-build)

- The standalone unit lane (119) is already auto-registered by the generic
  rule; proven with a private BUILD_DIR:
  `nice -n 10 make runtime-module-d2s_itemdb BUILD_DIR=build/w20-save-integration-check/make-check-gcc CC=gcc`
  → `d2s_itemdb_test: 119 checks, 0 failures` / `PASS runtime/d2s_itemdb`.
- The integration and sanitize lanes cannot be expressed by the generic rule
  (extra macro + d2s.c); registration request with the exact recipe is in
  `docs/fleet/outbox/w20-save-integration-check.md`.

## Limits

No complete real Armor/Weapons/Misc/ItemTypes set, no real user save, no
boot, no gameplay, multiplayer, Apple or device claim. The 335-byte initial
save remains outside this contract (w19-world-target owns boot/recovery).
Evidence directories are gitignored and pinned by the hashes above.

Provenance note (wave 22): the five-table bundle is now provenance-bound to
the exact local 1.14b target (`D2S_114B_TABLE_MANIFEST.md`), but that is a
metadata result only — runtime enforcement of the manifest is not
implemented, and every lane in this contract still compiles authored
fixtures only. No retail-authenticity or real-save acceptance claim is made
here; real-table validation against the current policy belongs to its own
lane.
