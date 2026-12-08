# EXCEL_CUBEMAIN — the recovered cubemain.txt → cubemain.bin grammar

Lane `glm2-excel-cubemain` (wave 44), 2026-10-08. Closes the cubemain
residual of the excel-compile lane (EXCEL_COMPILE.md): the type-23
input/output callbacks were the last non-formula grammar. Cubemain is
bit-exact: emitted bytes == the real 1.14b `cubemain.bin` (49,532 B =
u32 count 151 + 151 × 328 B records; sha256 a907396d…).

## Ground truth

Game.exe 1.14d (sha 631066c1…): input writer `FUN_00668600` (callback
`0x00669080`, span `0x14+8k`), output writer `FUN_00668a90` (callback
`0x006690B0`, spans `0x4c/0xa0/0xf4` × 84 — the schema descriptor
overlays the lvl/plvl/ilvl scalars and five 12-byte mod groups; the
callback writes only its own bytes). Proven twice: decompile of both
functions, and 151/151 records of the real 1.14b payload.

## Cell pre-pass (both writers)

Strip one leading `"`, truncate at the next `"`, split at the first `,`
→ head + tag list. Empty head → no write.

## Input subrecord (8 B at 0x14+8k)

`u16 flags | u16 index | u16 uid | u8 quality | u8 qty`

- flags: 0x001 items, 0x002 itemtypes, 0x004 nos, 0x008 sock,
  0x010 eth, 0x020 noe, 0x040 unique/set by name, 0x080 upg,
  0x100 bas, 0x200 exc, 0x400 eli, 0x800 nru
- head order: "any" (index 0xFFFF) → itemtypes → items → unique name →
  set name; pool lookups gated on `strlen(head) < 5`, names are not
- unique (set) hit: flags |= 0x40, quality forced 7 (5), uid = row+1
  (1-based; the exe registers BEFORE the marker-row filter), index =
  the row's base-item code through the combined items pool
- quality: 1 low 2 nor 3 hiq 4 mag 5 set 6 rar 7 uni 8 crf 9 tmp
- no match → the exe returns 0 and writes nothing

## Output container (84 B at 0x4c/0xa0/0xf4)

`u16 flags | u16 index | u16 uid | u8 quality | u8 qty | u8 kind`
(+ pre/suf u16 lists from +0x0c/+0x12; +0xb lvl byte)

- flags: 0x001 mod, 0x002 sock, 0x004 eth, 0x010 uns, 0x020 rem,
  0x040 reg, 0x080 exc, 0x100 eli, 0x200 rep, 0x400 rch; set/unique
  outputs add 0x008
- head order (differs from inputs — ITEMS first): portals
  ("Cow Portal"=1, "Pandemonium Portal"=2, "Pandemonium Finale
  Portal"=3, case-insensitive) → exact "usetype"=0xFF/"useitem"=0xFE →
  items code=0xFC → itemtypes code=0xFD → unique/set name (0xFC,
  flags|8, uid=row+1, quality 7/5, +0xb = the row's lvl byte)
- `qty=N` and `sock=N` seed the qty byte (`sock` also sets 0x002);
  `reg` forces kind 0xFF; unknown tag stops the scan

## Cross-implementation proof (fleet rule)

Two structurally different compilers agree with the reference:
(1) C — `runtime/src/excel_compile.c` + its acceptance harness (gcc
AND clang `-Wall -Wextra -Werror` clean), ACCEPTANCE 32/36;
(2) Python — `tests/glm_wave2/excel_cubemain_test.py` (dict pools,
pure span functions, struct.pack), 22 tests incl. hand-derived
synthetic grammar units and the three-way row python == C == reference.
Byte parity: 325/49,532 B differed before (82/151 records), 0 after.

## Notes / residuals- cubemain `param` carries writer VA 0x6690e0 in its linker slot; all
  151 cells are empty and the reference bytes are 0 — plain parse stands.
- The mod-slot 0xFFFFFFFF words come from the type-19 mod columns'
  pool-miss path, NOT from the output callback.
- Remaining DIFFs: formula bytecode (misc, skills, skilldesc) and
  monstats2's 0x25 aggregate byte (EXCEL_COMPILE.md).
