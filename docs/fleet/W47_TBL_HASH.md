# W47 TBL named lookup — original-engine behavior recovered

Lane `w47-tbl-hash`, 2026-10-08. Production `runtime/src/tbl.c` and
`runtime/include/d2r/tbl.h` remained read only. No boot, CRC research,
compiler, broad export, or shared build was run.

The installed 1.14b and 1.14d engines use a **signed-byte ELF-style hash**,
then linear probing with exact, case-sensitive key comparison. Named lookup
**does not inspect the stored node hash**. A separately authored model now
finds **24,238 / 24,238 named records** in the same six frozen files as W45.
This is research evidence for a production repair, not a claim that the
unchanged production reader now resolves those names.

## Independent grounding and ABI

The installed ghidra-analysis skill was read. The shared Ghidra service
reported analysis, code indexing and string indexing complete for both
programs. Targeted decompilation and instruction inspection identified:

- 1.14b: hash `0x5222A0`, single-table lookup `0x522500`, public name/ID
  wrapper `0x5225D0`.
- 1.14d: hash `0x5249E0`, single-table lookup `0x524C60`, wrapper `0x524D30`.

Original PE SHA-256 identities:

- 1.14b `priv/game/1.14b/PC/Game.exe`:
  `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- 1.14d `priv/game/1.14d/Game.exe`:
  `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`.

The hash takes two stack arguments, NUL-terminated byte-string pointer then
u32 table size, returns the reduced hash in EAX, and removes 8 argument
bytes. The table helper takes the table base in **EDI**, plus three stack
arguments: pointer to a slot-indexed array of converted string pointers,
key pointer, and output-pointer address. It removes 12 argument bytes.
Its meaningful return is **AX**, the matched node's u16 Index or `0xFFFF`.
Do not infer a full-u32 miss value from the decompiler. On success it writes
`converted_strings[matched_slot]` through the output pointer. On a miss the
output pointer's existing value remains unchanged.

The public wrapper takes key pointer and output-pointer address on the
stack and removes 8 bytes. It searches patch first, expansion second when
present, base last; returned IDs add 10000 for patch or 20000 for expansion.
Empty key is special at this layer: low return word zero and a pointer to
the engine's static empty string. The helper itself can find an authored
empty key normally. Inspection also shows the wrapper's missing-name
fallback allocates/caches a diagnostic string; that fallback was not run.
For ABI users, treat the wrapper's meaningful result as the low 16 bits,
especially its empty/fallback branches.

## Hash specification and authored vectors

Start with unsigned 32-bit accumulator zero. Stop at the first zero byte.
Interpret each nonzero input byte as a signed 8-bit value. For each byte,
multiply the accumulator by 16 and add that signed value, with 32-bit
wrapping. Let the high nibble be the result masked with `0xF0000000`.
When nonzero, XOR the accumulator with that nibble shifted right 24 bits,
then retain only the low 28 bits. Finally return the unsigned remainder
modulo the table size. There is no lowercase conversion or other text
normalization. A zero divisor is not a valid engine call.

Authored vector facts below are `input hex: raw accumulator; remainder
modulo 5393`. The raw accumulator was observed by calling the original
hash with divisor `0xFFFFFFFF`, which exceeds every possible final value.

- Empty: `0; 0`.
- `41`: `65; 65`.
- `61`: `97; 97`.
- `416c706861`: `4732641; 2980`.
- `616c706861`: `6829793; 2255`.
- `616263646566676869`: `162245225; 2213`.
- `80`: `268435312; 4130`.
- `ff`: `268435215; 4033`.
- `636166e9`: `431945; 505`.
- `8081ff`: `268396543; 3112`.
- `41007461696c`: `65; 65` (embedded NUL terminates input).

These are authored strings, not strings copied from game assets. The
verifier also covers a 40-byte repeated input and divisors 1, 5, and 1181.
All 60 vectors agree with original x86 in each engine version.

## Probe and record behavior

The node array starts at table base + 21 + 2 * u16 header record count.
Nodes are 17 bytes. Begin at the reduced hash slot and inspect up to the
header's u32 MaxTries at offset 13, advancing one slot with wraparound.

- Only active byte **exactly 1** is eligible. Inactive slots do not stop
  probing. An authored active byte 2 is skipped.
- Compare the stored NUL-terminated key at its absolute file offset with
  the query, byte for byte and case sensitively.
- Node stored-hash offset +3 is ignored, including values larger than the
  table size. Node Index at +1 supplies the returned record number; it
  need not equal a physical slot or authored record position.
- The first matching eligible node in probe order wins. MaxTries zero
  produces a miss; a node at the fourth inspected slot needs budget 4.
- A literal `#5` key is looked up as a name by the original helper. The
  production reader's `#N` shortcut is its own API policy, not this
  original named helper's behavior.
- Matching nodes require a nonzero converted-string pointer. Inspection
  shows a fatal diagnostic for a null pointer; the oracle uses authored
  nonzero sentinel pointers, and does not execute that fatal path or the
  language conversion/loader.

The 30 authored table cases (15 per engine) cover wraparound, budgets 0–5,
an inactive gap, active=2, zero/oversized/arbitrary stored hash, case
mismatch, duplicates, literal `#`, empty and high-byte keys. Eight wrapper
calls cover precedence and empty behavior. Calls execute original PE text
under existing Unicorn 2.1.4, with a one-million-instruction limit per
call. No hash, lookup, comparison, allocator or other callee is stubbed.
Every completed call checks exact stack cleanup and output values.

## Frozen real-data evidence

Reused the six files under
`build/w45-tbl_verify/run-20261008-090916-337425/real/`; each is checked
against W45's manifest SHA-256. No extraction or broad asset sweep.
Named-record counting uses exactly W45's exclusion of empty, `x`, and `X`
keys. Counts are record counts, not unique-key counts.

- d2data English: 5113/5113 found; maximum named probe depth 5159.
- d2data English BETA: 5112/5112; depth 5316.
- d2exp German: 5044/5044; depth 4913.
- d2exp Japanese: 5113/5113; depth 5159.
- d2exp English expansion: 2794/2794; depth 2453.
- 1.14d English patch: 1062/1062; depth 907.

All-name coverage above is the **authored host model**, not 24,238 engine
calls. Separately, 29 selected real-record queries execute in each original
engine: first/middle/last slots, the deepest named chain in each file, and
all five patch stored-hash mismatches. That is 58 original lookups plus
58 original hash calls. Expected results include the pointer-array slot
and first-match Index; duplicate keys can resolve a different record's
Index, and are not asserted to be uniquely addressable by name.

Among the 24,238 named records, only these five patch record indices have
stored values different from the recovered home slot:

- Index 382, slot 340: stored 340, home 1096.
- Index 1005, slot 551: stored 517, home 49.
- Index 661, slot 694: stored 684, home 171.
- Index 660, slot 874: stored 873, home 727.
- Index 959, slot 1063: stored **1966795**, home **1058**.

Both original engines resolve all five to their own Index. Thus record
959 is compatible with the reader's ignoring that field; a universal
stored-hash bound remains false. These observations do not establish the
original writer's policy or explain how the five differences arose.

## Verification and artifacts

Private evidence: `build/w47-tbl-hash/verify.py`, `inputs.json`,
`results.json`, `ghidra-{b,d}.json`, and `asm-wrapper-{b,d}.json`.
The manifest freezes 16 input hashes, including both original PEs,
production tbl.c/h, six assets, W45's manifest, the verifier and Ghidra
records. Reverification checks hashes before and after execution and
compares exact observations with the sealed result. Production identities
remain `885f7c2c…` (C) and `dc379d85…` (header), unchanged from W45.

An initial run counted 24,253 records because it excluded only lowercase
`x`. Its source/results/manifest are retained under private `initial/`.
The final run corrects the count to W45's methodology and adds all five
mismatched patch records to the original-engine sample. No engine logic
or expected result was changed to obtain a pass.

Run from repository root:

```sh
nice -n 10 build/venv/bin/python build/w47-tbl-hash/verify.py
python3 tools/repo_guard.py tree
```

Observed output:

```text
FROZEN: 16 input hashes verified; drift none
PASS: 120 original-x86 hash calls; signed-byte, case, NUL and modulo vectors
PASS: 30 original-x86 table cases; budgets, wrap, inactive, active=2, stored-hash ignored, duplicate, literal # and empty
PASS: 8 original-x86 wrapper cases; patch > expansion > base; empty key
PASS: real named host-model lookup 24238 / 24238
PASS: 58 original-x86 real-record lookups plus matching hash calls; 6 frozen tables
STORED-HASH mismatches: [('patch_d2_114d__data__local__lng__eng__patchstring.tbl', [382, 1005, 661, 660, 959])]
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Owner proposals and limits

Change production named hashing to the specified signed-byte fold, reduce
it for the home slot, and remove stored-hash equality from lookup. Require
active==1 for original-helper parity. Keep the production API's bounds
validation, and explicitly decide whether its documented `#N` extension
remains; do not silently equate it with the engine named ABI. Rebuild
sdbm-authored fixtures around independently pinned vectors. Replace the
W45 test that pins zero real-name hits with meaningful corrected lookup
coverage, including the five patch exceptions and duplicate first-match
semantics. Coordinate with the W47 portable-test owner rather than editing
that lane's work.

Scoped research is DONE. Production integration remains pending. The
loader/conversion, bad-pointer/fatal paths, full missing-name fallback,
CRC, other game versions and larger table sizes are outside this evidence.
Private assets and the existing Unicorn environment are required to rerun
the engine oracle; this is not an asset-free portable test.
