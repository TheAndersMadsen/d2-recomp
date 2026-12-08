# W46 PL2 variant policy

FILES: `runtime/src/d2pal.c`, `runtime/include/d2r/d2pal.h`,
`runtime/src/d2pal_test.c`, this report. Own status/outbox only otherwise.
No inherited diff existed in the three implementation files at inspection;
other lanes' changes were preserved. No git writes, aggregate, game boot,
extraction, installs, or other lane builds were performed.

## Contract and compatibility

W45_ASSET_REMAINING reproduced modern-minus-one (443,174 bytes) selecting
classic shifts at 439,844 rather than the authored modern offset 439,847.
The default parser and file wrapper now accept only exact classic 442,916
or modern 443,175 byte lengths. Intermediate sizes and trailing bytes return
new appended error `D2R_PAL_ERR_SIZE`. Inputs below both layouts return
`D2R_PAL_ERR_TRUNCATED`. Existing numeric error values remain unchanged.

New `d2r_pl2_parse_variant` accepts AUTO, CLASSIC, or MODERN. Explicit modes
require the selected layout's exact length: shorter returns TRUNCATED,
longer returns SIZE, without fallback. Invalid mode returns ARG. A non-NULL
output is cleared before validation. No struct layout change was needed.
The file wrapper retains AUTO; callers with provenance can read bytes using
`d2r_pal_read_file` and call the explicit parser before freeing them.

Compatibility tradeoff: formerly accepted trailing data is now rejected,
including modern files larger than 443,175 and classic files between the two
sizes. There is no permissive mode. Exact lengths preserve the available real
controls. This does **not** authenticate the variant: headerless modern data
truncated to exactly 442,916 is indistinguishable by length from classic data,
and AUTO accepts that length. The regression explicitly records this limit;
MODERN rejects it. Similarly, a padded classic blob at modern length cannot
be identified by size alone. Known provenance should select an explicit mode.
No byte-content heuristic or unrelated decoder changes were introduced.

## Evidence

Tracked authored regression generates RGB markers and all LUT bytes from
independent count-derived tail offsets. Checks cover both canonical layouts,
all 258 intermediate sizes, modern-minus-one, exact-classic-length modern
truncation under explicit MODERN, mismatched explicit modes, oversize input,
invalid mode, NULL data, cleared parse outputs, accessor counts, and file
wrapper failure cleanup. Existing base palette/group checks remain.

Final frozen run: `build/w46-pl2_variant/20261008-085603-b66c1606/`.
`manifest.json` records HEAD, all copied header/source/runner/state hashes,
original and frozen corpus input identities, sequential compiler commands,
and executable/probe/report hashes. `report.json` retains GCC/Clang test
output, per-file offsets and independent Python FNV-1a hashes for every text
LUT, plus source/input drift. Files remain private under ignored build/.

Corpus is exactly the 17 PL2 records in the historical sweep state, with
original SHA-256 identities asserted before copying: one classic and sixteen
modern files. All 220 complete text tables match independent Python slices;
classic index 12 and both layouts' out-of-range indices return NULL. This is
an accessor/layout check, not an independent original-engine or pixel oracle.

VERIFY (from repository root):

```sh
nice -n 10 python3 build/w46-pl2_variant/verify.py
python3 tools/repo_guard.py tree
```

Actual output:

```text
RUN build/w46-pl2_variant/20261008-085603-b66c1606
gcc: runtime d2pal: PASS
clang: runtime d2pal: PASS
Corpus: 17 exact files; 1 classic + 16 modern; 220/220 text LUT hashes match
Modern-minus-one file wrapper: ERR_SIZE
DRIFT 0 0
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Both compilers used C11 `-O2 -Wall -Wextra -Werror`, sequentially at nice 10.
The retained private runner creates a unique frozen run on every invocation,
uses frozen classic input and private test scratch, limits each subprocess to
60 seconds, and fails if any selected source/input drifts. The tracked
regression is auto-discovered by the existing runtime test rule; the private
corpus runner is not a new installed suite.

STATUS: scoped implementation and evidence ready for root review/commit.
No overall project completion, rendering fidelity, or aggregate success claim.

PROPOSALS: w45-build_audit should include these three source/header files in
its next frozen aggregate. Callers with independently known PL2 provenance
can adopt the explicit variant API; no out-of-scope caller was modified.

NEXT: root reviews the strict trailing-data compatibility change and commits;
sole aggregate owner checks integration in its authorized build.
