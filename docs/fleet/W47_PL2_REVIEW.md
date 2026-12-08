# W47 independent PL2 review

STATUS: done; no blocking defect found in W46 strict-size/explicit-variant
change. Production files remained read-only. No new C regression was added:
the existing authored regression already covers the requested size-policy
failure modes, so a second matrix would duplicate coverage.

## Reviewed behavior

`runtime/src/d2pal.c:112` clears a non-NULL parse output before validating
data/variant/length. NULL output/data and invalid variants return ARG.
AUTO/default accept exactly 442916 or 443175; below 442916 returns TRUNCATED,
all other lengths return SIZE. CLASSIC and MODERN use their own exact length:
shorter returns TRUNCATED, longer SIZE, with no alternate-layout fallback.
All pointer assignments occur after validation. The classic final text LUT
ends exactly at EOF; index 12 is rejected by the accessor's remaining-length
check. Modern index 12 remains valid.

The file wrapper (`d2pal.c:159`) uses AUTO, clears outputs before file I/O,
and frees its allocation on parse failure without publishing borrowed
pointers. Its invalid-argument early return does not clear outputs; the
header's universal failure-clearing promise belongs to parse_variant, not
the file wrapper. This is existing behavior, not a W46 regression. Successful
file reads transfer buffer ownership to the caller, unchanged.

Trailing bytes previously accepted are now intentionally rejected. The error
enum appends SIZE=4, preserving OK/ARG/IO/TRUNCATED=0/1/2/3. Existing symbols,
struct fields/layout, DAT trailing-byte policy and caller ownership remain
unchanged. This establishes source/contract compatibility by inspection,
not a full application link or boot claim.

**Length is not authentication.** Modern data truncated to exactly 442916
is accepted by AUTO as classic, selecting shifts three bytes earlier.
Explicit MODERN rejects it. Conversely, classic data padded to 443175 can
pass AUTO/MODERN's size test; explicit CLASSIC rejects that length. Even an
explicit variant only enforces the declared layout's size, not content
provenance. No heuristic, rendering correctness, or independent engine
oracle is implied by these checks.

## Callers

Repository symbol search found these callers besides the parser's own test:

- `runtime/src/unitcomp_test.c:661`: installs blend pointers only on OK;
  otherwise reports the error and draws opaque. Normal-path buffer lifetime
  extends through drawing. Noncanonical sizes now take this existing fallback.
- `tests/glm_wave2/town_palette_check_test.c:813`: reports failure and skips
  the PL2 tier. Its success assertion at line 818 requires modern ACT1 size;
  this existing fixture constraint is not generic classic-file support.
- `tests/glm_wave2/d2gfx_real_test.c:669`: requires exact modern ACT1 size
  before parsing. Canonical fixture behavior is unchanged.
- `tests/glm_wave2/asset_census_harness.c:301`: propagates any non-OK result
  into census failure and includes errstr; no exhaustive old-enum assumption.
- Embedded C in `tests/glm_wave2/palette_real_test.py:215,260,325,356`:
  accepts either canonical variant, branches on success and handles ownership.
  Its negative mode truncates to 442915 (line 307), so its TRUNCATED
  expectation remains correct under the stricter AUTO policy.

No caller currently supplies independent provenance through parse_variant.
No caller changes are required to retain its canonical fixture behavior.

## Exact verification

Command, from repository root:

```sh
python3 build/w47-pl2-review/verify.py
```

Actual output:

```text
gcc: runtime d2pal: PASS; real corpus intentionally skipped
clang: runtime d2pal: PASS; real corpus intentionally skipped
clang-san: runtime d2pal: PASS; real corpus intentionally skipped
DRIFT 0
RUN build/w47-pl2-review/review-bc6frsc0
```

The private runner freezes source/header/test and reviewed caller inputs,
uses one nice-10 compiler at a time, and compiles C11 with
`-Wall -Wextra -Werror`. GCC/Clang use `-O2`; the third build uses Clang
`-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`. Full exact
commands, SHA-256s, exit statuses and stdout are in that run's manifest;
individual logs are adjacent. Test scratch and executables are private.
The run deliberately skips the real-classic tier and performs no corpus
sweep. Root's reported 17-file/220-LUT PASS is prior evidence, not rerun or
claimed as this review's result. No aggregate or repo-wide gate was run.

Final independent reviewed-input drift check: `Reviewed input hashes: 11`,
`DRIFT 0`. The Python embedded-C caller was additionally frozen after the
compiler checks for review provenance; it was not executed.

Production SHA-256 at verification:

```text
e774ce4d5b3ac29a71cbfcbba11dc18ab9f6e8d658f110431c7b5d87e7086fb6  runtime/src/d2pal.c
27b17944e1b7ac5f21f6103174a5ebcb20e772637d3db9967bbd738be1e74a77  runtime/include/d2r/d2pal.h
e3b2f6be3a8228a7d91c03f4411110c9ee192b20247cd01a8c675628fb0581b1  runtime/src/d2pal_test.c
```

FILES: this report, own status/outbox, private verification runner/evidence.
PROPOSALS: no blocking production change. When a future loader has trusted
variant provenance, use explicit selection rather than AUTO; do not infer
provenance merely from the same length being checked.
NEXT: root can integrate the W46 parser/header/test change with its documented
strict trailing-data compatibility change and length-ambiguity limitation.
