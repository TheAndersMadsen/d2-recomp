# BOOT_TARGETS.md — residual code pointers and non-jump thunks (1.14b)

Status: historical static census (wave 4, `boot-targets`), helper and
wording repaired in round 2, 2026-10-07. Facts only: addresses, classes,
names and sizes. No instruction bytes or generated code appear here.
Machine-readable twin: `metadata/boot/unresolved_targets.toml`, rendered by
`tools/recomp/recover_boot_targets.py facts` from the historical private
reports. All VAs are 1.14b `PC/Game.exe`. The input was one historical
seeded canonical generation (13,226 non-thunk functions, 3,582,720 ops). The
Ghidra build that produced it is UNKNOWN: a run-log installation path is a
label, not an attestation. Every generated report, instruction map,
post-script and export lives under ignored `build/`.

BOOT.md §0 calls the 72 residual relocated pointers left by
`boot_trace.py codeptrs --code` "CRT asm labels (SEH scope-table filters,
memcpy tails)". It also reports one unrecovered non-jump thunk at
0x00690BFD. This document replaces that description with a per-target
classification. It also describes a recovery workflow for the thunk. That
workflow has never been promoted.

## 1. Result of the census

| class | n | callable entry? | owners in static boot slice | needs a body |
|---|---|---|---|---|
| `inline_switch_table` | 64 | no: data in `.text` | 0 | no |
| `seh4_scope_entry` | 5 | only via exception dispatch | 4 | no (policy) |
| `unowned_code_region` | 3 | code no Ghidra function owns | none found | no static evidence |
| non-jump thunk 0x00690BFD | 1 | yes, direct `call` target | `crt_entry`, `crt_static_init` | **yes** |

These counts cover only one finite census. It took the relocated pointers
that `codeptrs --code` reported outside every function, in one historical
generation, against the declared static boot slice. Within that census, no
residual target needs a callable body, and 0x00690BFD is the only
startup-referenced gap found. The census does not show that no other
startup callback is missing. Computed control flow was not examined (§7).
Stage membership comes from the static call graph and is not execution
evidence.

## 2. Inline switch tables (64)

* **63 targets** are the base address of an MSVC dword jump table placed after
  its function (int3-padded, 16-aligned). They are referenced by the
  function's own indexed indirect jump (`jmp dword [index*4 + table]`).
  The relocation shows that the operand is an address. It does not make
  that address a code entry.
  * For every table, the first dword is the start of an instruction exported
    in the referencing function (`first_case_in_owner = true`).
  * Every referencing BRANCHIND has a resolved target list in the export
    (`branchind_targets` ≥ 1 for all 63).
* **1 target** (0x0054C250) is a byte index table read by a `movzx` byte
  load in FUN_0054C210. That function then uses a jump table at
  0x0054C248, which is outside the `--code` scan because it is not
  16-aligned.
* None of the 64 owners is in the static boot slice.

The classifier records the first-case and resolved-target evidence but does
not require it before labelling a table. The two bullets above are
observations about these 63 tables, not classifier preconditions.

## 3. SEH4 scope-table entries (5)

These slots are the FilterFunc (+4) or HandlerFunc (+8) field of what the
helper's heuristic recognises as an SEH4 scope record. The owner pushes the
table base, and EnclosingLevel values are plausible. This is a bounded
heuristic, not a proven exception-table ABI. Such entries run only when
`__except_handler4` dispatches a guest exception. Under BOOT.md §1, guest
`__except` dispatch logs and traps, so none of them needs a dispatchable
body for the normal startup path.

| target | field | table | owner | stage | guarded operation (static reading, not observed) |
|---|---|---|---|---|---|
| 0x006854B3 | handler (record 1) | 0x007022C0 | 0x00685312 `___tmainCRTStartup` | crt_entry | whole-program `__except` |
| 0x00688E86 | filter | 0x00702468 | 0x00688E63 `__ArrayUnwind` | crt_static_init | per-element destructor call [I: CRT name, not read] |
| 0x0068C9CB | filter | 0x00702678 | 0x0068C945 `___crtInitCritSecAndSpinCount` | crt_entry | dynamic `InitializeCriticalSectionAndSpinCount` call |
| 0x0069B690 | filter | 0x00702BA8 | 0x0069B673 (called by `__get_sse2_info`) | crt_static_init | OS SSE-support probe |
| 0x0069D7BC | filter | 0x00702BE8 | 0x0069D78F `___set_fpsr_sse2` | — | not examined (owner outside the slice) |

If the runtime ever implements guest SEH, these five become required entry
points.

## 4. Unowned code regions (3)

The relocated slot sits inside instructions that no exported function owns.
In each case it reads as a switch dispatch in code that Ghidra never made
into a function. The region is bounded by the surrounding exported
instructions and narrowed to start after the last int3 padding run. It was
searched for external references of two kinds only: relocated dwords
anywhere in the image, and rel8/rel32 `call`/`jmp`/`jcc` in exported
instructions.

| target (table) | slot | region | external references found |
|---|---|---|---|
| 0x0052CCE0 | 0x0052CBF7 | 0x0052CBA0–0x0052CE20 (another int3-padded start at 0x0052CAC0 precedes it) | none |
| 0x00678CC0 | 0x00678C21 | 0x00678C10–0x00678D10 (0x00678AB5–0x00678C10 holds FUN_00678560's own tables) | one relocated dword from further unowned code (0x00678E0C) |
| 0x006A1810 | 0x006A0880 | 0x006A031E–0x006A2F10 (11,250 bytes after `___get_qualified_locale`) | none |

`boot_trace.py index` reported zero direct calls into unexported code.
These regions are therefore either unreferenced or reached by flow this
search does not cover. They are not in the static boot slice. Recovering
them would need seeds at proven region entries, never at the table
addresses.

If startup code ever did reach such a region, the classifier would mark the
record `needs_body = true`. The request builder then lists it under
`blocked` with a reason, and does not seed it or drop it (§6).

## 5. Non-jump thunk 0x00690BFD

Facts (Ghidra metadata and listing, PE):

* Metadata: `thunk_FUN_00690c21`, `is_thunk = true`, size 18
  (0x00690BFD–0x00690C0E). The first 16 bytes set ECX and EAX from CRT
  small-block-heap globals 0x009832F0/0x009832F4. The last 2 bytes are a
  short jump to 0x00690C21.
* 0x00690C21 `FUN_00690c21` (size 25) is an exported loop. It reads ECX/EAX
  without setting them, and it returns a region header or 0. The pair
  resembles VS2005 `__sbh_find_block` split at its loop head [I: shape
  match, not a symbol].
* Direct callers: `_realloc` 0x006863E5 (2 sites), `_free` 0x00686800,
  `__msize` 0x00690A6F, all in the static boot slice (`crt_entry`,
  `crt_static_init`).

**Not a jump alias.** The 16-byte prefix defines ECX and EAX. Treating
0x00690BFD as a jump to 0x00690C21 would run the loop on stale registers.
The metadata name is not evidence of equivalence.

**Heap-mode gate (conditional).** A static reading shows each call site
guarded by a compare of `[0x0098330C]` with 3 (`__active_heap ==
__V6_HEAP`). `__heap_init` (0x0068E58E) sets that value from
`___heap_select` (0x0068E533). Read statically, that routine picks the
system heap when the reported platform is NT and the major version is
above 4. Winshim's `GetVersionExA` currently reports NT 5.1 build 2600. If
the CRT follows that reading, the guarded calls are reachable but not taken
under today's profile. No runtime observation confirms which heap path the
CRT takes, that every guarded call is bypassed, or that some pre-NT5
profile would route `free`/`realloc`/`_msize` through this routine.

**Recovery shape.** Re-create the thunk as an ordinary function with
Ghidra's existing 18-byte body, so the exporter emits it. Per the
historical run its P-code ends in a `BRANCH` to the exported entry
0x00690C21. LIFTER.md §2 lowers such a branch as a tail call on the shared
CPU state.

## 6. Private recovery workflow (helper round 2)

The workflow is helper-driven and private. It never promotes. All outputs
must resolve under `build/` or `priv/`. `facts` may also write under
`metadata/boot/`.

```sh
R=tools/recomp/recover_boot_targets.py; W=build/<private>/repro
M0=build/ghidra/game114b_meta.json; P0=build/ghidra/game114b_pcode.jsonl
EXE=priv/game/1.14b/PC/Game.exe
python3 tools/recomp/boot_trace.py index $M0 $P0 --exe $EXE -o $W/index.json
python3 tools/recomp/boot_trace.py codeptrs --code $M0 $EXE -o $W/remaining.json
python3 $R instrs $P0 -o $W/instrs.json             # exit 1 on owner conflicts
python3 $R classify --meta $M0 --exe $EXE --index $W/index.json \
    --instrs $W/instrs.json --remaining $W/remaining.json -o $W/report.json
python3 $R thunks --meta $M0 --exe $EXE --index $W/index.json -o $W/thunks.json
python3 $R facts --report $W/report.json --thunks $W/thunks.json \
    -o metadata/boot/unresolved_targets.toml
python3 $R seeds --report $W/report.json --thunks $W/thunks.json \
    --meta $M0 --exe $EXE -o $W/request.json        # exit 2: pending/blocked
G=build/<private>/genN                              # fresh directory
python3 $R postscript --request $W/request.json --meta $M0 --exe $EXE \
    --base-seeds build/boot/missing_functions.json -o $G/recover_and_export.py
MAXMEM=16G tools/ghidra/run_headless.sh $EXE \
    $G/recover_and_export.py $G/meta.json $G/pcode.jsonl $G/summary.txt
python3 $R validate --base-meta $M0 --base-pcode $P0 --meta $G/meta.json \
    --pcode $G/pcode.jsonl --request $W/request.json --exe $EXE
```

**Request (`d2r-boot-recovery/2`).** The keys are exactly `seeds`
(target → relocation evidence slots), `unthunk`, `interior_entries_pending`
and `blocked` (`{target, class, reason}`). Addresses are 0x hex strings.
Integers are rejected. Addresses are canonicalised to `0x%08x`, and each
may appear only once across all lists. Every `needs_body` record becomes
one of the following, never nothing:

* an unexported target with evidence becomes a seed;
* a label inside a body is listed as pending;
* any other class, or a record without evidence, is blocked with a reason.

When given `--meta/--exe`, seeds must be file-backed and executable, must
not be an existing entry, and every evidence slot must be a HIGHLOW
relocation holding the seed. Unthunk entries must be executable metadata
thunks. Version-1 requests are rejected. Re-rendered from the historical
reports, the request is `unthunk = [0x00690bfd]` with no seeds, no pending
entries and nothing blocked.

**Post-script.** `postscript` refuses an existing output, a request with
pending or blocked work, an empty request, and seeds without `--meta/--exe`.
It embeds the canonical request and its SHA-256, plus the base seed file's
path and SHA-256. The script then works in three phases:

1. **Preflight, no mutation.** Exactly three arguments; private, distinct,
   fresh outputs (including `recovery_seeds.json` and `seed_failed.json`);
   tracked exporters present; embedded request and base seed digests
   unchanged. In the program, unthunk targets must be thunks, seeds must
   not be functions, each evidence slot must hold its seed, and all
   candidates must be executable.
2. **One transaction.** Un-thunk, write `recovery_seeds.json` (exclusive
   create), then run the tracked `seed_functions.py` steps unchanged:
   `inputs`, `validate_candidates`, `seed_program`, `analyzeChanges`. Assert
   that each unthunk entry is a non-thunk with an unchanged body range and
   that each seed is a non-thunk function. On any failure the transaction
   ends uncommitted and the seed file is removed.
3. **Export.** `export_generation` (staged and linked by the tracked code)
   runs only after the assertions pass. The assertions are repeated
   afterwards. Only then is `d2r-recover: [OK]` printed.

**Validate gate.** `--base-pcode` is required. Metadata and JSONL are parsed
strictly: exact keys and types, no duplicate functions or bodies (never
last-wins), consistent `function_count`, `op_count`, `seq`, pc/next order,
known raw P-code mnemonics, well-formed varnodes, `calls` and one
jump-table record per BRANCHIND. Body name and size must agree with the
metadata. Conservation is exact:

* every metadata header field is unchanged;
* every base function record is unchanged;
* every base body record is byte-for-byte unchanged (canonical-JSON digest);
* exported bodies match the non-thunk metadata set.

Only these deltas are approved:

* requested seeds appear as new non-thunk functions with bodies;
* requested unthunk entries turn non-thunk with unchanged size (name,
  calling convention and parameter count may change) and gain bodies.

A requested body must start at its entry. Each ram
BRANCH/CBRANCH/CALL in it must land on its own instruction or on a function
entry. Any PCODEFAIL fails the gate, and so does pending or blocked work.
Malformed inputs exit 1 with a diagnostic.

**Bounds of round 2.** The gate and the post-script were exercised only
against authored fixtures. The tests run the rendered script with fake
Ghidra objects through the real tracked `seed_functions.py` and exporters.
No Ghidra process ran, and no real generation was produced or validated
under the round-2 gate. Several real-Ghidra behaviours are unverified:

* the transaction rollback;
* `Memory.getInt`;
* nested transactions under the headless runner;
* whether re-analysis leaves strings or existing bodies exactly unchanged
  (any drift fails closed).

Passing `validate` is necessary for any promotion decision, not sufficient.
Promotion belongs to root.

## 7. Historical run (gen1) — not promoted

The round-1 helper produced a private generation in
`build/claude-wave4/boot_targets/gen1/`. The figures below are the maker's
reports. They were not re-established independently, and gen1 was never
validated under the round-2 gate. Its round-1 `validate` was the weak
consistency check that round 2 replaces.

* Seeding reported 2,440 functions created and 67 failures out of 2,507
  candidates. Metadata listed 13,353 functions. The only reported metadata
  difference was 0x00690BFD changing from thunk to non-thunk
  (`FUN_00690bfd`, 18 bytes).
* The summary reports 13,227 non-thunk functions, 3,582,740 ops and zero
  PCODEFAIL. The maker's per-function hash comparison claimed one new body
  and 0 changed bodies. That claim is not independently established.
* The maker reported `boot_trace.py` index/check/codeptrs runs on gen1
  (1,071 slice functions, 0 errors) and a `pcodelift.py --check` of the new
  body (20/20 ops, warning-free).

Promotion status: gen1 was **never** promoted. Later canonical generations
(gen2, gen3) intentionally keep 0x00690BFD as an excluded thunk. The recent
924-import diagnostic on a historical gen3 archive establishes none of:
this census's identity, equivalence with gen1, or CRT-to-menu execution.

## 8. Limits

* The classification is static and finite. "No external references"
  covers relocated dwords and exported rel8/rel32 branches only. It does not
  cover computed, register-indirect or relative-offset flow, or code
  outside exported bodies. Absence of a computed-flow reference is
  unexamined, not proven.
* `codeptrs --code` filters differently by slot location. Relocated
  operands *in executable sections* are kept only when the target is
  16-aligned and preceded by padding or a return. Relocated pointers *in
  data sections* have no alignment filter. Neither path sees unrelocated or
  computed callbacks. Targets that land inside a function body (112 in this
  generation) are excluded from the 72.
* SEH4 detection requires a relocated `push imm32` of the table base in
  exported code, plus plausible EnclosingLevel values.
* Thunk shape recognition decodes only the trailing `jmp rel8/rel32`. The
  prefix is never claimed to be register- or stack-neutral. A thunk's
  `needs_body` means "not a pure jump and directly called from some
  exported body". It applies whether or not that caller is in the boot
  slice, because the lift is whole-program.
* Loaders: unmapped PE reads return empty bytes, and the classifier treats
  them as absent data. `instrs` now exits 1 when two bodies claim one
  instruction or jump table. That behaviour is untested on a real export.
  Input paths are read-only and unrestricted. Output paths are restricted as
  described in §6.
