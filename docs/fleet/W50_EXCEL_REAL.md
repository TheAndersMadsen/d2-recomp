# W50 real Excel pair: monmode registration → monseq

STATUS: Done for the bounded research deliverable. The complete real `monmode`
registration pass (16 records) and complete real `monseq` compiler output (1,010
records) match the original 1.14d parser/compiler/linkers. `monseq` additionally
matches the retained 1.14b reference binary, all 6,064 bytes. No production change,
loader activation, 36-table equivalence, gameplay or device acceptance is claimed.

## Pair selection and actual ownership

Read W47_EXCEL_LINKERS and W46_LINKER_SEMANTICS. W47's three primitive golden
matches and six authored shared records did not prove a real dependency. Applied
`/srv/state/agents/codex/skills/ghidra-analysis/SKILL.md`; reused existing schema
exports and the sealed W46 oracle before bounded read-only Ghidra queries. The
existing `/Game.exe-af0ea9` project reported analysis and both indexes complete.
No imports, headless processes, analysis edits or whole-image exports were used.

Recovered boundaries (preferred 1.14d VAs, never host pointers):

- `0x00619300` starts initialization with `0x00612750`. With compile/write flag
  `0x0096C8B4` nonzero, preparation creates the packed-code linker at slot
  `0x0096BC5C`, using constructor `0x006BD040`, and compiles `monmode` with
  **one `code` type-10 descriptor, offset/auxiliary zero, stride 4**. Its record
  data is stored separately at `0x0096BC58`.
- The 52-byte/18-column schema named `monmode` in `schemas.json` belongs to
  later loader `0x0065AEF0`. It is not this registration pass and does not
  populate the needed code linker. The retained 836-byte `monmode.bin` belongs
  to that full format; comparing it to the 68-byte registration result would
  be invalid. This lane compares the registration result to original execution.
- Initialization subsequently reaches `0x0065A400`, which calls monseq loader
  `0x00659C60`. That loader creates its own string linker at `0x0096C7AC` and
  compiles at `0x00659D24` with stride 6. The five nonterminal descriptors are
  `sequence` type 17 at offset 0, slot `0x0096C7AC`; `mode` type 13 at offset 2,
  slot `0x0096BC5C`; and `frame`, `dir`, `event` type 4 at offsets 3, 4, 5.
  These facts are checked against the retained schema by the reproducer.
- `0x006122F0` owns parsed input and zero-initializes compile output, but does
  not create or destroy those shared linker objects between table calls.
  Descriptor linkage is a slot address with a further object-pointer
  indirection. Retaining an output bin does not retain its linker.
- Preparation cleanup `0x00612EA0` destroys the mode linker with
  `0x006BD0B0` inside the compile/write flag branch. Monseq cleanup
  `0x00659DE0` independently frees its record data and string linker when its
  record pointer is nonzero, and also frees its derived sequence index.
  The monseq loader builds that index after compilation; the index is outside
  this byte comparison. Full cleanup ordering and repeated initialization
  were not executed by this probe.

Slot xrefs independently locate the preparation write at `0x00612B2D`, monseq's
mode descriptor at `0x00659CAE`, and mode cleanup read at `0x006130B1`.
The monseq slot is written at `0x00659D15` and read for cleanup at `0x00659DEF`.
The compiler needs no new type for this pair. Integration needs a caller-owned
collection whose lifetime spans preparation and dependent table compilation;
freeing/resetting it between calls is observably wrong. This host API retains
all slots in one collection, whereas the original owns the two objects in
separate loader cleanup domains.

## Reproducer and evidence

`tests/astra_wave50/excel_real_pair_test.py` uses Python stdlib for orchestration
and ctypes, one serial nice-10 GCC invocation, and the already installed private
Unicorn environment for original x86 execution. It copies and hashes 31 inputs
before execution, validates every entry in the inherited 18-file W46 manifest,
and checks live input drift afterward. All generated bins, copied assets,
exports and comparison results remain under ignored `build/w50-excel-real/`.
No expected output bytes or game rows are embedded in the tracked test.

Final run: `build/w50-excel-real/run-cqiyc_13/`. It retains `inputs.json`,
`commands.json`, `drift.json`, `oracle.json`, `comparison.json`, both native and
original outputs and frozen inputs. Source closure is the existing, read-only
`runtime/src/excel_compile.c` and `runtime/include/d2r/excel_compile.h`.
HEAD observed `e8efe4616f5ef7f64f4f063b7c79f688257ef1bf`; ancestry check for
`a6d5c22` exited 0. Their SHA256 identities are respectively
`beb357d47e913607f267534ced1db37a7efbbde15dbb2ff43511acf480a3b324` and
`8c17f67db6f410886c1982614fbf94d2605ac5790b40d968b60323a9eba9e8e2`.

Inputs are retained `build/glm2-txt-census/run-001/extract/` monmode/monseq TXT,
`build/glm2-txt-bin/run-001/bins/monseq.bin`, the W45 schema exports, W46 frozen
PE/probe and new bounded ownership exports. This is retained 1.14b corpus data
with the 1.14d original oracle, not fresh extraction or a 1.14d reference-bin
claim. Original PE SHA256 remains
`631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`.

Original raw TXT parsing, header mapping, numeric conversion, string insertion,
code registration/lookup and compiler dispatch execute original instructions.
The two actual slot VAs point to distinct authored objects for the entire pair.
The packed object has capacity 64 (16 entries used); the string object starts
zeroed and ends with 60 unique registrations. Substitutions are the inherited
security-cookie return, mapped 44-byte node allocator, duplicate-node free,
and a mapped 16-byte parser-object allocation. No linking or comparison
routine is replaced. Original constructors, numeric growth, file I/O, cache
writing, and loader teardown are not executed.

Each original call has a 5,000,000-instruction ceiling and must reach the return
sentinel. Monmode parser/compiler execute 2,975/7,249 instructions; monseq
286,794/1,379,090. Parser stack movement is 12 bytes and compiler movement
24 bytes in each case. The larger ceiling is explicit because full real monseq
exceeds the inherited authored probe's 200,000-instruction bound.

Native compilation uses `d2r_excel_compile_source_order` and the actual public
linker callbacks with one collection across both complete raw files. Full
records including header and reserved bytes compare, not selected fields.
A second native monseq compilation with a fresh collection differs in exactly
1,010 mode bytes, each becoming the valid missing-ID value 255. This confirms
that the real pair exercises cross-table state rather than merely parallel
independent compilation.

## Verification

```sh
python3 tests/astra_wave50/excel_real_pair_test.py
python3 tools/repo_guard.py tree
git diff --check -- docs/fleet/W50_EXCEL_REAL.md tests/astra_wave50/excel_real_pair_test.py docs/fleet/status/w50-excel-real.md docs/fleet/outbox/w50-excel-real.md
```

Actual final reproducer output (exit 0):

```text
ORACLE: original parser/compiler/linkers; retained real slots; bounded calls returned
EXACT: monmode original oracle rows=16 bytes=68 differing_bytes=0
EXACT: monseq original oracle rows=1010 bytes=6064 differing_bytes=0
SLOTS: 0x0096BC5C=16 0x0096C7AC=60; native/original counts equal
EXACT: monseq retained reference bytes=6064 differing_bytes=0
NEGATIVE: fresh collection loses monmode IDs in 1010 mode fields
FROZEN: 31 inputs; input drift: 0
EVIDENCE: build/w50-excel-real/run-cqiyc_13
```

Guard output: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Whitespace check exited 0 (owned new files are untracked; a separate explicit
trailing-whitespace check also covers them). No aggregate build or guest boot.

PROPOSALS: Root can adopt this exact dependency at a future loader boundary;
retain the mode slot through every consumer, keep sequence registration in its
own slot, discard scratch state on failure, and release only after dependent
work is finished. Read-only search of runtime/platform/tools C sources finds
no production consumer of `d2r_excel_compile_source_order` yet. Do not reset at
individual table boundaries or substitute the 52-byte monmode schema for
preparation. The original driver can perform a compile/write pass and a
separate text-load compile depending on both mode flags; this probe executes
one compile per table and does not establish repeated-pass identity policy.

NEXT: Implement a narrowly scoped host loader session with explicit shared-slot
ownership and mode-flag behavior, reusing this pair for acceptance before
extending to formula/custom-writer tables. No missing compiler type blocks
this pair; production session ownership remains unimplemented.
