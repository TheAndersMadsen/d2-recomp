# W46 independent Excel compiler review

FILES: Added `tests/astra_wave46/excel_review_test.c` and this report. Own
coordination files are `status/w46-compiler_review.md` and
`outbox/w46-compiler_review.md`. Production `excel_compile.c/h` stayed read-only;
inherited changes were preserved. No aggregate, installs, game boot, nested
agents, schedules, or git writes. W45 build audit retains aggregate ownership.

STATUS: Scoped review delivered; no confirmed API-contract defect found in the
examined cases. Original-engine equivalence for overlapping descriptors and
multiple registration columns remains unresolved. Passing these tests is not
compiler completion, 36-table coverage, or a gameplay result. The root's prior
three cross-version byte matches and 2,000 malformed cases were read as context,
not rerun or counted as new evidence.

The new tests call the actual `d2r_excel_compile` API linked to a frozen copy of
production, with authored inputs and literal expected bytes. They do not
implement a second compiler. Callback recorders observe the native API's call
sequence; they do not establish the original linker implementation.

Review findings
---------------

1. Bounds: `span` includes the type-1 terminator and converts type-26 bit index
   to byte offset before validating the record span. The schema check uses
   subtraction after checking offset; allocation checks cover cell-pointer
   products and record-count times stride. The exact-end tests put a truncated
   string terminator and bit 31 at their respective field/record boundaries
   across two records. Expected bytes, GCC, and Clang ASan/UBSan agree for those
   inputs. This is limited test evidence, not a proof over arbitrary pointers,
   caller callbacks, allocation failures, or every platform size.

2. Missing headers: all 16 supported type IDs were tested against already
   nonzero record bytes written through the real primitive API. This catches
   default writes wider than their recovered field widths, including type 1
   writing just its NUL, types 17/22 writing two zeros, type 26 retaining its
   byte, and reference defaults writing exactly one/two/four FF bytes.
   W45 already tests present-empty code spaces, bit clearing, and type-22
   callback invocation; this review adds surrounding sentinel checks rather
   than repeating those fixtures. A type-26 missing override returning FF is
   merged by its single-bit mask, preserving neighboring bits.

3. Overlap: production allows it. A schema with `seed` type 3 at offset 0,
   followed by `A` type 17 at offset 0, produces `CD AB` for seed 43981 even
   though the registration callback returns 1234 hex. Registration writes
   happen in pass 0; the primitive wins in pass 1 despite appearing earlier in
   descriptor order. Removing the seed header produces `00 00`, because the
   missing default also runs in pass 1. This follows the documented two-pass
   policy; it is not evidence of an original-engine mismatch. Do not interpret
   “descriptor order” as applying globally across both passes.

4. Linker side effects: with two type-17 descriptors A then B and source
   headers B before A, observed registrations are A(a,row0), B(b,row0),
   A(c,row1), B(d,row1), followed by both lookups. Exact Expansion rows are
   removed before the extra filter; the filter runs before registration; an
   additionally omitted row consumes no registration index. The native API
   therefore uses row-major descriptor order within the registration pass.
   The W45 original-engine probe had only one registration descriptor, so it
   cannot independently validate the two-column ordering.

5. Error behavior: a malformed numeric value in the second selected row is
   detected after both rows registered. The failed call exposes no bin but
   retains two recorder events. A failure on the second registration similarly
   leaves two recorded attempts. This matches the explicit no-rollback
   contract; a caller must discard its scratch linker state after failure.
   After removing an Expansion row, the numeric error reports original data
   row 2, schema column 0, while registration row IDs were 0 and 1. Unsupported
   type 25 is rejected before any registration even with its header absent.

6. Parser restrictions: quotes in an unused column reject the whole TSV;
   header-only `x\n` yields zero records, while `x\n\n` retains one empty
   record; an unterminated final row after CRLF header is accepted. These are
   observations of the declared strict profile, not evidence that the original
   parser accepts/rejects the same inputs. Bare CR, NUL, duplicates, ragged rows,
   and malformed decimal behavior are already explicit restrictions tested in
   W45. No proposal relaxes them based solely on game-format intuition.

VERIFY: Frozen, serial, one compiler at a time with `nice -n 10`:

```sh
python3 build/w46-compiler_review/verify.py
python3 tools/repo_guard.py tree
git diff --check
```

The driver uses C11 `-Wall -Wextra -Werror`; GCC adds `-O2`; Clang adds
`-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`. Exact absolute
compiler/test commands, exit codes, versions, input hashes, and output hashes
are in `build/w46-compiler_review/run-1791442556577121153/manifest.json`.
The driver itself is frozen with the inputs. Both test executions exited 0.
Actual output (the six test lines occurred once under each compiler):

```text
gcc (GCC) 16.1.1 20260430
PASS: 16 missing-type widths with nonzero overlapping sentinels
OBSERVED: register Aa0 Bb0 Ac1 Bd1 before lookups; later-pass primitive/default overwrites registration
PASS: failure discards bin, retains earlier callback effects; source-row error index survives filtering
PASS: exact-end string/bit writes, row isolation, missing-bit override mask
PASS: quote restriction includes ignored columns; trailing newline versus blank row; unterminated row
REVIEW: focused API observations only; original-engine overlap/linker equivalence unresolved
clang version 22.1.8
PASS: 16 missing-type widths with nonzero overlapping sentinels
OBSERVED: register Aa0 Bb0 Ac1 Bd1 before lookups; later-pass primitive/default overwrites registration
PASS: failure discards bin, retains earlier callback effects; source-row error index survives filtering
PASS: exact-end string/bit writes, row isolation, missing-bit override mask
PASS: quote restriction includes ignored columns; trailing newline versus blank row; unterminated row
REVIEW: focused API observations only; original-engine overlap/linker equivalence unresolved
FROZEN: 6 SHA256 inputs; input drift: 0
EVIDENCE: build/w46-compiler_review/run-1791442556577121153
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check` exited 0 without output. Input identities:

- Production C: `f70ce489f531d25d92333f8bc98f2f5698856a67ab2e772310ac34cdadfd7dce`
- Public header: `9116ffa13d1a24af97256f6b1685f8b92fdad380ce68652b07889352c7b64dd7`
- Review test: `9eb8920fc8f92d69ffe6cff0191af691d91fcea8a179437b3d1f22b2edfb19be`
- Evidence manifest: `3fa55d7b1b1de4a7ee6fb42b952c2099745abbf409e3b0b284b38161502ea4c9`

PROPOSALS: Root/build owner can register the new standalone test alongside the
W45 compiler test. The public header could clarify that error rows refer to
original data rows, whereas registration callbacks receive selected output
rows; it could also document row-major descriptor ordering within each pass
and overlapping-field write precedence. Do not change production ordering
without independent engine evidence. The overlap observation is a research
question, not a demonstrated fix request.

NEXT: Linker research should measure two-registration-column ordering with
reversed input headers and overlapping present/missing fields, then real
linker duplicate/empty/case/miss policy. The specific request is in this lane's
outbox. Formula/custom writers and untested table equivalence remain separate
work; this review supplies no evidence for them.
