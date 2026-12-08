# W50 TBL consumer boundary

Status: scoped verification complete. No production repair was necessary in
an owned file. The fixed reader reaches the existing native text consumer:
`d2r_user32_text_extent_key` and `d2r_user32_text_out_key` call
`user32_text_adapters.c:key_value`, which calls `d2r_tbl_lookup`.
The same path then widens unsigned bytes and uses font records, DC6 frame
references and the raster surface. This is native API integration evidence,
not a boot, language-loader, original-engine translation, device or gameplay
acceptance claim.

Read `docs/FLEET.md`, `docs/fleet/README.md`, `docs/fleet/FLEET_WAVE50.md`,
`W48_TBL_LOOKUP.md` and `W47_TBL_HASH.md`. The abbreviated brief paths
`fleet/README.md` and root `FLEET_WAVE50.md` resolve under `docs/fleet/`.
No new reverse engineering was performed; W47 supplies existing grounding.

## Actual ownership boundary

`font_tbl.c/h` handles the separate Woo! font format and accepts codepoints,
not named language keys. Repository caller inspection found the string-table
consumer in `runtime/src/user32_text_adapters.c`, with public contracts in
`runtime/include/d2r/user32_text_adapters.h`. Neither is owned by this lane.
The context has exactly one optional `strings` handle. A missing name or
missing table returns `D2R_USER32_TEXT_ERR_KEY`, as its contract requires.
Extent outputs remain unchanged and draw pixels remain untouched. It does
not render the key as fallback text.

Thus no patch/expansion/base precedence is expressible in this consumer API.
W47 established that ordering in the original wrapper, but implementing it
in the glyph reader would introduce the wrong abstraction. The original
wrapper's allocated diagnostic fallback was not executed in W47; it is not
an established replacement for the native consumer's documented error.
No speculative translation framework or duplicate production resolver was
added. `tbl.c/h`, all font production files, and the existing font unit test
remain unchanged. The reader's `#N` behavior is preserved through both
actual consumer entry points.

## Authored and frozen real pipeline

New entry point: `tests/astra_wave50/tbl_consumer_test.py` (Python stdlib).
It freezes production C, runtime headers, the W45 fixture/reference helper
and its import-time hash dependencies, and itself into a unique private
run directory. All source identities are checked after execution. It
compiles one GCC or Clang job at a time at nice 10 with C11,
`-Wall -Wextra -Werror`, ASan and UBSan, and links real production dependencies.
No test doubles implement the resolver, glyph lookup, decoder or renderer.

The generated authored font covers 256 byte codepoints with nonidentity
`frame = 255 - code` and varying advances. Its paired authored DC6 sheet has
one independently expected opaque pixel per frame. Both key-based APIs
are exercised for every query; exact advance, height, cells, misses, pixels,
background and pitch padding are checked against explicit expected values.
Embedded NUL values use their explicit length, including the NUL glyph.
The byte-widening test is not a Unicode conversion claim.

The 18 authored queries cover the aq/ba ELF collision, duplicate first
match, signed-byte name and values, case-sensitive miss, missing name,
empty value, embedded NUL, oversized value rejection, strict malformed and
overflowing `#` forms, leading zeroes, literal-# record access, and zero
probe budget with live record access. NULL key and absent table are also
checked in every harness invocation. Expectations are authored directly,
not obtained by rendering the same value through another C path.

`--real` reuses only the six W45 files under
`build/w45-tbl_verify/run-20261008-090916-337425/real/`. Their SHA-256 values
are pinned by the frozen W45 helper and checked before and after execution.
There is no extraction. Three named records (first/middle/last), `#0` and
an independently confirmed absent key are selected per file. The English
patch file additionally covers all five stored-hash exceptions (382, 660,
661, 959, 1005). Total: 35 real queries, of which 23 resolve named hits in the reader.
At the consumer boundary, 21 queries render successfully, eight resolve
1,027-byte values and return the documented `ERR_TOO_LONG` (the 1,024-byte
cap rejects rather than truncates), and six absent names return `ERR_KEY`.
The eight length rejections are first-name and #0 queries in each of the
first four frozen files. Their extent outputs and pixels remain unchanged;
these are not counted as successful renders. The expansion and patch
samples, including all five patch exceptions, render successfully.
Expected values come from the existing independent Python probe model,
including first-match semantics, then pass through exactly the same C
consumer API and authored font/DC6 fixtures as the authored cases.
This checks real language-table bytes with authored glyph assets, not real
font selection, MPQ loading, original language conversion or displayed UI.

Assets, query bytes and generated sources remain private under this lane's
build directory. A missing requested corpus exits 3, never a green skip.
The manifest retains exact compiler/run argv, fixture/input hashes and
per-invocation output. An initial failed link in `run-jopdox0t` exposed the
full adapter dependency requirements under sanitizers; the final closure
adds real address_space, cpu and user32shim sources without stubbing them.

## Verification (actual output)

`nice -n 10 python3 tests/astra_wave50/tbl_consumer_test.py --real`
(exit 0):

```text
gcc ASan+UBSan: PASS (53 queries; 8 tables)
clang ASan+UBSan: PASS (53 queries; 8 tables)
ARTIFACTS: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w50-tbl-consumer/run-cnhr5wso
FROZEN: source closure and requested real-table hashes; drift none
REAL COVERAGE: 35 bounded queries / 6 frozen tables
```

`nice -n 10 python3 tests/astra_wave50/tbl_consumer_test.py` (exit 0):

```text
gcc ASan+UBSan: PASS (18 queries; 2 tables)
clang ASan+UBSan: PASS (18 queries; 2 tables)
ARTIFACTS: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w50-tbl-consumer/run-286cd70h
FROZEN: source closure and requested real-table hashes; drift none
REAL COVERAGE: NOT REQUESTED
```

`D2R_TBL_CONSUMER_FORCE_CORPUS_ABSENT=1 nice -n 10 python3 tests/astra_wave50/tbl_consumer_test.py --real`
(expected and actual exit 3):

```text
REAL COVERAGE: UNAVAILABLE; missing frozen corpus
ARTIFACTS: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w50-tbl-consumer/run-utbb25ex
```

`python3 tools/repo_guard.py tree` (exit 0):

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No aggregate builds, boot, extraction, installation, nested agents,
schedules or git writes. Inherited shared-worktree edits were preserved.

## Proposal and next step

If multi-table language consumption is wanted, assign
`runtime/src/user32_text_adapters.c` and its public header to a new lane.
Add an explicit opt-in table-set capability grounded in W47's
patch > expansion > base ordering, with a compatibility decision preserving
existing single-table `#N` addressing and missing-key errors. Then extend
this same consumer pipeline test with distinct overlapping values and
fallback-only names. Do not claim current single-table tests prove that
ordering, or claim original-engine diagnostic fallback is implemented.
