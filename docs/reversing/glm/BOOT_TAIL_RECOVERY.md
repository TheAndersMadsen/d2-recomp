# Shared-tail recovery gate (1.14b)

The helper is `tools/recomp/recover_shared_tails.py`; its regression suite is
`tests/glm_wave1/boot_tail_test.py`. This is a bounded static recovery gate,
not approval to promote a generation. All exported instructions, generated C,
raw bytes, reports and generation products belong under ignored `build/` or
`priv/`. This document contains factual addresses/counts only.

## Evidence and acceptance boundary

The frozen historical canonical probe stopped after 58 import calls at source
address `0x0068c9c9`, targeting non-entry `0x0068c9fa` inside `0x0068c9e2`.
Gen2 adds these six entries:

| Entry | Original owner |
|---|---|
| 0x006854e7 | 0x006854dd |
| 0x006854ec | 0x006854dd |
| 0x00688eb2 | 0x00688eaf |
| 0x00689d60 | 0x00688cf0 |
| 0x0068c9fa | 0x0068c9e2 |
| 0x0069b6b3 | 0x0069b6ac |

The cleanup size associated with `0x00688eb2` is 16 bytes. Creating these
entries changes instruction ownership, not original instruction addresses.
The shared-state transfer contract is documented in `docs/reversing/LIFTER.md`.
Duplicate ownership is rejected; it is not treated as an equivalent export.

Gen3 additionally seeds `0x0068b20b`, the entire nine-byte gap ending at
`0x0068b214`, with 4-byte argument cleanup. Evidence slot `0x0068b62b` has a
HIGHLOW relocation, contains that target address, and belongs to the base
instruction at `0x0068b625`, owned by `0x0068b59b`.

The independent wave3 review established bounded acceptance of these frozen
exports and historical executables, while blocking the old validator. Its
report is `build/astra-fleet-wave3-20261007/boot_tail_review_round2/report.txt`.
The repair handoff, frozen inputs, commands and hashes are under
`build/astra-fleet-wave4-20261007/shared_tail_gate_repairs_round3/`.
The subsequent control-agreement repair and exact-hash verification are under
`build/astra-fleet-wave5-20261007/shared_tail_control_repairs_round5/`.
The round4 independent review found three generic false acceptances while
retaining bounded acceptance of the actual frozen gen2/gen3 static evidence.
Canonical promotion remains **BLOCKED** until fresh independent review.

Base has 13,226 exported bodies and 3,582,720 ops. Gen2 has 13,232 bodies and
the same op count; gen3 has 13,233 bodies and 3,582,728 ops. Metadata additionally
contains 127 thunk records omitted from the P-code stream. Those records remain
unchanged. Exactly five original containers change, with 17 instructions
reassigned to the six tails. Gen3 adds two instruction starts and eight ops.

This is semantic record conservation, not literal byte identity of JSON or
sequence fields. The moved tails have constant sequence deltas, in the table's
order: -6, -7, -3, -287, -39, -18. Every other existing instruction retains its
sequence values. Input/output varnodes, next addresses and other op fields
must remain identical.

## Repaired gate

Requests use `d2r-shared-tail/2`, with separate `tail_entries` and
`data_pointer_seeds`. Historical `/1` tail-only requests remain readable.
Body maps use `d2r-shared-tail-bodies/3`; old maps must be regenerated from
frozen JSONL, because their op-name signatures are insufficient evidence.

The gate requires both metadata files and the executable. It checks:

- Complete function-record hashes, including all op inputs, outputs, next
  addresses and metadata. Per-instruction hashes normalize sequence offsets
  only; separate checks require canonical op ordering and constant sequence
  rebasing per moved tail, with zero rebasing elsewhere.
- Exact function inventories, unchanged full thunk records and unchanged
  non-container metadata. Container size/op counts conserve their partition;
  call metadata follows the instructions reassigned to each owner.
- Every queued control-flow alternative, stopping each path at known non-thunk
  entries. RETURN cannot hide another branch or a disconnected unsafe block.
  Cross-body interior targets, unowned destinations, PCODEFAIL, cycles and
  unsupported encodings fail. Calls are assumed to return; callees' correctness
  is outside this proof. Each traversal is bounded to 256 instructions.
- Data seeds covering an entire contiguous executable base gap, at most 256
  bytes, with exact size, exclusive ownership, no base instruction/function
  overlap, no thunk status, and sound terminals throughout the body. Every
  evidence slot must be wholly instruction-owned, contain the exact target,
  have a HIGHLOW relocation and match the declared referring owner. Explicit
  `VA:SLOT` and inferred slots obey the same checks.
- Exact re-census equality: base targets minus accepted seeds. Newly introduced
  or unexpectedly missing targets fail. The census covers decoded unprefixed
  rel8/rel32 direct branches from exported instructions, not arbitrary computed
  flow or unexported code.

FF opcode extensions /4 and /5 denote indirect jumps; /3 denotes a far call.
The walker rejects indirect jumps and unsupported far calls, prefixes and
lengths conservatively. This follows the opcode-extension table A-6 in
[Intel SDM Volume 2D](https://www.intel.com/content/dam/www/public/us/en/documents/manuals/64-ia-32-architectures-software-developer-vol-2d-manual.pdf).
No general x86 instruction decoder or total-correctness proof is claimed.

Seed validation additionally inspects every P-code op in every instruction,
including disconnected machine blocks. Supported external controls are a single
RAM-space BRANCH/CBRANCH matching an unprefixed raw direct jump/conditional
branch and its exact destination; a single RAM-space CALL matching a raw rel32
call and destination; CALLIND for a length-checked unprefixed FF /2 near call;
and RETURN for an unprefixed near return. Mixing forms, hiding extra transfers
before or after RETURN, omitting required controls, unknown op names, userops,
indirect jumps, far calls/returns and reserved FF /7 fail conservatively.

As specified by the [Ghidra P-code operation reference](https://ghidra.re/ghidra_docs/languages/html/pcodedescription.html),
constant-space BRANCH/CBRANCH destinations are relative op indices within one
machine instruction, not machine addresses. The gate builds an internal graph
of at most 256 ops, explores both conditional edges and requires every op to be
reachable. Cycles, out-of-range offsets and paths that bypass a required call
or return fail. A branch to the end of the op list is instruction fall-through;
its machine continuation still must close. Internal acyclic diamonds may
merge. Signed offsets and unsigned 64-bit representations are handled without
using varnode size as the displacement width.

This is control-form/destination agreement, not verification of arithmetic,
branch-condition computation, stack manipulation, return-address provenance
or dynamic call-target computation. Those dataflow semantics are conserved
for existing instructions but are not independently proved for new seeds.
The raw-only census/classifier does not carry complete P-code and cannot alone
establish seed acceptance. The validator always supplies complete watched
seed records to the control check. Unsupported forms remain problems requiring
separate analysis, even if a historical generation happened to contain them.

## Frozen verification workflow

Set `R` to a frozen copy of the helper, and use fresh paths under your assigned
ignored directory. Regenerate each body map with `bodies FROZEN_JSONL --watch
SEED_ENTRIES -o PRIVATE_MAP`. Then run:

```sh
python3 -I -B "$R" validate --request "$REQUEST" \
  --base-bodies "$BASE_BODIES" --bodies "$NEW_BODIES" \
  --base-meta "$BASE_META" --meta "$NEW_META" --exe "$FROZEN_EXE"
```

Record hashes of source, dependencies, request, exports, metadata, executable
and regenerated maps before acceptance. Keep live-input drift separate from
frozen verification. A gate pass does not authorize canonical writes.

No new Ghidra generation is necessary to check the frozen gen2/gen3 exports.
Their actual historical Ghidra version, installation identity and complete
headless logs are unknown. Today's configured install does not establish past
identity. Export summary timing is not total generation timing; earlier
approximately 190-second claims lack retained supporting logs.

For a future separately authorized generation, the generated postscript records
actual [application version/install location](https://ghidra.re/ghidra_docs/api/ghidra/framework/Application.html) and hashes of its request, seed map
and exporter scripts in a fresh provenance file. The caller must also retain the
full headless console log, exact launch command, binary/project identity and
input/output hashes. The new capture path is syntax-tested only; it has not been
run against shared Ghidra. Never manufacture historical provenance or overwrite
canonical exports, old generations or a shared project.

## Historical native evidence and unresolved work

Frozen historical executable replay measured 58, 127 and 140 import calls for
canonical, gen2 and gen3 respectively. Gen2's next target was `0x0068b20b`.
Gen3 stopped at unregistered `KERNEL32.dll!InterlockedIncrement`, call site
`0x0068b32e`. These are historical executable results, not a rebuild or a
controlled same-runtime comparison: adapter lanes changed between maker runs,
and preflight bound-import counts changed from 260 to 270. The historical gen2
archive was overwritten in maker scratch; its executable remains distinct.
Builder, code generator and contract sources subsequently drifted, and the old
runner reports do not freeze complete executable build provenance.

Both generations retain these 13 unresolved direct cross-body targets:
`0x00446940`, `0x0047f252`, `0x0048d389`, `0x0048d3b0`, `0x004a9b65`,
`0x0057e1cc`, `0x0058b96e`, `0x0058b9d1`, `0x00624d40`, `0x00698e44`,
`0x006994c0`, `0x0069d7ea`, `0x0069d7fb`.

The separate earlier-gen1 unthunk at `0x00690bfd` is excluded. Combining it
requires a new reviewed result; no trivial-merge claim is made. Later blockers
may involve code recovery as well as shims. There is no WinMain, menu, gameplay,
Apple SDK/device, native macOS/iOS or whole-tree integration proof here.
Independent review of the repaired helper is required before root considers
promotion. No canonical promotion was performed during this repair.
