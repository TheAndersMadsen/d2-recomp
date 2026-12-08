# W46 Excel linker semantics — original 1.14d routines

2026-10-08; lane `w46-linker_semantics`. Production read-only. These focused experiments recover string and four-byte-code linker behavior that W45's recorder did not execute. They are not whole-table equivalence, a game boot, or project-completion evidence.

## Evidence and boundaries

Read `docs/FLEET.md`, `docs/fleet/README.md`, the W45 roster, `D2COMMON_SCHEMA.md`, `W45_EXCEL_SEMANTICS.md`, and the compiler owner's outbox/API. Reused W45's frozen PE, loader, and existing `pass3.json`/`pass4.json` exports first. Applied the installed `ghidra-analysis` skill. The existing `/Game.exe-af0ea9` project reported analysis, code indexing, and string indexing complete. Only focused read-only decompilation/disassembly followed; no import, whole-binary export, or analysis edits.

Private evidence: `build/w46-linker_semantics/run-1791442414908450899/`. Original 1.14d PE SHA256: `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`. Manifest SHA256: `89f9d1d22ee3574565b5689a7b768bf72802eaca67acf6afaef87d4ebe257134`. Eighteen files are sealed, including probe/verifier, PE, prior exports, focused Ghidra results, and observations. Four reused source inputs are separately drift-checked. Derived bytes stay under ignored `build/`.

The installed Unicorn executes original x86 routines at preferred addresses, with authored strings, descriptors, objects, and records. Each top-level invocation has a 200,000-instruction ceiling and must reach its return sentinel. No linker, string-copy, normalization, comparison, tree insertion, numeric search/insertion, compiler dispatch, or mapper is replaced. Substitutions: security-cookie check returns; node allocation supplies distinct mapped 44-byte blocks; duplicate-node free returns without recycling. The real memset initializes nodes. Numeric probes supply an empty object with capacity 64 and a mapped entry array, so reallocation is deliberately outside coverage. String objects start as authored zeroed 16-byte objects. Compiler probes start from internal NUL-separated parsed rows, not raw TXT. Parser filtering remains W45 evidence.

No builds, installations, game boots, aggregate tests, git writes, or production edits were performed. One serial `nice -n 10` Python probe/verification process was used. All inherited changes were preserved.

## Exact entry ABI and object facts

Addresses and types below are 1.14d facts. Ghidra's inferred `void` returns and two-argument lookup prototypes are incomplete; instruction returns and executed stack deltas establish the following. Return value is EAX; stack arguments are listed from entry ESP+4 upward.

| Entry | Inputs | Return / cleanup |
|---|---|---|
| `0x006BD5A0` string deduplicating registration | ECX=object, EDX=NUL-terminated text | Existing/new ID; plain RET (fastcall, no stack arguments) |
| `0x006BD500` string unconditional registration | stack: object, text | Pre-increment count; RET 8 |
| `0x006BD3C0` string lookup | stack: object, text, flag | First matching ID or `0xFFFFFFFF`; RET 12 |
| `0x006BD230` packed-code registration | stack: object, u32 code | Newly assigned ID; RET 8 |
| `0x006BD130` packed-code lookup | stack: object, u32 code, flag | Matching ID or `0xFFFFFFFF`; RET 12 |
| `0x006BD780` compiler | stack: parsed object, descriptors, destination, record count, stride | No meaningful return asserted; RET 20 |

Lookup flag values 0 and 1 produce identical results in all direct cases. Focused instructions show no flag read in these lookup routines; the stack slot is nevertheless required and callee-popped. It is not a case-sensitivity selector. The compiler passes flag 1; deduplicating registration calls string lookup with flag 0.

String object: `+0` count, `+8` registration-mode guard (must be zero for both registration paths), `+12` tree root. A node is 44 bytes: `+0..31` normalized NUL-terminated key, `+32` ID, `+36/+40` left/right children. Numeric object: `+0` count, `+4` capacity, `+8` sorted-entry array, `+12` registration-mode guard; each array entry is key then ID, two u32s. These are different layouts. Compiler descriptor `+16` contains a linker-slot address; its contents are the object pointer, not the object itself.

## String linker: duplicate, case, empty, miss

Normalization copies at most 31 bytes and appends NUL, then applies the original byte mapping table. Observed ASCII spelling is lowercase (`Alpha` is stored as `alpha`). Registration and lookup both normalize. Leading/trailing spaces remain significant. Non-ASCII normalization is not characterized here; do not substitute a locale-dependent Unicode transform based on the ASCII evidence.

For types 17/18, `0x006BD5A0` checks lookup first. An existing normalized key returns its original ID, allocates nothing, and does not advance count. New keys receive current count, then count advances. IDs therefore enumerate unique normalized keys, not necessarily rows.

For type 16, `0x006BD500` allocates for every registration, assigns current count, and attempts insertion. A duplicate's new node is discarded by the tree insertion routine. Count still advances and the routine returns the old count. Lookup keeps the first node's ID. Consequently duplicate rows consume ID positions even though their later nodes are absent from the tree. The compiler writes the source text for type 16 and ignores this numeric return.

Direct authored sequence and observed returns:

| Input, in order | Deduplicating return | Unconditional return |
|---|---:|---:|
| `Alpha` | 0 | 0 |
| `alpha` | 0 | 1 |
| `ALPHA` | 0 | 2 |
| empty | 1 | 3 |
| empty | 1 | 4 |
| `Beta` | 2 | 5 |
| `beta` | 2 | 6 |
| ` Alpha` | 3 | 7 |
| `Alpha ` | 4 | 8 |
| 31 `a` characters followed by `X` | 5 | 9 |
| 31 `a` characters followed by `Y` | 5 | 10 |

Final counts are 6 and 11 respectively. Mixed-case lookup finds the first Alpha entry. Empty lookup before registration returns `0xFFFFFFFF`; after this sequence it returns 1 or 3. Empty text is a real key, not a forced miss or zero. Lookup of 31 `a` characters followed by `Z` finds ID 5 or 9. Unknown `missing` returns `0xFFFFFFFF` for both flag values. A null text pointer was not tested and must not be equated with an empty string.

## Packed-code linker: a different collision policy

The packed-code linker operates on unsigned little-endian u32 keys without ASCII case folding. On collision, registration increments the u32 key and searches again until it finds an unused key. It inserts the adjusted key with the next ID. Lookup does not apply this collision adjustment. This is neither string deduplication nor simple duplicate-row rejection.

Direct registrations `abc `, `abc `, `Abc `, four spaces, four spaces, `bbc ` return IDs 0 through 5. Sorted stored keys/IDs are:

| Packed key | ID |
|---|---:|
| `0x20202020` (four spaces) | 3 |
| `0x20202021` (`!` then three spaces) | 4 |
| `0x20636241` (`Abc `) | 2 |
| `0x20636261` (`abc `) | 0 |
| `0x20636262` (`bbc `) | 1 |
| `0x20636263` (`cbc `) | 5 |

Thus `bbc ` resolves to ID 1, created by the second `abc ` registration. The later literal `bbc ` registration receives ID 5 under adjusted key `cbc `. `ABC ` misses; `Abc ` resolves to 2. Lookup misses return `0xFFFFFFFF`, independent of tested flag 0/1. Wraparound and capacity growth are not exercised.

Compiler types 10/12/14 pad short codes to four spaces and register the packed value. Their output fields hold the original padded code's low 4/1/2 bytes respectively, **not** the assigned ID or collision-adjusted key. Compiler types 11/13/15 write lookup return low 4/1/2 bytes. These claims were tested with all nine registration/reference type combinations, including duplicates, case mismatch, present-empty cells, misses, and sentinel padding.

## Compiler ordering and output defaults

Nine string compiler combinations (registration 16/17/18, reference 19/20/21) use schema order `id, ref` but source headers `ref, id`. Authored rows `(ref,id)` are `(Beta,Alpha)`, `(ALPHA,alpha)`, `(empty,empty)`, `(missing,Beta)`, `(alpha,ALPHA)`.

All registrations complete before reference resolution. Types 17/18 produce IDs `[0,0,1,2,0]`, final count 3, and reference results `[2,0,1,0xFFFFFFFF,0]`. Type 16 preserves source text, final count 5, and reference results `[3,0,2,0xFFFFFFFF,0]`. Types 19/20/21 write return low 4/2/1 bytes, so misses become all ones at the destination width; padding stays untouched. Types 17/18 write IDs as 2/4 bytes.

A separate two-registration-column experiment establishes order within the initial pass: source headers `b,a`, descriptors `a,b`, rows `(Bee,Aye)` and `(Dee,Cee)` assign `Bee=0`, `Aye=1`, `Dee=2`, `Cee=3`. Registration is row-major, then source-header order among mapped columns. It is not descriptor order, and not a complete column-at-a-time traversal.

Keep missing headers distinct from present-empty cells. W45's original-compiler evidence establishes absent registration types 10/12/14/16/17/18 write typed zero defaults and do not take a present-column registration path; absent references 11/13/15/19/20/21 write typed all-ones defaults. This lane demonstrates that present-empty string/code fields can register and resolve valid IDs, which makes an unconditional empty-to-miss policy incorrect. No new absent-header probe is claimed here.

## Compiler-owner proposals

Production API/source were read only. Preserve opaque slot identity, and implement distinct host policies selected by descriptor type:

- Types 17/18: normalize/truncate names, deduplicate and return the first ID; type 16: advance row registration count even for duplicate keys while retaining the first lookup ID.
- Types 10/12/14: unsigned packed-code collision increment, keeping the original padded field bytes separate from assigned ID and adjusted stored key. Avoid using one case-insensitive map for both linker families.
- References: return `UINT32_MAX` on a valid lookup miss; this is a field value, not necessarily a host callback failure. Preserve truncation to the field width and distinguish empty text from absent headers.
- Match row-major/source-header registration order before all lookups when multiple registration fields share an object. Keep linker state across tables that share a slot; cross-table loader lifetime itself was not exercised here.

The current compiler supports only a subset of these types; extend unsupported types deliberately rather than treating this report as proof they are implemented. This lane supplies behavior evidence, not a production patch.

## Verification

```sh
nice -n 10 build/venv/bin/python build/w46-linker_semantics/run-1791442414908450899/verify.py build/w46-linker_semantics/run-1791442414908450899
python3 tools/repo_guard.py tree
```

Observed final output:

```text
FROZEN: 18 hashes verified
INPUT DRIFT: none
PASS: 58 direct string calls; duplicate/case/empty/space/truncation/miss and stack cleanup
PASS: 20 direct code calls; collision increment, case-sensitive keys, empty code and miss
PASS: 18 original-compiler cases / 90 full sentinel records; forward references and return widths
PASS: two registration columns use row-major source-header order
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Verifier independently asserts expected IDs, counts, widths, full sentinel records, collision keys, and stack deltas, then compares reruns with sealed observations. During verifier development an uppercase-storage expectation failed; node inspection established lowercase storage, and the expectation was corrected before sealing the final manifest. No engine behavior was substituted to make that check pass.

Status: scoped behavior recovery supplied; broader Excel equivalence remains partial. Highest-value next work is compiler-owner adoption with authored regressions, followed by actual shared-slot multi-table order/lifetime and non-ASCII normalization. Allocation failure, reallocation, numeric wraparound, invalid pointers, formula/custom callbacks, and 1.14b behavior remain outside this evidence.
