# Wave 45 Excel semantics: missing headers are not empty cells

2026-10-08, lane `w45-excel_semantics`, starting HEAD `1e0de941da75b57d03be87720b611b05223a385f`.
Production read-only. Highest-impact uncertainty selected: the absent-header dispatch that the retained decompiler did not recover. The original x86 compiler now has 65 bounded, authored-input experiments covering defaults, callback dispatch, parser filtering, and registration order. This is not a complete compiler specification or a game-boot result.

Evidence and method
-------------------

Read `docs/FLEET.md`, `docs/fleet/README.md`, `D2COMMON_SCHEMA.md`, and retained `pass3.json`, `pass4.json`, `schemas.json` first. Applied the ghidra-analysis skill; no new Ghidra import or headless job was necessary. Existing exports locate compiler `0x006BD780`, mapper `0x006BCE20`, parser `0x006BD640`, and the unresolved absent-column jump at `0x006BDFBE`.

Used the already installed `build/venv` Unicorn 2.1.4 to execute original PE sections at their preferred addresses. Each case gets a fresh emulator, authored descriptors/cells, a sentinel-filled destination, and a 200,000-instruction ceiling. The real mapper, string comparison, parser compaction, compiler dispatch and bit helpers execute. No game boot, builds, installations, production edits, or git writes occurred.

External substitutions are explicit: security-cookie check returns; parser allocation returns a fixed mapped 16-byte object; custom callback probes return `0x12345678` without writing the record; the order experiment substitutes a small registration/lookup recorder. Those substitutions prevent claims about allocator behavior, callback grammar, or real linker algorithms. Tests use well-formed CRLF input. Compiler field probes start from the parser's internal NUL-separated representation, independently of the parser probes.

Private evidence: `build/w45-excel_semantics/run-1791441671385930597/` contains frozen executable, exports, probe, verifier, four result JSON files, input hashes and manifest. Executable SHA256 is `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`; manifest SHA256 is `94bb21cf3f26510505ecbca63eb9ba8576dc4ee50612c5e7ba90bb478bc78109`. Eleven frozen files are hashed. Original inputs showed no drift at verification. Executable and derived exports remain ignored. Only factual findings and authored cases appear here.

Observed absent-header defaults
-------------------------------

Descriptors use destination offset 4 inside a 32-byte record filled with `A5`. An unknown source header `other` ensures a real mapper miss; the destination descriptor is named `x`. There is one row. All unspecified destination bytes remain `A5` in these cases. Type IDs below are decimal.

- Types 1, 4, 5, 6, 12, 16 write one zero byte. Type 5 was tested only with auxiliary 1, not its grouped form.
- Types 3, 14, 17, 22 write two zero bytes.
- Types 2, 8, 9, 10, 18 write four zero bytes.
- Types 13, 21 write one `FF` byte; types 15, 20 write two; types 11, 19 write four.
- Type 26 makes no destination change. This is observable with a nonzero starting record and must not be described as clearing its bit.
- Types 23 and 25 invoke a non-null supplied callback with a null text pointer. The recorder deliberately makes no write; the compiler itself leaves the record untouched. Their eventual defaults depend on the real callback.

Types 7 and 24 were not tested. These are writes into caller-provided storage, not a claim about how the table loader initializes its allocation.

Minimal missing-versus-empty cases
----------------------------------

For each case use one descriptor `x`, destination offset 4, and a 32-byte `A5` record. Missing input means header `other`, cell `ignored`; present-empty means header `x`, empty cell. All inputs end in CRLF when represented as TXT.

1. Type 9: missing writes `00 00 00 00`; present-empty writes `20 20 20 20`; present `7` writes `37 20 20 20`.
2. Type 26, auxiliary bit 0: missing preserves byte `A5`; present-empty changes it to `A4`; present `7` preserves `A5` by setting its already-set bit.
3. Type 22 with recorder callback: missing writes `00 00` and makes no call; present-empty calls with a non-null text pointer and stores low 16 bits of the return, `78 56`. Do not pass null to this callback for missing headers.
4. Types 23 and 25: missing calls with ECX null, EDX equal to record base, stack arguments `[4, 0, 0, 1]`; present-empty and present `7` call with ECX non-null, the same record base and `[4, 0, 0, 0]`. These arguments are offset/selector, auxiliary, row index, and compiler mapping position. The final argument is 1 for this missing case because one source column precedes the appended missing descriptor. Do not generalize it as an original source-column index.
5. Type 1, auxiliary 3: missing and present-empty write only the first NUL byte; following sentinel bytes survive. Present `7` writes `37 00`.

Raw callback records also include incidental registers/stack words for type 22; those are not a proposed type-22 callback ABI. Only the text pointer and observed return truncation are asserted here.

Parser row filtering cases
--------------------------

Authored header is `key\tvalue\r\n`. The original parser removes a complete row when its first cell is exactly case-sensitive `Expansion`. In the primary case, rows `Alpha\t1`, `Expansion\t2`, `Beta\t3` produce two records, Alpha then Beta. A trailing Expansion row is also removed. Seven cases verify:

- Exact `Expansion` in first cell is removed even when its second cell is nonempty.
- First cells `expansion`, `ExpansionX`, and ` Expansion` are retained.
- An empty first and second cell (`\t\r\n`) is retained as a row.
- `Expansion` in the second cell is retained.
- Removing the trailing Expansion row leaves the preceding row and correct count.

This does not establish handling of malformed rows, LF-only input, unterminated last rows, or every whitespace/comment convention. Do not add generalized blank-row filtering based on these experiments.

Registration order case
-----------------------

Authored schema order is `id` type 17 at offset 0, then `ref` type 20 at offset 2. Source header order deliberately reverses them: `ref\tid`. Two rows are `Beta\tAlpha` then `Alpha\tBeta`; stride is 8. Both descriptors reference one linker-slot address, whose contents point to a distinct linker object. The original compiler dereferences the slot and supplies the object to the instrumented functions.

Observed events are `register Alpha`, `register Beta`, `lookup Beta`, `lookup Alpha`. With recorder-assigned IDs 0 and 1, records begin `00 00 01 00` and `01 00 00 00`; four sentinel padding bytes survive in each. This demonstrates registration across all rows before reference resolution, including the forward reference to Beta, even when the reference column appears first. It does not establish duplicate-name policy, case normalization, empty-name policy, lookup miss values, or interactions among different tables/linker objects.

Compiler-owner proposals
------------------------

Implement a distinct absent-descriptor path, preserving typed zero/all-ones defaults and untouched bit fields. Keep absent text distinguishable from empty text in custom-writer dispatch. Do not normalize absent code fields to spaces or suppress all missing callbacks. Preserve parser filtering before linker row numbering, and complete registration across rows before resolving references. Port the authored cases above into the compiler owner's tests; production ownership stays with that lane.

Next highest-value experiment is the real linker implementation's duplicate/empty/case/miss behavior, followed by specific custom callbacks' null-input semantics. The current recorder cannot settle either. Large TXT/BIN equivalence, formula bytecode, and cross-version contents remain unverified.

Verification
------------

```sh
nice -n 10 build/venv/bin/python build/w45-excel_semantics/run-1791441671385930597/verify.py build/w45-excel_semantics/run-1791441671385930597
python3 tools/repo_guard.py tree
```

Observed output:

```text
FROZEN: 11 hashes verified
INPUT DRIFT: none
PASS: 33 field cases + 24 absent-header cases + 7 parser cases + 1 linker-order case = 65
PASS: independent sentinel/default, callback, row-filter and order assertions
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No global build/test aggregate was run; wave-45 build audit owns it. No claims of whole-project completion follow from these focused experiments.
