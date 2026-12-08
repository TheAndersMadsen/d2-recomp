# W76 Excel binding for the recovered 1.14b image

Status: complete for static, image-specific binding. W55's 1.14d addresses are
not applicable to this image. The table below was recovered independently from
1.14b string references, retained Ghidra metadata/indexed P-code, the image,
and the W45 sources/archive used by W52. No production changes or activation
are included. W74's accepted composed host corpus (`e7e512c`) and the accepted
parsed/schema/preflight/compiler sources remain unchanged.

The image is `priv/game/1.14b/PC/Game.exe`, 3,590,120 bytes, preferred base
`0x00400000`, SHA256
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
Both W45's frozen image and the image in W52's actual command match this hash.
All addresses below are preferred guest VAs in that exact image; they are not
host pointers or a claim about a relocated/live arena. Stack offsets are from
entry ESP, including the return address at +0.

| Binding | Exact 1.14b address / shape | Evidence and ABI / relationship |
| --- | --- | --- |
| Compiler | `0x006BEE20` | Stack +4 parsed object, +8 descriptor array, +12 destination records, +16 record count, +20 record stride; callee removes 20 argument bytes. Return at `0x006BF197`; total ESP advance from entry is 24 including return address. EAX is not a specified compiler result. Lifted definition is `f_006bee20` in `game_065.c`. |
| Excel driver | `0x00611590` | Five stack arguments: source context, table name, schema, count-output pointer, stride. Returns records pointer in EAX; removes 20 argument bytes at `0x0061181D`. Definition in `game_049.c`. |
| Compile/write driver call | `0x006116A5` → `0x006BEE20`; return `0x006116AA` | First compiler call, under nonzero compile/write flag at `0x009648F4`. The driver's source uses a direct call to the lifted compiler. |
| Runtime TXT driver call | `0x006117EE` → `0x006BEE20`; return `0x006117F3` | Second compiler call, reached for zero binary-load flag at `0x00740D7C`. The two flag tests are independent. Both calls pass parsed/schema/destination/count/stride in the compiler's stack order. |
| Packed registration callback, type 10 | `0x006BE8D0`; compiler call `0x006BF01D` | Stack +4 object, +8 packed four-byte code; EAX returns ID; removes 8 argument bytes at `0x006BE9BE`. Compiler dereferences descriptor +16 to obtain the object, then pushes code and object. |
| String registration callback, type 17 | `0x006BEC40`; compiler call `0x006BF0F5` | ECX = object, EDX = guest scratch C-string; EAX returns ID. Plain return at `0x006BECD9`, with no stack arguments. Compiler dereferences descriptor +16 and passes its bounded scratch string; type 17 stores the returned low 16 bits. |
| Packed lookup callback, type 13 | `0x006BE7D0`; compiler call `0x006BF3CD` | Stack +4 object, +8 packed code, +12 flag **1**; EAX returns ID or `0xFFFFFFFF`; removes 12 argument bytes at both `0x006BE80B` and `0x006BE815`. This leaf consumes but does not read the third argument. Type 13 stores the returned low byte. |
| Packed-mode linker slot | `0x00963C9C` | Slot holds a guest object pointer; it is not the object address. Preparation `0x006119E0` calls constructor `0x006BE6E0` at `0x00611E0A`, publishes its result at `0x00611E11`, and calls the driver at `0x00611E26`. Registration records are published separately at `0x00963C98`. This preparation is inside the compile/write branch. |
| Sequence string-linker slot | `0x009647EC` | Loader `0x0065BEB0` calls the same empty-linker constructor at `0x0065BF7A`, publishes the object at `0x0065BF86`, and calls the driver at `0x0065BF96`. Compiler callbacks obtain the object by dereferencing the slot each time. |
| Descriptor representation | Five u32s, 20 bytes per descriptor | Ordered as name pointer / type / auxiliary / record offset / linker-slot address. All allowed auxiliaries are zero. Both arrays terminate with the name `end` and four zero u32s. Arrays are assembled on the caller's stack; no fixed schema-array VA is asserted. |
| Allowed monmode registration schema | Stride **4**; `code / 10 / 0 / 0 / 0x00963C9C`, then terminator | Reconstructed from preparation's actual stack stores at `0x00611DD0`–`0x00611E26`. Name pointer resolves to `code` at `0x006DDD18`; table name `monmode` is at `0x006E7A38`. |
| Allowed monseq schema | Stride **6**; `sequence / 17 / 0 / 0 / 0x009647EC`; `mode / 13 / 0 / 2 / 0x00963C9C`; `frame / 4 / 0 / 3 / 0`; `dir / 4 / 0 / 4 / 0`; `event / 4 / 0 / 5 / 0`; then terminator | Reconstructed from loader entry through `0x0065BF96`. Name pointers resolve to the listed names in the same image. Compiler switch tables select registration for 10/17, packed lookup for 13, and numeric byte writing for 4. |
| Separate full monmode loader, excluded | `0x0065D230`, stride **52**, driver call `0x0065D527` | The same table name also reaches the driver with this different schema. Name-only matching is insufficient; this path must retain the original compiler. |
| Monseq record/index consumer | Loader `0x0065BEB0`; records `0x009647E8`, count `0x009647F0`, index `0x009647F4`, index count `0x009647F8` | After the driver returns, this loader builds its 12-byte-per-sequence index from the six-byte records. This is a static consumer relationship, not an index-equivalence result. |

The three callbacks preserve EBX/ESI/EDI/EBP through saves or non-use; EAX is
the return value and ECX/EDX/flags are not preserved by this contract. The
compiler's parsed object has header pointer +0, row pointer +4, row count +8,
and column count +12. Retained compiler/mapping-helper accesses support these
offsets. Neither an opaque slot value nor a matching table name establishes
that a linker is initialized. This lane does not extend lifetime/cleanup claims.

The retained index also lists direct compiler callers `0x0047D7C0` and
`0x00501DF0`. They were not selected for this slice or analyzed further.
Changing the compiler target therefore still requires the original fallback
and the verified driver/schema restriction described by W55.

## Evidence identity and resolution

Applied `/srv/state/agents/codex/skills/ghidra-analysis/SKILL.md` before binary
analysis. No service query, import, new export, whole-image disassembly or
retranslation was needed. Ten existing function rows were read by index offset.
Local instruction inspection was bounded to those retained Ghidra instruction
ranges and selected schema/name/switch references. All instruction listings,
P-code selections and source excerpts remain under ignored
`build/w76-excel-image-binding/` (approximately 2.5 MB).

The retained export used for the ten rows is
`build/ghidra/backups/game114b_unseeded_20261007T064917Z/game114b_pcode.jsonl`,
693,601,006 bytes, SHA256
`c39c73db680537c34fbfd2c7a51bf607821ea5b4621eeb74804eb05142aa72f3`.
Its retained metadata SHA256 is
`79b39bc913be71e92a12d90224d12fda64085a9de2989117cde5452a090d7336`.
The canonical seeded metadata used to locate names/functions has SHA256
`e650b5b459fe630050dc89d113af949f3665e8d3acbb9730fe7e541b177b39f7`.
Both generations and the image are recorded by
`build/ghidra/game114b_seeded_promotion.json`, SHA256
`b53c1d67c6a3ed63adf55bd238dd8252ad5f5e2313bf372fb8c906dcda12f39c`.
The retained index is `build/difftest/index-game114b_pcode-e71109f3.json`,
SHA256 `c1fe59d1d777adaeed190abf48d5807637d53323f8caa9feccc0e59cf2f5c270`.
Its filename suffix is not used as a content hash. The recipe checks the
indexed export path, file length, full hash and each selected row hash.

W45's recovered archive remains
`build/w45-archive-recovery/rebuild-114b-4y319t59/libgame114b.a`, SHA256
`527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c`.
The selected current generated units (`game_049.c`, `game_055.c`, `game_065.c`,
`targets.c`) match W45's frozen copies, source manifest and seal. Archive
member hashes match W45's successful compile records. The selected direct
calls agree in PE relative operands, retained P-code, lifted source call
sites and AArch64 archive relocations. In particular, the driver has two
compiler-call relocations; the compiler has one to each selected callback.

Indirect resolution is verified through the original dispatch path, not an
adapter: the seven selected entries (driver, preparation, monseq loader,
compiler and three callbacks) occur once in the sorted target table, with
pointer relocations to their lifted symbols. The frozen probe registers that
table through `d2r_dispatch_init`; frozen `d2r_dispatch` looks up the target
and invokes its function subject to guest-stop/admission checks.

The W52 command's actual retained executable, SHA256
`1fb26dcd9d7de329b74f046ef8c5c628a5af5cb4a26012fbb7d7e7ad6b3d35c1`,
is also checked directly: its two driver calls and three compiler callback
calls have resolved AArch64 branch destinations equal to the appropriate
symbol addresses, and all seven final target-table pointers equal those
symbols. This proves static resolution in the executed artifact. It does not
assert that an indirect compiler invocation occurred during W52, or that a
future wrapper is registered. Updating only that table would leave the two
direct driver calls unchanged.

## Private read-only verification recipe

Run from any cwd, substituting the checkout's absolute path when needed:

```sh
python3 -B build/w76-excel-image-binding/verify.py
python3 -B tools/repo_guard.py tree
```

`verify.py` and `binding.json` are private retained deliverables. Recipe SHA256:
`5119c4f198c4eb6a7b026cfe24c6ff1ff31ad28f1ca1931ce60d4fd6c8028a0f`.
Binding-manifest SHA256:
`3f0d8c92a0735a52f260e3dbccb74c21409910f9f06a331eb750fb669a94c860`.
The stdlib-only recipe opens inputs read-only, hashes 38 selected files,
recomputes the schema stores using bounded constant propagation over retained
P-code, checks callback setup/return cleanup, and inspects selected archive
and executable references. Its abstract stack dictionary never accesses guest
memory or executes a guest function. Missing evidence or hash drift fails
closed; there is no rebuild, network, extraction or execution fallback.
The eight production Excel source/header pins still equal W74's accepted pins.
The verifier passed from the repository root and from `/` using its absolute
path. Exact final argv/cwd/return codes/stdout/stderr are retained in
`build/w76-excel-image-binding/verification.json`; readable output is in
`verification.txt`. Both final commands returned zero.

Actual verification output:

```text
PASS provenance: 38 pinned files; image, retained exports/index, W45/W52 selected chain, production sources
PASS retained Ghidra rows: 10 indexed reads; instruction ranges bound to exact 1.14b PE
PASS direct calls: driver 006116a5/006117ee -> 006bee20; compiler -> 006be8d0/006bec40/006be7d0; both schema loaders -> driver
PASS schemas: monmode code/10 stride4 slot00963c9c; monseq 17/13/4/4/4 stride6 slots009647ec/00963c9c; end/0/0/0/0
PASS ABI: compiler five stack args RET20; packed register stack(object,code) RET8; string ECX/EDX RET; packed lookup stack(object,code,1) RET12
PASS archive: selected W45 members match compile hashes; direct CALL26 relocations match; 7 sorted indirect target entries resolve by ABS64 relocation
PASS W52 executable: command PE hash matches; 2 driver and 3 callback direct BL targets; 7 final indirect pointers equal lifted symbol addresses
PASS scope: static source/PE/archive binding only; no guest execution, builds, writes, network, activation or equivalence claim
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No remaining evidence blocker for this static binding table. Mixed guest
callbacks, replacement/fallback routing, runtime ownership, repeated passes,
cleanup and actual destination/index equivalence remain separate integration
work. No aggregate build, boot, guest mutation, production edit, git write,
nested agent or child-terminal lifecycle work was performed. The explicit
narrow verification scope supersedes the generic fleet aggregate rule.
