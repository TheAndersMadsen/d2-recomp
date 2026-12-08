# W54 review of terminal W51 TBL precedence candidate

Verdict: **ACCEPT the exact candidate identified below.** No blocking defect
found. This accepts the explicit synchronous native table-set API, not caller
adoption, language loading, HDC table-set attachment, or game localization
activation. Reviewed independently on 2026-10-08 after reading docs/FLEET.md
and docs/fleet/README.md. Production and test sources remained read-only.

## Exact candidate and scope

SHA-256 before and after the focused executions was identical:

| File | SHA-256 |
| --- | --- |
| runtime/src/user32_text_adapters.c | 1d88d5350a39b10f6d18ef0cf3ec86d6b2480e52ebf68701b81763366acca788 |
| runtime/include/d2r/user32_text_adapters.h | 48efede027867bdf040c39b1350554a0eb4c693321190a1bbc7f1c4a748ec6c0 |
| tests/astra_wave51/tbl_precedence_test.py | 6af1a2363a872db03d31b4d35257cdb9743443db3200255f4f635af8d0aa6230 |
| docs/fleet/W51_TBL_PRECEDENCE.md | 6630628f5e522fa2ff67acf1788a5535c8b330e6d628a583d86a96bd7185d171 |

The private evidence directory is
`build/w54-tbl-precedence-review/run-6ie8as6_`.
`manifest.json` records the frozen dependency closure, fixture hashes, exact
compiler/run arguments, exit codes, and outputs. `review-results.json` records
additional independent checks; `review.c` is their authored harness.
`build/w54-tbl-precedence-review/{before,after}.json` pins the four candidate
files. The complete frozen source closure was also checked again after the
additional executions: no drift.

## Findings

- `key_value` searches patch, expansion, then base and immediately returns
  on lookup success. Rendering and length validation happen afterward, so an
  empty hit succeeds without drawing and an oversized hit returns TOO_LONG;
  neither selects a lower value. This holds at the expansion tier as well.
- Any leading `#` searches only base and delegates parsing to the unchanged
  reader. Strict decimal syntax, leading zeros, out-of-range/overflow misses,
  and the absence of patch/expansion numeric fallback remain intact. Empty
  keys, case sensitivity, signed-byte names and embedded-NUL values continue
  through the existing lookup/widening contracts. There is no raw-key fallback.
- NULL set/key and total misses return ERR_KEY. Lookup occurs before context
  validation: a hit with NULL context returns ARG, while a miss returns KEY.
  A resolved value with missing surface/scratch returns ARG; missing font/sheet
  returns NO_FONT. Extent failures preserve outputs and draw metrics are
  cleared before lookup. Length failure leaves pixels untouched. Raster work
  delegates to unchanged functions; no new raster-error fallback is added.
- Legacy wrappers construct a temporary base-only set from `ctx->strings`.
  A NULL legacy context still yields ERR_KEY. The new pair ignores
  `ctx->strings`. Existing context fields are byte-identical to HEAD, and
  existing public signatures remain intact. No attached-context, guest-memory,
  registration, or non-key text implementation changes occur in the diff.
- The local set contains borrowed pointers only. The implementation neither
  retains nor frees handles/buffers and adds no allocation or ownership
  transfer. The documented opened, immutable table-handle precondition matters:
  arbitrary corrupt/unopened handles are not a new supported input contract.
  Each non-success reader result is skipped during named search; all misses
  collapse to ERR_KEY, consistent with first-success semantics and the old
  single-table error mapping. Valid immutable opened tables bound value length
  to 65534, so the existing int32 conversion is safe.

The W51 driver verifies explicit expected values, extents, glyph cells, pixels
and padding for 144 queries across all eight presence masks under both
compilers. Its generated NULL-key check also has an empty set due to the
preceding iteration; that is a small coverage limitation, not a production
bug. The independent harness checks a NULL key against three populated tables,
context/error ordering, all-byte zeroed draw metrics, legacy/base-only parity,
new APIs ignoring ctx->strings, and empty/oversized expansion hits with a valid
short base value. These passed. No blocker regression was necessary.

## Executed verification

`nice -n 10 python3 build/w54-tbl-precedence-review/review.py` (exit 0):

```text
gcc ASan+UBSan: PASS (144 queries; 8 table-presence combinations)
clang ASan+UBSan: PASS (144 queries; 8 table-presence combinations)
ARTIFACTS: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w54-tbl-precedence-review/run-6ie8as6_
FROZEN: source closure; drift none
gcc: W54 independent: populated NULL key, context/error order, legacy/base-only parity, expansion empty/oversize PASS
PASS 18 queries; exact extents, glyph frames, pixels, misses; absent-table/NULL-key
clang: W54 independent: populated NULL key, context/error order, legacy/base-only parity, expansion empty/oversize PASS
PASS 18 queries; exact extents, glyph frames, pixels, misses; absent-table/NULL-key
W54 BEFORE/AFTER: exact candidate and complete frozen source closure unchanged
W54 ARTIFACTS: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w54-tbl-precedence-review/run-6ie8as6_
```

The private runner executes W51's driver with only its output lane redirected
in memory into the owned ignored directory; the tracked driver is unchanged.
It then adds authored checks to the generated private harness and recompiles
against the same frozen sources. Both compilers use C11, -Wall -Wextra -Werror,
ASan/UBSan and halt-on-error, with bounded subprocess timeouts, serially.

`python3 build/w54-tbl-precedence-review/scope_check.py` (exit 0):

```text
DIFF SCOPE: context fields byte-identical to HEAD; adapter changes confined to key consumer block
```

`python3 tools/repo_guard.py tree` (exit 0):

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Root's supplied W50 real consumer rerun (53 queries/eight tables including
35 real queries/six tables) is supporting prior evidence, not an execution
claimed by this reviewer. This review's fixtures are authored; it does not
establish real multilingual table-set integration. No boots, aggregate builds,
git writes, schedules, nested agents, or production/test edits were performed.
Aggregate build health remains outside this explicitly bounded review.

## Handoff

No required source changes. Optional test-owner improvement: restore a populated
set before the W51 NULL-key check and retain the added context/error cases in a
future test change. Caller adoption is a separate owner's task with its own
buffer-lifetime and integration evidence. Acceptance makes no game localization
activation claim.
