# Outbox — astra-d2common-schema

FILES: `docs/fleet/D2COMMON_SCHEMA.md`, `docs/fleet/status/astra-d2common-schema.md`, this file. Research artifacts only under ignored `build/astra-d2common-schema/` and temporary isolated tooling.

STATUS: schema descriptors recovered for all 36 requested tables; stride acceptance 36/36. No runtime implementation. Custom-write semantics are distinguished from scalar field widths below.

VERIFY: `python3 build/astra-d2common-schema/verify.py` (real output):

```text
Ghidra crosscheck: {'numeric': 4992, 'name': 1664, 'link': 1664, 'unresolved': 0} mismatches 0
table predicted derived result
armor                 424  424 MATCH
books                  32   32 MATCH
compcode                4    4 MATCH
cubemain              328  328 MATCH
elemtypes               4    4 MATCH
events                  2    2 MATCH
experience             32   32 MATCH
itemratio              68   68 MATCH
lvlmaze                28   28 MATCH
magicsuffix           144  144 MATCH
misc                  424  424 MATCH
misscalc                4    4 MATCH
monai                   2    2 MATCH
monequip               28   28 MATCH
monlvl                120  120 MATCH
monmode                52   52 MATCH
monplace                2    2 MATCH
monpreset               4    4 MATCH
monseq                  6    6 MATCH
monstats2             308  308 MATCH
montype                12   12 MATCH
overlay               132  132 MATCH
properties             46   46 MATCH
setitems              440  440 MATCH
skillcalc               4    4 MATCH
skilldesc             288  288 MATCH
skills                572  572 MATCH
sounds                  2    2 MATCH
states                 60   60 MATCH
superuniques           52   52 MATCH
uniqueappellation       2    2 MATCH
uniqueitems           332  332 MATCH
uniqueprefix            2    2 MATCH
uniquesuffix            2    2 MATCH
uniquetitle             2    2 MATCH
weapons               424  424 MATCH
SIZE MATCHES 36/36; FIELD DESCRIPTORS 1628
Ghidra functions: 0044b8a0 -> 00619300; compiler 006122f0; mapper 006bce20; writer 006bd780; cache 006121f0
Game.exe SHA256 631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf
```

VERIFY: `make poc test runtime` exited 0; real tail:

```text
d2r-user32: StretchBlt without a 32bpp dst DIB draws nothing (8bpp DIB -> window DC publishes present info)
user32shim_test: all checks passed
PASS runtime/user32shim
wavfile_test: 59 checks, 0 failures
PASS runtime/wavfile
d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
PASS runtime/winshim
```

VERIFY: `python3 tools/repo_guard.py tree`:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

VERIFY: isolated project removal completed; cleanup check returned:

```text
Ghidra project cleanup: absent
```

PROPOSALS: correct formats.md §7 to u32 count and actual excel-directory cache path; model the verified monolithic globals rather than importing old DLL offsets. Future data-table lane should consume these schemas, callbacks, explicit strides and linkage ordering. No changes made outside the three owned tracked documents.

NEXT: implement the compiler's missing-column/default path and linker/formula callbacks, then compare emitted bytes and row counts against all 36 reference bins.

## Complete column facts

These are structure facts, not executable bytes or decompiled source. Columns retain descriptor order and exact spelling. Decimal type IDs refer to D2COMMON_SCHEMA.md. `Destination` uses hexadecimal byte offsets followed by decimal widths; `dword` is not implied by alignment. `Aux` and `Offset slot` preserve exact descriptor operands. `Link/callback` is a preferred-image VA of a linker-pointer slot or code, or a stack-local slot; zero means none. Every schema ends with the same `end,type=0,aux=0,offset=0,link=0` terminator (omitted below). Absent input columns still appear here because this is the executable schema, not an intersection with TSV headers.

For type 26, Destination gives the actual byte and bit; Offset slot is the bit-array base. Type 1 widths include a NUL. For type 23, selectors are **not** offsets: monstats2 callback `00657010` writes `0x15+k:1` and `0x26+12*k:12`, plus aggregate `0x25:1` for selector 15. Monpreset callback `00659990` writes `0x1:1` and `0x2:2`. Cube input callback `00669080` targets an 8-byte subrecord at `0x14+8*k`; output callback `006690B0` targets a container at `0x4C+84*k`, with conditional/repeated field writes (no fixed contiguous write width claimed). Its grammar helpers are `00668600` and `00668A90`.

The type-25 callbacks used here (`00611BD0`, `00611C70`, `00631530`, `006336A0`) each store four bytes; formula callbacks produce offsets into separately compiled bytecode caches, not string-pool pointers. Type-22 callbacks return a two-byte value. Numeric/name/link slots below were independently compared with Ghidra's decompilation; all 8,320 comparisons agree.

### armor

Loader `006315d0`, schema `EBP-0xF34`, call `00633376`, stride **424** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `code` | 0x80:4 | 10 | 0 | 0x80 | 0096BCC4 |
| `namestr` | 0xF4:2 | 22 | 0 | 0xF4 | 006117B0 |
| `version` | 0xF6:2 | 3 | 0 | 0xF6 | 0 |
| `compactsave` | 0x143:1 | 6 | 0 | 0x143 | 0 |
| `type` | 0x11E:2 | 15 | 0 | 0x11E | 0096C824 |
| `type2` | 0x120:2 | 15 | 0 | 0x120 | 0096C824 |
| `hit class` | 0x13C:1 | 13 | 0 | 0x13C | 0096BC54 |
| `gemapplytype` | 0x13E:1 | 4 | 0 | 0x13E | 0 |
| `levelreq` | 0x13F:1 | 4 | 0 | 0x13F | 0 |
| `magic lvl` | 0x140:1 | 4 | 0 | 0x140 | 0 |
| `auto prefix` | 0xF8:2 | 3 | 0 | 0xF8 | 0 |
| `gamble cost` | 0xD4:4 | 2 | 0 | 0xD4 | 0 |
| `alternategfx` | 0x90:4 | 9 | 0 | 0x90 | 0 |
| `spawnable` | 0x133:1 | 4 | 0 | 0x133 | 0 |
| `rarity` | 0xFC:1 | 4 | 0 | 0xFC | 0 |
| `level` | 0xFD:1 | 4 | 0 | 0xFD | 0 |
| `mindam` | 0xFE:1 | 6 | 0 | 0xFE | 0 |
| `maxdam` | 0xFF:1 | 6 | 0 | 0xFF | 0 |
| `2handmindam` | 0x102:1 | 6 | 0 | 0x102 | 0 |
| `2handmaxdam` | 0x103:1 | 6 | 0 | 0x103 | 0 |
| `minmisdam` | 0x100:1 | 4 | 0 | 0x100 | 0 |
| `maxmisdam` | 0x101:1 | 4 | 0 | 0x101 | 0 |
| `minac` | 0xCC:4 | 2 | 0 | 0xCC | 0 |
| `maxac` | 0xD0:4 | 2 | 0 | 0xD0 | 0 |
| `block` | 0x111:1 | 6 | 0 | 0x111 | 0 |
| `absorbs` | 0x10E:1 | 6 | 0 | 0x10E | 0 |
| `rangeadder` | 0x104:1 | 6 | 0 | 0x104 | 0 |
| `speed` | 0xD8:4 | 2 | 0 | 0xD8 | 0 |
| `strbonus` | 0x106:2 | 3 | 0 | 0x106 | 0 |
| `dexbonus` | 0x108:2 | 3 | 0 | 0x108 | 0 |
| `reqstr` | 0x10A:2 | 3 | 0 | 0x10A | 0 |
| `reqdex` | 0x10C:2 | 3 | 0 | 0x10C | 0 |
| `invwidth` | 0x10F:1 | 4 | 0 | 0x10F | 0 |
| `invheight` | 0x110:1 | 4 | 0 | 0x110 | 0 |
| `stackable` | 0x132:1 | 4 | 0 | 0x132 | 0 |
| `minstack` | 0xE4:4 | 2 | 0 | 0xE4 | 0 |
| `maxstack` | 0xE8:4 | 2 | 0 | 0xE8 | 0 |
| `spawnstack` | 0xEC:4 | 2 | 0 | 0xEC | 0 |
| `flippyfile` | 0x0:32 | 1 | 31 | 0x0 | 0 |
| `invfile` | 0x20:32 | 1 | 31 | 0x20 | 0 |
| `uniqueinvfile` | 0x40:32 | 1 | 31 | 0x40 | 0 |
| `setinvfile` | 0x60:32 | 1 | 31 | 0x60 | 0 |
| `durability` | 0x112:1 | 6 | 0 | 0x112 | 0 |
| `nodurability` | 0x113:1 | 4 | 0 | 0x113 | 0 |
| `missile` | 0x114:1 | 6 | 0 | 0x114 | 0 |
| `component` | 0x115:1 | 4 | 0 | 0x115 | 0 |
| `cost` | 0xE0:4 | 2 | 0 | 0xE0 | 0 |
| `normcode` | 0x84:4 | 9 | 0 | 0x84 | 0 |
| `ubercode` | 0x88:4 | 9 | 0 | 0x88 | 0 |
| `ultracode` | 0x8C:4 | 9 | 0 | 0x8C | 0 |
| `wclass` | 0xC0:4 | 9 | 0 | 0xC0 | 0 |
| `2handedwclass` | 0xC4:4 | 9 | 0 | 0xC4 | 0 |
| `1or2handed` | 0x13D:1 | 6 | 0 | 0x13D | 0 |
| `BetterGem` | 0xBC:4 | 9 | 0 | 0xBC | 0 |
| `rArm` | 0x116:1 | 6 | 0 | 0x116 | 0 |
| `lArm` | 0x117:1 | 6 | 0 | 0x117 | 0 |
| `torso` | 0x118:1 | 6 | 0 | 0x118 | 0 |
| `legs` | 0x119:1 | 6 | 0 | 0x119 | 0 |
| `rspad` | 0x11A:1 | 6 | 0 | 0x11A | 0 |
| `lspad` | 0x11B:1 | 6 | 0 | 0x11B | 0 |
| `2handed` | 0x11C:1 | 6 | 0 | 0x11C | 0 |
| `useable` | 0x11D:1 | 4 | 0 | 0x11D | 0 |
| `subtype` | 0x122:1 | 6 | 0 | 0x122 | 0 |
| `dropsound` | 0x124:2 | 20 | 0 | 0x124 | 0096BDC8 |
| `dropsfxframe` | 0x128:1 | 4 | 0 | 0x128 | 0 |
| `usesound` | 0x126:2 | 20 | 0 | 0x126 | 0096BDC8 |
| `unique` | 0x129:1 | 4 | 0 | 0x129 | 0 |
| `quest` | 0x12A:1 | 4 | 0 | 0x12A | 0 |
| `questdiffcheck` | 0x12B:1 | 4 | 0 | 0x12B | 0 |
| `transparent` | 0x12C:1 | 4 | 0 | 0x12C | 0 |
| `transtbl` | 0x12D:1 | 4 | 0 | 0x12D | 0 |
| `lightradius` | 0x12F:1 | 4 | 0 | 0x12F | 0 |
| `belt` | 0x130:1 | 4 | 0 | 0x130 | 0 |
| `autobelt` | 0x131:1 | 4 | 0 | 0x131 | 0 |
| `missiletype` | 0xFA:2 | 3 | 0 | 0xFA | 0 |
| `spellicon` | 0x134:1 | 6 | 0 | 0x134 | 0 |
| `durwarning` | 0x135:1 | 4 | 0 | 0x135 | 0 |
| `qntwarning` | 0x136:1 | 4 | 0 | 0x136 | 0 |
| `hasinv` | 0x137:1 | 6 | 0 | 0x137 | 0 |
| `gemsockets` | 0x138:1 | 6 | 0 | 0x138 | 0 |
| `gemoffset` | 0xF0:4 | 2 | 0 | 0xF0 | 0 |
| `pSpell` | 0x94:4 | 2 | 0 | 0x94 | 0 |
| `state` | 0x98:2 | 20 | 0 | 0x98 | 0096BCF0 |
| `cstate1` | 0x9A:2 | 20 | 0 | 0x9A | 0096BCF0 |
| `cstate2` | 0x9C:2 | 20 | 0 | 0x9C | 0096BCF0 |
| `len` | 0xB0:4 | 25 | 0 | 0xB0 | 00631530 |
| `stat1` | 0x9E:2 | 20 | 0 | 0x9E | 0096C800 |
| `calc1` | 0xA4:4 | 25 | 0 | 0xA4 | 00631530 |
| `stat2` | 0xA0:2 | 20 | 0 | 0xA0 | 0096C800 |
| `calc2` | 0xA8:4 | 25 | 0 | 0xA8 | 00631530 |
| `stat3` | 0xA2:2 | 20 | 0 | 0xA2 | 0096C800 |
| `calc3` | 0xAC:4 | 25 | 0 | 0xAC | 00631530 |
| `spelldesc` | 0xB4:1 | 4 | 0 | 0xB4 | 0 |
| `spelldescstr` | 0xB6:2 | 22 | 0 | 0xB6 | 006117B0 |
| `spelldesccalc` | 0xB8:4 | 25 | 0 | 0xB8 | 00631530 |
| `SkipName` | 0x144:1 | 4 | 0 | 0x144 | 0 |
| `bitfield1` | 0xDC:4 | 2 | 0 | 0xDC | 0 |
| `CharsiMin` | 0x148:1 | 4 | 0 | 0x148 | 0 |
| `CharsiMax` | 0x159:1 | 4 | 0 | 0x159 | 0 |
| `CharsiMagicMin` | 0x16A:1 | 4 | 0 | 0x16A | 0 |
| `CharsiMagicMax` | 0x17B:1 | 4 | 0 | 0x17B | 0 |
| `CharsiMagicLvl` | 0x18C:1 | 4 | 0 | 0x18C | 0 |
| `GheedMin` | 0x147:1 | 4 | 0 | 0x147 | 0 |
| `GheedMax` | 0x158:1 | 4 | 0 | 0x158 | 0 |
| `GheedMagicMin` | 0x169:1 | 4 | 0 | 0x169 | 0 |
| `GheedMagicMax` | 0x17A:1 | 4 | 0 | 0x17A | 0 |
| `GheedMagicLvl` | 0x18B:1 | 4 | 0 | 0x18B | 0 |
| `AkaraMin` | 0x146:1 | 4 | 0 | 0x146 | 0 |
| `AkaraMax` | 0x157:1 | 4 | 0 | 0x157 | 0 |
| `AkaraMagicMin` | 0x168:1 | 4 | 0 | 0x168 | 0 |
| `AkaraMagicMax` | 0x179:1 | 4 | 0 | 0x179 | 0 |
| `AkaraMagicLvl` | 0x18A:1 | 4 | 0 | 0x18A | 0 |
| `FaraMin` | 0x149:1 | 4 | 0 | 0x149 | 0 |
| `FaraMax` | 0x15A:1 | 4 | 0 | 0x15A | 0 |
| `FaraMagicMin` | 0x16B:1 | 4 | 0 | 0x16B | 0 |
| `FaraMagicMax` | 0x17C:1 | 4 | 0 | 0x17C | 0 |
| `FaraMagicLvl` | 0x18D:1 | 4 | 0 | 0x18D | 0 |
| `LysanderMin` | 0x14A:1 | 4 | 0 | 0x14A | 0 |
| `LysanderMax` | 0x15B:1 | 4 | 0 | 0x15B | 0 |
| `LysanderMagicMin` | 0x16C:1 | 4 | 0 | 0x16C | 0 |
| `LysanderMagicMax` | 0x17D:1 | 4 | 0 | 0x17D | 0 |
| `LysanderMagicLvl` | 0x18E:1 | 4 | 0 | 0x18E | 0 |
| `DrognanMin` | 0x14B:1 | 4 | 0 | 0x14B | 0 |
| `DrognanMax` | 0x15C:1 | 4 | 0 | 0x15C | 0 |
| `DrognanMagicMin` | 0x16D:1 | 4 | 0 | 0x16D | 0 |
| `DrognanMagicMax` | 0x17E:1 | 4 | 0 | 0x17E | 0 |
| `DrognanMagicLvl` | 0x18F:1 | 4 | 0 | 0x18F | 0 |
| `HraltiMin` | 0x14C:1 | 4 | 0 | 0x14C | 0 |
| `HraltiMax` | 0x15D:1 | 4 | 0 | 0x15D | 0 |
| `HraltiMagicMin` | 0x16E:1 | 4 | 0 | 0x16E | 0 |
| `HraltiMagicMax` | 0x17F:1 | 4 | 0 | 0x17F | 0 |
| `HraltiMagicLvl` | 0x190:1 | 4 | 0 | 0x190 | 0 |
| `AlkorMin` | 0x14D:1 | 4 | 0 | 0x14D | 0 |
| `AlkorMax` | 0x15E:1 | 4 | 0 | 0x15E | 0 |
| `AlkorMagicMin` | 0x16F:1 | 4 | 0 | 0x16F | 0 |
| `AlkorMagicMax` | 0x180:1 | 4 | 0 | 0x180 | 0 |
| `AlkorMagicLvl` | 0x191:1 | 4 | 0 | 0x191 | 0 |
| `OrmusMin` | 0x14E:1 | 4 | 0 | 0x14E | 0 |
| `OrmusMax` | 0x15F:1 | 4 | 0 | 0x15F | 0 |
| `OrmusMagicMin` | 0x170:1 | 4 | 0 | 0x170 | 0 |
| `OrmusMagicMax` | 0x181:1 | 4 | 0 | 0x181 | 0 |
| `OrmusMagicLvl` | 0x192:1 | 4 | 0 | 0x192 | 0 |
| `ElzixMin` | 0x14F:1 | 4 | 0 | 0x14F | 0 |
| `ElzixMax` | 0x160:1 | 4 | 0 | 0x160 | 0 |
| `ElzixMagicMin` | 0x171:1 | 4 | 0 | 0x171 | 0 |
| `ElzixMagicMax` | 0x182:1 | 4 | 0 | 0x182 | 0 |
| `ElzixMagicLvl` | 0x193:1 | 4 | 0 | 0x193 | 0 |
| `AshearaMin` | 0x150:1 | 4 | 0 | 0x150 | 0 |
| `AshearaMax` | 0x161:1 | 4 | 0 | 0x161 | 0 |
| `AshearaMagicMin` | 0x172:1 | 4 | 0 | 0x172 | 0 |
| `AshearaMagicMax` | 0x183:1 | 4 | 0 | 0x183 | 0 |
| `AshearaMagicLvl` | 0x194:1 | 4 | 0 | 0x194 | 0 |
| `CainMin` | 0x151:1 | 4 | 0 | 0x151 | 0 |
| `CainMax` | 0x162:1 | 4 | 0 | 0x162 | 0 |
| `CainMagicMin` | 0x173:1 | 4 | 0 | 0x173 | 0 |
| `CainMagicMax` | 0x184:1 | 4 | 0 | 0x184 | 0 |
| `CainMagicLvl` | 0x195:1 | 4 | 0 | 0x195 | 0 |
| `HalbuMin` | 0x152:1 | 4 | 0 | 0x152 | 0 |
| `HalbuMax` | 0x163:1 | 4 | 0 | 0x163 | 0 |
| `HalbuMagicMin` | 0x174:1 | 4 | 0 | 0x174 | 0 |
| `HalbuMagicMax` | 0x185:1 | 4 | 0 | 0x185 | 0 |
| `HalbuMagicLvl` | 0x196:1 | 4 | 0 | 0x196 | 0 |
| `JamellaMin` | 0x153:1 | 4 | 0 | 0x153 | 0 |
| `JamellaMax` | 0x164:1 | 4 | 0 | 0x164 | 0 |
| `JamellaMagicMin` | 0x175:1 | 4 | 0 | 0x175 | 0 |
| `JamellaMagicMax` | 0x186:1 | 4 | 0 | 0x186 | 0 |
| `JamellaMagicLvl` | 0x197:1 | 4 | 0 | 0x197 | 0 |
| `MalahMin` | 0x154:1 | 4 | 0 | 0x154 | 0 |
| `MalahMax` | 0x165:1 | 4 | 0 | 0x165 | 0 |
| `MalahMagicMin` | 0x176:1 | 4 | 0 | 0x176 | 0 |
| `MalahMagicMax` | 0x187:1 | 4 | 0 | 0x187 | 0 |
| `MalahMagicLvl` | 0x198:1 | 4 | 0 | 0x198 | 0 |
| `LarzukMin` | 0x155:1 | 4 | 0 | 0x155 | 0 |
| `LarzukMax` | 0x166:1 | 4 | 0 | 0x166 | 0 |
| `LarzukMagicMin` | 0x177:1 | 4 | 0 | 0x177 | 0 |
| `LarzukMagicMax` | 0x188:1 | 4 | 0 | 0x188 | 0 |
| `LarzukMagicLvl` | 0x199:1 | 4 | 0 | 0x199 | 0 |
| `DrehyaMin` | 0x156:1 | 4 | 0 | 0x156 | 0 |
| `DrehyaMax` | 0x167:1 | 4 | 0 | 0x167 | 0 |
| `DrehyaMagicMin` | 0x178:1 | 4 | 0 | 0x178 | 0 |
| `DrehyaMagicMax` | 0x189:1 | 4 | 0 | 0x189 | 0 |
| `DrehyaMagicLvl` | 0x19A:1 | 4 | 0 | 0x19A | 0 |
| `Transmogrify` | 0x139:1 | 6 | 0 | 0x139 | 0 |
| `TMogType` | 0xC8:4 | 9 | 0 | 0xC8 | 0 |
| `TMogMin` | 0x13A:1 | 6 | 0 | 0x13A | 0 |
| `TMogMax` | 0x13B:1 | 6 | 0 | 0x13B | 0 |
| `Transform` | 0x141:1 | 4 | 0 | 0x141 | 0 |
| `InvTrans` | 0x142:1 | 4 | 0 | 0x142 | 0 |
| `PermStoreItem` | 0x1A4:1 | 4 | 0 | 0x1A4 | 0 |
| `multibuy` | 0x1A5:1 | 4 | 0 | 0x1A5 | 0 |
| `NightmareUpgrade` | 0x19C:4 | 9 | 0 | 0x19C | 0 |
| `HellUpgrade` | 0x1A0:4 | 9 | 0 | 0x1A0 | 0 |
| `Nameable` | 0x145:1 | 4 | 0 | 0x145 | 0 |

### books

Loader `00637320`, schema `EBP-0xC8`, call `00637475`, stride **32** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `name` | 0x0:2 | 22 | 0 | 0x0 | 006117B0 |
| `scrollspellcode` | 0x18:4 | 9 | 0 | 0x18 | 0 |
| `bookspellcode` | 0x1C:4 | 9 | 0 | 0x1C | 0 |
| `pSpell` | 0x4:4 | 2 | 0 | 0x4 | 0 |
| `scrollskill` | 0x8:4 | 19 | 0 | 0x8 | 0096C7CC |
| `bookskill` | 0xC:4 | 19 | 0 | 0xC | 0096C7CC |
| `spellicon` | 0x2:1 | 4 | 0 | 0x2 | 0 |
| `basecost` | 0x10:4 | 2 | 0 | 0x10 | 0 |
| `costpercharge` | 0x14:4 | 2 | 0 | 0x14 | 0 |

### compcode

Loader `00612750`, schema `EBP-0x16C`, call `006127CF`, stride **4** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `code` | 0x0:4 | 10 | 0 | 0x0 | 0096BCB0 |

### cubemain

Loader `00669130`, schema `EBP-0x930`, call `0066A184`, stride **328** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `enabled` | 0x0:1 | 4 | 0 | 0x0 | 0 |
| `ladder` | 0x1:1 | 4 | 0 | 0x1 | 0 |
| `min diff` | 0x2:1 | 4 | 0 | 0x2 | 0 |
| `op` | 0x4:1 | 4 | 0 | 0x4 | 0 |
| `param` | 0x8:4 | 2 | 0 | 0x8 | 006690E0 |
| `value` | 0xC:4 | 2 | 0 | 0xC | 0 |
| `class` | 0x3:1 | 13 | 0 | 0x3 | 0096BC34 |
| `numinputs` | 0x10:1 | 4 | 0 | 0x10 | 0 |
| `version` | 0x12:2 | 3 | 0 | 0x12 | 0 |
| `input 1` | 0x14:8 | 23 | 0 | 0x0 | 00669080 |
| `input 2` | 0x1C:8 | 23 | 0 | 0x1 | 00669080 |
| `input 3` | 0x24:8 | 23 | 0 | 0x2 | 00669080 |
| `input 4` | 0x2C:8 | 23 | 0 | 0x3 | 00669080 |
| `input 5` | 0x34:8 | 23 | 0 | 0x4 | 00669080 |
| `input 6` | 0x3C:8 | 23 | 0 | 0x5 | 00669080 |
| `input 7` | 0x44:8 | 23 | 0 | 0x6 | 00669080 |
| `output` | 0x4C:callback (84-byte container) | 23 | 0 | 0x0 | 006690B0 |
| `lvl` | 0x55:1 | 4 | 0 | 0x55 | 0 |
| `plvl` | 0x56:1 | 4 | 0 | 0x56 | 0 |
| `ilvl` | 0x57:1 | 4 | 0 | 0x57 | 0 |
| `mod 1` | 0x64:4 | 19 | 0 | 0x64 | 0096BCD8 |
| `mod 1 chance` | 0x6E:1 | 4 | 0 | 0x6E | 0 |
| `mod 1 param` | 0x68:2 | 3 | 0 | 0x68 | 0 |
| `mod 1 min` | 0x6A:2 | 3 | 0 | 0x6A | 0 |
| `mod 1 max` | 0x6C:2 | 3 | 0 | 0x6C | 0 |
| `mod 2` | 0x70:4 | 19 | 0 | 0x70 | 0096BCD8 |
| `mod 2 chance` | 0x7A:1 | 4 | 0 | 0x7A | 0 |
| `mod 2 param` | 0x74:2 | 3 | 0 | 0x74 | 0 |
| `mod 2 min` | 0x76:2 | 3 | 0 | 0x76 | 0 |
| `mod 2 max` | 0x78:2 | 3 | 0 | 0x78 | 0 |
| `mod 3` | 0x7C:4 | 19 | 0 | 0x7C | 0096BCD8 |
| `mod 3 chance` | 0x86:1 | 4 | 0 | 0x86 | 0 |
| `mod 3 param` | 0x80:2 | 3 | 0 | 0x80 | 0 |
| `mod 3 min` | 0x82:2 | 3 | 0 | 0x82 | 0 |
| `mod 3 max` | 0x84:2 | 3 | 0 | 0x84 | 0 |
| `mod 4` | 0x88:4 | 19 | 0 | 0x88 | 0096BCD8 |
| `mod 4 chance` | 0x92:1 | 4 | 0 | 0x92 | 0 |
| `mod 4 param` | 0x8C:2 | 3 | 0 | 0x8C | 0 |
| `mod 4 min` | 0x8E:2 | 3 | 0 | 0x8E | 0 |
| `mod 4 max` | 0x90:2 | 3 | 0 | 0x90 | 0 |
| `mod 5` | 0x94:4 | 19 | 0 | 0x94 | 0096BCD8 |
| `mod 5 chance` | 0x9E:1 | 4 | 0 | 0x9E | 0 |
| `mod 5 param` | 0x98:2 | 3 | 0 | 0x98 | 0 |
| `mod 5 min` | 0x9A:2 | 3 | 0 | 0x9A | 0 |
| `mod 5 max` | 0x9C:2 | 3 | 0 | 0x9C | 0 |
| `output b` | 0xA0:callback (84-byte container) | 23 | 0 | 0x1 | 006690B0 |
| `b lvl` | 0xA9:1 | 4 | 0 | 0xA9 | 0 |
| `b plvl` | 0xAA:1 | 4 | 0 | 0xAA | 0 |
| `b ilvl` | 0xAB:1 | 4 | 0 | 0xAB | 0 |
| `b mod 1` | 0xB8:4 | 19 | 0 | 0xB8 | 0096BCD8 |
| `b mod 1 chance` | 0xC2:1 | 4 | 0 | 0xC2 | 0 |
| `b mod 1 param` | 0xBC:2 | 3 | 0 | 0xBC | 0 |
| `b mod 1 min` | 0xBE:2 | 3 | 0 | 0xBE | 0 |
| `b mod 1 max` | 0xC0:2 | 3 | 0 | 0xC0 | 0 |
| `b mod 2` | 0xC4:4 | 19 | 0 | 0xC4 | 0096BCD8 |
| `b mod 2 chance` | 0xCE:1 | 4 | 0 | 0xCE | 0 |
| `b mod 2 param` | 0xC8:2 | 3 | 0 | 0xC8 | 0 |
| `b mod 2 min` | 0xCA:2 | 3 | 0 | 0xCA | 0 |
| `b mod 2 max` | 0xCC:2 | 3 | 0 | 0xCC | 0 |
| `b mod 3` | 0xD0:4 | 19 | 0 | 0xD0 | 0096BCD8 |
| `b mod 3 chance` | 0xDA:1 | 4 | 0 | 0xDA | 0 |
| `b mod 3 param` | 0xD4:2 | 3 | 0 | 0xD4 | 0 |
| `b mod 3 min` | 0xD6:2 | 3 | 0 | 0xD6 | 0 |
| `b mod 3 max` | 0xD8:2 | 3 | 0 | 0xD8 | 0 |
| `b mod 4` | 0xDC:4 | 19 | 0 | 0xDC | 0096BCD8 |
| `b mod 4 chance` | 0xE6:1 | 4 | 0 | 0xE6 | 0 |
| `b mod 4 param` | 0xE0:2 | 3 | 0 | 0xE0 | 0 |
| `b mod 4 min` | 0xE2:2 | 3 | 0 | 0xE2 | 0 |
| `b mod 4 max` | 0xE4:2 | 3 | 0 | 0xE4 | 0 |
| `b mod 5` | 0xE8:4 | 19 | 0 | 0xE8 | 0096BCD8 |
| `b mod 5 chance` | 0xF2:1 | 4 | 0 | 0xF2 | 0 |
| `b mod 5 param` | 0xEC:2 | 3 | 0 | 0xEC | 0 |
| `b mod 5 min` | 0xEE:2 | 3 | 0 | 0xEE | 0 |
| `b mod 5 max` | 0xF0:2 | 3 | 0 | 0xF0 | 0 |
| `output c` | 0xF4:callback (84-byte container) | 23 | 0 | 0x2 | 006690B0 |
| `c lvl` | 0xFD:1 | 4 | 0 | 0xFD | 0 |
| `c plvl` | 0xFE:1 | 4 | 0 | 0xFE | 0 |
| `c ilvl` | 0xFF:1 | 4 | 0 | 0xFF | 0 |
| `c mod 1` | 0x10C:4 | 19 | 0 | 0x10C | 0096BCD8 |
| `c mod 1 chance` | 0x116:1 | 4 | 0 | 0x116 | 0 |
| `c mod 1 param` | 0x110:2 | 3 | 0 | 0x110 | 0 |
| `c mod 1 min` | 0x112:2 | 3 | 0 | 0x112 | 0 |
| `c mod 1 max` | 0x114:2 | 3 | 0 | 0x114 | 0 |
| `c mod 2` | 0x118:4 | 19 | 0 | 0x118 | 0096BCD8 |
| `c mod 2 chance` | 0x122:1 | 4 | 0 | 0x122 | 0 |
| `c mod 2 param` | 0x11C:2 | 3 | 0 | 0x11C | 0 |
| `c mod 2 min` | 0x11E:2 | 3 | 0 | 0x11E | 0 |
| `c mod 2 max` | 0x120:2 | 3 | 0 | 0x120 | 0 |
| `c mod 3` | 0x124:4 | 19 | 0 | 0x124 | 0096BCD8 |
| `c mod 3 chance` | 0x12E:1 | 4 | 0 | 0x12E | 0 |
| `c mod 3 param` | 0x128:2 | 3 | 0 | 0x128 | 0 |
| `c mod 3 min` | 0x12A:2 | 3 | 0 | 0x12A | 0 |
| `c mod 3 max` | 0x12C:2 | 3 | 0 | 0x12C | 0 |
| `c mod 4` | 0x130:4 | 19 | 0 | 0x130 | 0096BCD8 |
| `c mod 4 chance` | 0x13A:1 | 4 | 0 | 0x13A | 0 |
| `c mod 4 param` | 0x134:2 | 3 | 0 | 0x134 | 0 |
| `c mod 4 min` | 0x136:2 | 3 | 0 | 0x136 | 0 |
| `c mod 4 max` | 0x138:2 | 3 | 0 | 0x138 | 0 |
| `c mod 5` | 0x13C:4 | 19 | 0 | 0x13C | 0096BCD8 |
| `c mod 5 chance` | 0x146:1 | 4 | 0 | 0x146 | 0 |
| `c mod 5 param` | 0x140:2 | 3 | 0 | 0x140 | 0 |
| `c mod 5 min` | 0x142:2 | 3 | 0 | 0x142 | 0 |
| `c mod 5 max` | 0x144:2 | 3 | 0 | 0x144 | 0 |

### elemtypes

Loader `00612750`, schema `EBP-0x1BC`, call `0061299E`, stride **4** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `code` | 0x0:4 | 10 | 0 | 0x0 | 0096BC4C |

### events

Loader `00612750`, schema `EBP-0x284`, call `00612E8E`, stride **2** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `event` | 0x0:2 | 17 | 0 | 0x0 | 0096BCA8 |

### experience

Loader `00613d30`, schema `EBP-0xB4`, call `00613E41`, stride **32** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Amazon` | 0x0:4 | 2 | 0 | 0x0 | 0 |
| `Sorceress` | 0x4:4 | 2 | 0 | 0x4 | 0 |
| `Necromancer` | 0x8:4 | 2 | 0 | 0x8 | 0 |
| `Paladin` | 0xC:4 | 2 | 0 | 0xC | 0 |
| `Barbarian` | 0x10:4 | 2 | 0 | 0x10 | 0 |
| `Druid` | 0x14:4 | 2 | 0 | 0x14 | 0 |
| `Assassin` | 0x18:4 | 2 | 0 | 0x18 | 0 |
| `ExpRatio` | 0x1C:4 | 2 | 0 | 0x1C | 0 |

### itemratio

Loader `00637620`, schema `EBP-0x190`, call `006378E0`, stride **68** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Version` | 0x40:2 | 3 | 0 | 0x40 | 0 |
| `Uber` | 0x42:1 | 4 | 0 | 0x42 | 0 |
| `Class Specific` | 0x43:1 | 4 | 0 | 0x43 | 0 |
| `Unique` | 0x0:4 | 2 | 0 | 0x0 | 0 |
| `UniqueDivisor` | 0x4:4 | 2 | 0 | 0x4 | 0 |
| `UniqueMin` | 0x8:4 | 2 | 0 | 0x8 | 0 |
| `Rare` | 0xC:4 | 2 | 0 | 0xC | 0 |
| `RareDivisor` | 0x10:4 | 2 | 0 | 0x10 | 0 |
| `RareMin` | 0x14:4 | 2 | 0 | 0x14 | 0 |
| `Set` | 0x18:4 | 2 | 0 | 0x18 | 0 |
| `SetDivisor` | 0x1C:4 | 2 | 0 | 0x1C | 0 |
| `SetMin` | 0x20:4 | 2 | 0 | 0x20 | 0 |
| `Magic` | 0x24:4 | 2 | 0 | 0x24 | 0 |
| `MagicDivisor` | 0x28:4 | 2 | 0 | 0x28 | 0 |
| `MagicMin` | 0x2C:4 | 2 | 0 | 0x2C | 0 |
| `HiQuality` | 0x30:4 | 2 | 0 | 0x30 | 0 |
| `HiQualityDivisor` | 0x34:4 | 2 | 0 | 0x34 | 0 |
| `Normal` | 0x38:4 | 2 | 0 | 0x38 | 0 |
| `NormalDivisor` | 0x3C:4 | 2 | 0 | 0x3C | 0 |

### lvlmaze

Loader `0061f380`, schema `EBP-0xA0`, call `0061F46C`, stride **28** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Level` | 0x0:4 | 2 | 0 | 0x0 | 0 |
| `Rooms` | 0x4:4 | 2 | 0 | 0x4 | 0 |
| `Rooms(N)` | 0x8:4 | 2 | 0 | 0x8 | 0 |
| `Rooms(H)` | 0xC:4 | 2 | 0 | 0xC | 0 |
| `SizeX` | 0x10:4 | 2 | 0 | 0x10 | 0 |
| `SizeY` | 0x14:4 | 2 | 0 | 0x14 | 0 |
| `Merge` | 0x18:4 | 2 | 0 | 0x18 | 0 |

### magicsuffix

Loader `00633730`, schema `EBP-0x348`, call `00633D60`, stride **144** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `name` | 0x0:32 | 1 | 31 | 0x0 | 0 |
| `spawnable` | 0x54:1 | 4 | 0 | 0x54 | 0 |
| `level` | 0x58:4 | 2 | 0 | 0x58 | 0 |
| `group` | 0x5C:4 | 2 | 0 | 0x5C | 0 |
| `version` | 0x22:2 | 3 | 0 | 0x22 | 0 |
| `divide` | 0x84:4 | 2 | 0 | 0x84 | 0 |
| `multiply` | 0x88:4 | 2 | 0 | 0x88 | 0 |
| `add` | 0x8C:4 | 2 | 0 | 0x8C | 0 |
| `rare` | 0x64:1 | 4 | 0 | 0x64 | 0 |
| `maxlevel` | 0x60:4 | 2 | 0 | 0x60 | 0 |
| `levelreq` | 0x65:1 | 4 | 0 | 0x65 | 0 |
| `classspecific` | 0x66:1 | 13 | 0 | 0x66 | 0096BC34 |
| `class` | 0x67:1 | 13 | 0 | 0x67 | 0096BC34 |
| `classlevelreq` | 0x68:1 | 4 | 0 | 0x68 | 0 |
| `itype1` | 0x6A:2 | 15 | 0 | 0x6A | 0096C824 |
| `itype2` | 0x6C:2 | 15 | 0 | 0x6C | 0096C824 |
| `itype3` | 0x6E:2 | 15 | 0 | 0x6E | 0096C824 |
| `itype4` | 0x70:2 | 15 | 0 | 0x70 | 0096C824 |
| `itype5` | 0x72:2 | 15 | 0 | 0x72 | 0096C824 |
| `itype6` | 0x74:2 | 15 | 0 | 0x74 | 0096C824 |
| `itype7` | 0x76:2 | 15 | 0 | 0x76 | 0096C824 |
| `etype1` | 0x78:2 | 15 | 0 | 0x78 | 0096C824 |
| `etype2` | 0x7A:2 | 15 | 0 | 0x7A | 0096C824 |
| `etype3` | 0x7C:2 | 15 | 0 | 0x7C | 0096C824 |
| `etype4` | 0x7E:2 | 15 | 0 | 0x7E | 0096C824 |
| `etype5` | 0x80:2 | 15 | 0 | 0x80 | 0096C824 |
| `transformcolor` | 0x56:1 | 13 | 0 | 0x56 | 0096C5E4 |
| `frequency` | 0x82:1 | 4 | 0 | 0x82 | 0 |
| `mod1code` | 0x24:4 | 19 | 0 | 0x24 | 0096BCD8 |
| `mod1param` | 0x28:4 | 25 | 0 | 0x28 | 006336A0 |
| `mod1min` | 0x2C:4 | 2 | 0 | 0x2C | 0 |
| `mod1max` | 0x30:4 | 2 | 0 | 0x30 | 0 |
| `mod2code` | 0x34:4 | 19 | 0 | 0x34 | 0096BCD8 |
| `mod2param` | 0x38:4 | 25 | 0 | 0x38 | 006336A0 |
| `mod2min` | 0x3C:4 | 2 | 0 | 0x3C | 0 |
| `mod2max` | 0x40:4 | 2 | 0 | 0x40 | 0 |
| `mod3code` | 0x44:4 | 19 | 0 | 0x44 | 0096BCD8 |
| `mod3param` | 0x48:4 | 25 | 0 | 0x48 | 006336A0 |
| `mod3min` | 0x4C:4 | 2 | 0 | 0x4C | 0 |
| `mod3max` | 0x50:4 | 2 | 0 | 0x50 | 0 |

### misc

Loader `006315d0`, schema `EBP-0xF34`, call `00633395`, stride **424** bytes.

Exactly the same ordered 193 descriptors as [armor](#armor), using the same stack array in the same loader.

### misscalc

Loader `00612750`, schema `EBP-0x1E4`, call `00612D9C`, stride **4** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `code` | 0x0:4 | 10 | 0 | 0x0 | 0096BC8C |

### monai

Loader `00612750`, schema `EBP-0xF4`, call `00612C30`, stride **2** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `AI` | 0x0:2 | 17 | 0 | 0x0 | 0096BCBC |

### monequip

Loader `00659e60`, schema `EBP-0x110`, call `0065A03B`, stride **28** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `monster` | 0x0:2 | 20 | 0 | 0x0 | 0096C6AC |
| `level` | 0x2:2 | 3 | 0 | 0x2 | 0 |
| `oninit` | 0x4:1 | 4 | 0 | 0x4 | 0 |
| `item1` | 0x8:4 | 9 | 0 | 0x8 | 0096BCC4 |
| `loc1` | 0x14:1 | 13 | 0 | 0x14 | 0096BC3C |
| `mod1` | 0x17:1 | 4 | 0 | 0x17 | 0 |
| `item2` | 0xC:4 | 9 | 0 | 0xC | 0096BCC4 |
| `loc2` | 0x15:1 | 13 | 0 | 0x15 | 0096BC3C |
| `mod2` | 0x18:1 | 4 | 0 | 0x18 | 0 |
| `item3` | 0x10:4 | 9 | 0 | 0x10 | 0096BCC4 |
| `loc3` | 0x16:1 | 13 | 0 | 0x16 | 0096BC3C |
| `mod3` | 0x19:1 | 4 | 0 | 0x19 | 0 |

### monlvl

Loader `00659500`, schema `EBP-0x26C`, call `00659956`, stride **120** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `AC` | 0x0:4 | 2 | 0 | 0x0 | 0 |
| `AC(N)` | 0x4:4 | 2 | 0 | 0x4 | 0 |
| `AC(H)` | 0x8:4 | 2 | 0 | 0x8 | 0 |
| `TH` | 0x18:4 | 2 | 0 | 0x18 | 0 |
| `TH(N)` | 0x1C:4 | 2 | 0 | 0x1C | 0 |
| `TH(H)` | 0x20:4 | 2 | 0 | 0x20 | 0 |
| `HP` | 0x30:4 | 2 | 0 | 0x30 | 0 |
| `HP(N)` | 0x34:4 | 2 | 0 | 0x34 | 0 |
| `HP(H)` | 0x38:4 | 2 | 0 | 0x38 | 0 |
| `DM` | 0x48:4 | 2 | 0 | 0x48 | 0 |
| `DM(N)` | 0x4C:4 | 2 | 0 | 0x4C | 0 |
| `DM(H)` | 0x50:4 | 2 | 0 | 0x50 | 0 |
| `XP` | 0x60:4 | 2 | 0 | 0x60 | 0 |
| `XP(N)` | 0x64:4 | 2 | 0 | 0x64 | 0 |
| `XP(H)` | 0x68:4 | 2 | 0 | 0x68 | 0 |
| `L-AC` | 0xC:4 | 2 | 0 | 0xC | 0 |
| `L-AC(N)` | 0x10:4 | 2 | 0 | 0x10 | 0 |
| `L-AC(H)` | 0x14:4 | 2 | 0 | 0x14 | 0 |
| `L-TH` | 0x24:4 | 2 | 0 | 0x24 | 0 |
| `L-TH(N)` | 0x28:4 | 2 | 0 | 0x28 | 0 |
| `L-TH(H)` | 0x2C:4 | 2 | 0 | 0x2C | 0 |
| `L-HP` | 0x3C:4 | 2 | 0 | 0x3C | 0 |
| `L-HP(N)` | 0x40:4 | 2 | 0 | 0x40 | 0 |
| `L-HP(H)` | 0x44:4 | 2 | 0 | 0x44 | 0 |
| `L-DM` | 0x54:4 | 2 | 0 | 0x54 | 0 |
| `L-DM(N)` | 0x58:4 | 2 | 0 | 0x58 | 0 |
| `L-DM(H)` | 0x5C:4 | 2 | 0 | 0x5C | 0 |
| `L-XP` | 0x6C:4 | 2 | 0 | 0x6C | 0 |
| `L-XP(N)` | 0x70:4 | 2 | 0 | 0x70 | 0 |
| `L-XP(H)` | 0x74:4 | 2 | 0 | 0x74 | 0 |

### monmode

Loader `0065aef0`, schema `EBP-0x180`, call `0065B18C`, stride **52** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `name` | 0x0:32 | 1 | 31 | 0x0 | 0 |
| `token` | 0x20:4 | 9 | 0 | 0x20 | 0 |
| `DT_Dir` | 0x24:1 | 6 | 0 | 0x24 | 0 |
| `NU_Dir` | 0x25:1 | 6 | 0 | 0x25 | 0 |
| `WL_Dir` | 0x26:1 | 6 | 0 | 0x26 | 0 |
| `GH_Dir` | 0x27:1 | 6 | 0 | 0x27 | 0 |
| `A1_Dir` | 0x28:1 | 6 | 0 | 0x28 | 0 |
| `A2_Dir` | 0x29:1 | 6 | 0 | 0x29 | 0 |
| `BL_Dir` | 0x2A:1 | 6 | 0 | 0x2A | 0 |
| `SC_Dir` | 0x2B:1 | 6 | 0 | 0x2B | 0 |
| `S1_Dir` | 0x2C:1 | 6 | 0 | 0x2C | 0 |
| `S2_Dir` | 0x2D:1 | 6 | 0 | 0x2D | 0 |
| `S3_Dir` | 0x2E:1 | 6 | 0 | 0x2E | 0 |
| `S4_Dir` | 0x2F:1 | 6 | 0 | 0x2F | 0 |
| `DD_Dir` | 0x30:1 | 6 | 0 | 0x30 | 0 |
| `KB_Dir` | 0x31:1 | 6 | 0 | 0x31 | 0 |
| `SQ_Dir` | 0x32:1 | 6 | 0 | 0x32 | 0 |
| `RN_Dir` | 0x33:1 | 6 | 0 | 0x33 | 0 |

### monplace

Loader `00612750`, schema `EBP-0x144`, call `00612CAA`, stride **2** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `code` | 0x0:2 | 17 | 0 | 0x0 | 0096C6D0 |

### monpreset

Loader `00659a10`, schema `EBP-0x44`, call `00659A72`, stride **4** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Act` | 0x0:1 | 4 | 0 | 0x0 | 0 |
| `Place` | 0x1:1 + 0x2:2 | 23 | 0 | 0x0 | 00659990 |

### monseq

Loader `00659c60`, schema `EBP-0x78`, call `00659D24`, stride **6** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `sequence` | 0x0:2 | 17 | 0 | 0x0 | 0096C7AC |
| `mode` | 0x2:1 | 13 | 0 | 0x2 | 0096BC5C |
| `frame` | 0x3:1 | 4 | 0 | 0x3 | 0 |
| `dir` | 0x4:1 | 4 | 0 | 0x4 | 0 |
| `event` | 0x5:1 | 4 | 0 | 0x5 | 0 |

### monstats2

Loader `006571a0`, schema `EBP-0x9DC`, call `00658422`, stride **308** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Id` | 0x0:2 | 17 | 0 | 0x0 | 0096C6C4 |
| `Height` | 0xB:1 | 4 | 0 | 0xB | 0 |
| `overlayHeight` | 0xC:1 | 4 | 0 | 0xC | 0 |
| `pixHeight` | 0xD:1 | 4 | 0 | 0xD | 0 |
| `SizeX` | 0x8:1 | 4 | 0 | 0x8 | 0 |
| `SizeY` | 0x9:1 | 4 | 0 | 0x9 | 0 |
| `spawnCol` | 0xA:1 | 4 | 0 | 0xA | 0 |
| `MeleeRng` | 0xE:1 | 4 | 0 | 0xE | 0 |
| `BaseW` | 0x10:4 | 9 | 0 | 0x10 | 0 |
| `HitClass` | 0x14:1 | 4 | 0 | 0x14 | 0 |
| `HDv` | 0x15:1 + 0x26:12 | 23 | 0 | 0x0 | 00657010 |
| `TRv` | 0x16:1 + 0x32:12 | 23 | 0 | 0x1 | 00657010 |
| `LGv` | 0x17:1 + 0x3E:12 | 23 | 0 | 0x2 | 00657010 |
| `Rav` | 0x18:1 + 0x4A:12 | 23 | 0 | 0x3 | 00657010 |
| `Lav` | 0x19:1 + 0x56:12 | 23 | 0 | 0x4 | 00657010 |
| `RHv` | 0x1A:1 + 0x62:12 | 23 | 0 | 0x5 | 00657010 |
| `LHv` | 0x1B:1 + 0x6E:12 | 23 | 0 | 0x6 | 00657010 |
| `SHv` | 0x1C:1 + 0x7A:12 | 23 | 0 | 0x7 | 00657010 |
| `S1v` | 0x1D:1 + 0x86:12 | 23 | 0 | 0x8 | 00657010 |
| `S2v` | 0x1E:1 + 0x92:12 | 23 | 0 | 0x9 | 00657010 |
| `S3v` | 0x1F:1 + 0x9E:12 | 23 | 0 | 0xA | 00657010 |
| `S4v` | 0x20:1 + 0xAA:12 | 23 | 0 | 0xB | 00657010 |
| `S5v` | 0x21:1 + 0xB6:12 | 23 | 0 | 0xC | 00657010 |
| `S6v` | 0x22:1 + 0xC2:12 | 23 | 0 | 0xD | 00657010 |
| `S7v` | 0x23:1 + 0xCE:12 | 23 | 0 | 0xE | 00657010 |
| `S8v` | 0x24:1 + 0xDA:12 + 0x25:1 | 23 | 0 | 0xF | 00657010 |
| `HD` | 0xE8:1 bit 0 | 26 | 0 | 0xE8 | 0 |
| `TR` | 0xE8:1 bit 1 | 26 | 1 | 0xE8 | 0 |
| `LG` | 0xE8:1 bit 2 | 26 | 2 | 0xE8 | 0 |
| `RA` | 0xE8:1 bit 3 | 26 | 3 | 0xE8 | 0 |
| `LA` | 0xE8:1 bit 4 | 26 | 4 | 0xE8 | 0 |
| `RH` | 0xE8:1 bit 5 | 26 | 5 | 0xE8 | 0 |
| `LH` | 0xE8:1 bit 6 | 26 | 6 | 0xE8 | 0 |
| `SH` | 0xE8:1 bit 7 | 26 | 7 | 0xE8 | 0 |
| `S1` | 0xE9:1 bit 0 | 26 | 8 | 0xE8 | 0 |
| `S2` | 0xE9:1 bit 1 | 26 | 9 | 0xE8 | 0 |
| `S3` | 0xE9:1 bit 2 | 26 | 10 | 0xE8 | 0 |
| `S4` | 0xE9:1 bit 3 | 26 | 11 | 0xE8 | 0 |
| `S5` | 0xE9:1 bit 4 | 26 | 12 | 0xE8 | 0 |
| `S6` | 0xE9:1 bit 5 | 26 | 13 | 0xE8 | 0 |
| `S7` | 0xE9:1 bit 6 | 26 | 14 | 0xE8 | 0 |
| `S8` | 0xE9:1 bit 7 | 26 | 15 | 0xE8 | 0 |
| `TotalPieces` | 0xEC:1 | 4 | 0 | 0xEC | 0 |
| `mDT` | 0xF0:1 bit 0 | 26 | 0 | 0xF0 | 0 |
| `mNU` | 0xF0:1 bit 1 | 26 | 1 | 0xF0 | 0 |
| `mWL` | 0xF0:1 bit 2 | 26 | 2 | 0xF0 | 0 |
| `mGH` | 0xF0:1 bit 3 | 26 | 3 | 0xF0 | 0 |
| `mA1` | 0xF0:1 bit 4 | 26 | 4 | 0xF0 | 0 |
| `mA2` | 0xF0:1 bit 5 | 26 | 5 | 0xF0 | 0 |
| `mBL` | 0xF0:1 bit 6 | 26 | 6 | 0xF0 | 0 |
| `mSC` | 0xF0:1 bit 7 | 26 | 7 | 0xF0 | 0 |
| `mS1` | 0xF1:1 bit 0 | 26 | 8 | 0xF0 | 0 |
| `mS2` | 0xF1:1 bit 1 | 26 | 9 | 0xF0 | 0 |
| `mS3` | 0xF1:1 bit 2 | 26 | 10 | 0xF0 | 0 |
| `mS4` | 0xF1:1 bit 3 | 26 | 11 | 0xF0 | 0 |
| `mDD` | 0xF1:1 bit 4 | 26 | 12 | 0xF0 | 0 |
| `mKB` | 0xF1:1 bit 5 | 26 | 13 | 0xF0 | 0 |
| `mSQ` | 0xF1:1 bit 6 | 26 | 14 | 0xF0 | 0 |
| `mRN` | 0xF1:1 bit 7 | 26 | 15 | 0xF0 | 0 |
| `dDT` | 0xF4:1 | 4 | 0 | 0xF4 | 0 |
| `dNU` | 0xF5:1 | 4 | 0 | 0xF5 | 0 |
| `dWL` | 0xF6:1 | 4 | 0 | 0xF6 | 0 |
| `dGH` | 0xF7:1 | 4 | 0 | 0xF7 | 0 |
| `dA1` | 0xF8:1 | 4 | 0 | 0xF8 | 0 |
| `dA2` | 0xF9:1 | 4 | 0 | 0xF9 | 0 |
| `dBL` | 0xFA:1 | 4 | 0 | 0xFA | 0 |
| `dSC` | 0xFB:1 | 4 | 0 | 0xFB | 0 |
| `dS1` | 0xFC:1 | 4 | 0 | 0xFC | 0 |
| `dS2` | 0xFD:1 | 4 | 0 | 0xFD | 0 |
| `dS3` | 0xFE:1 | 4 | 0 | 0xFE | 0 |
| `dS4` | 0xFF:1 | 4 | 0 | 0xFF | 0 |
| `dDD` | 0x100:1 | 4 | 0 | 0x100 | 0 |
| `dKB` | 0x101:1 | 4 | 0 | 0x101 | 0 |
| `dSQ` | 0x102:1 | 4 | 0 | 0x102 | 0 |
| `dRN` | 0x103:1 | 4 | 0 | 0x103 | 0 |
| `A1mv` | 0x104:1 bit 4 | 26 | 4 | 0x104 | 0 |
| `A2mv` | 0x104:1 bit 5 | 26 | 5 | 0x104 | 0 |
| `SCmv` | 0x104:1 bit 7 | 26 | 7 | 0x104 | 0 |
| `S1mv` | 0x105:1 bit 0 | 26 | 8 | 0x104 | 0 |
| `S2mv` | 0x105:1 bit 1 | 26 | 9 | 0x104 | 0 |
| `S3mv` | 0x105:1 bit 2 | 26 | 10 | 0x104 | 0 |
| `S4mv` | 0x105:1 bit 3 | 26 | 11 | 0x104 | 0 |
| `noGfxHitTest` | 0x4:1 bit 0 | 26 | 0 | 0x4 | 0 |
| `htTop` | 0x10E:2 | 3 | 0 | 0x10E | 0 |
| `htLeft` | 0x110:2 | 3 | 0 | 0x110 | 0 |
| `htWidth` | 0x112:2 | 3 | 0 | 0x112 | 0 |
| `htHeight` | 0x114:2 | 3 | 0 | 0x114 | 0 |
| `restore` | 0x130:1 | 4 | 0 | 0x130 | 0 |
| `automapCel` | 0x118:4 | 2 | 0 | 0x118 | 0 |
| `noMap` | 0x4:1 bit 1 | 26 | 1 | 0x4 | 0 |
| `noOvly` | 0x4:1 bit 2 | 26 | 2 | 0x4 | 0 |
| `isSel` | 0x4:1 bit 3 | 26 | 3 | 0x4 | 0 |
| `alSel` | 0x4:1 bit 4 | 26 | 4 | 0x4 | 0 |
| `noSel` | 0x4:1 bit 5 | 26 | 5 | 0x4 | 0 |
| `shiftSel` | 0x4:1 bit 6 | 26 | 6 | 0x4 | 0 |
| `corpseSel` | 0x4:1 bit 7 | 26 | 7 | 0x4 | 0 |
| `revive` | 0x5:1 bit 0 | 26 | 8 | 0x4 | 0 |
| `isAtt` | 0x5:1 bit 1 | 26 | 9 | 0x4 | 0 |
| `large` | 0x5:1 bit 3 | 26 | 11 | 0x4 | 0 |
| `small` | 0x5:1 bit 2 | 26 | 10 | 0x4 | 0 |
| `soft` | 0x5:1 bit 4 | 26 | 12 | 0x4 | 0 |
| `critter` | 0x5:1 bit 5 | 26 | 13 | 0x4 | 0 |
| `inert` | 0x6:1 bit 1 | 26 | 17 | 0x4 | 0 |
| `objCol` | 0x6:1 bit 2 | 26 | 18 | 0x4 | 0 |
| `deadCol` | 0x6:1 bit 3 | 26 | 19 | 0x4 | 0 |
| `unflatDead` | 0x6:1 bit 4 | 26 | 20 | 0x4 | 0 |
| `shadow` | 0x5:1 bit 6 | 26 | 14 | 0x4 | 0 |
| `noUniqueShift` | 0x5:1 bit 7 | 26 | 15 | 0x4 | 0 |
| `compositeDeath` | 0x6:1 bit 0 | 26 | 16 | 0x4 | 0 |
| `localBlood` | 0x11C:1 | 4 | 0 | 0x11C | 0 |
| `bleed` | 0x11D:1 | 4 | 0 | 0x11D | 0 |
| `light` | 0x11E:1 | 4 | 0 | 0x11E | 0 |
| `light-r` | 0x11F:1 | 4 | 0 | 0x11F | 0 |
| `light-g` | 0x120:1 | 4 | 0 | 0x120 | 0 |
| `light-b` | 0x121:1 | 4 | 0 | 0x121 | 0 |
| `Utrans` | 0x122:1 | 4 | 0 | 0x122 | 0 |
| `Utrans(N)` | 0x123:1 | 4 | 0 | 0x123 | 0 |
| `Utrans(H)` | 0x124:1 | 4 | 0 | 0x124 | 0 |
| `Heart` | 0x128:4 | 9 | 0 | 0x128 | 0 |
| `BodyPart` | 0x12C:4 | 9 | 0 | 0x12C | 0 |
| `InfernoLen` | 0x108:1 | 4 | 0 | 0x108 | 0 |
| `InfernoAnim` | 0x109:1 | 4 | 0 | 0x109 | 0 |
| `InfernoRollback` | 0x10A:1 | 4 | 0 | 0x10A | 0 |
| `ResurrectMode` | 0x10B:1 | 13 | 0 | 0x10B | 0096BC5C |
| `ResurrectSkill` | 0x10C:2 | 20 | 0 | 0x10C | 0096C7CC |

### montype

Loader `00658520`, schema `EBP-0x90`, call `00658615`, stride **12** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `type` | 0x0:2 | 17 | 0 | 0x0 | 0096C868 |
| `equiv1` | 0x2:2 | 20 | 0 | 0x2 | 0096C868 |
| `equiv2` | 0x4:2 | 20 | 0 | 0x4 | 0096C868 |
| `equiv3` | 0x6:2 | 20 | 0 | 0x6 | 0096C868 |
| `strsing` | 0x8:2 | 22 | 0 | 0x8 | 006117B0 |
| `strplur` | 0xA:2 | 22 | 0 | 0xA | 006117B0 |

### overlay

Loader `00664150`, schema `EBP-0x208`, call `00664514`, stride **132** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `overlay` | 0x0:2 | 17 | 0 | 0x0 | 0096C7E8 |
| `Filename` | 0x2:65 | 1 | 64 | 0x2 | 0 |
| `version` | 0x42:2 | 3 | 0 | 0x42 | 0 |
| `Frames` | 0x44:4 | 2 | 0 | 0x44 | 0 |
| `PreDraw` | 0x48:1 | 4 | 0 | 0x48 | 0 |
| `1ofN` | 0x4C:4 | 2 | 0 | 0x4C | 0 |
| `Dir` | 0x50:1 | 4 | 0 | 0x50 | 0 |
| `Open` | 0x51:1 | 4 | 0 | 0x51 | 0 |
| `Beta` | 0x52:1 | 4 | 0 | 0x52 | 0 |
| `Xoffset` | 0x54:4 | 2 | 0 | 0x54 | 0 |
| `Yoffset` | 0x58:4 | 2 | 0 | 0x58 | 0 |
| `Height1` | 0x5C:4 | 2 | 0 | 0x5C | 0 |
| `Height2` | 0x60:4 | 2 | 0 | 0x60 | 0 |
| `Height3` | 0x64:4 | 2 | 0 | 0x64 | 0 |
| `Height4` | 0x68:4 | 2 | 0 | 0x68 | 0 |
| `AnimRate` | 0x6C:4 | 2 | 0 | 0x6C | 0 |
| `LoopWaitTime` | 0x78:4 | 2 | 0 | 0x78 | 0 |
| `Trans` | 0x7C:1 | 4 | 0 | 0x7C | 0 |
| `InitRadius` | 0x70:4 | 2 | 0 | 0x70 | 0 |
| `Radius` | 0x74:4 | 2 | 0 | 0x74 | 0 |
| `Red` | 0x7D:1 | 4 | 0 | 0x7D | 0 |
| `Green` | 0x7E:1 | 4 | 0 | 0x7E | 0 |
| `Blue` | 0x7F:1 | 4 | 0 | 0x7F | 0 |
| `NumDirections` | 0x80:1 | 4 | 0 | 0x80 | 0 |
| `LocalBlood` | 0x81:1 | 4 | 0 | 0x81 | 0 |

### properties

Loader `00638630`, schema `EBP-0x258`, call `00638A84`, stride **46** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `code` | 0x0:2 | 17 | 0 | 0x0 | 0096BCD8 |
| `set1` | 0x2:1 | 4 | 0 | 0x2 | 0 |
| `val1` | 0xA:2 | 3 | 0 | 0xA | 0 |
| `func1` | 0x18:1 | 4 | 0 | 0x18 | 0 |
| `stat1` | 0x20:2 | 20 | 0 | 0x20 | 0096C800 |
| `set2` | 0x3:1 | 4 | 0 | 0x3 | 0 |
| `val2` | 0xC:2 | 3 | 0 | 0xC | 0 |
| `func2` | 0x19:1 | 4 | 0 | 0x19 | 0 |
| `stat2` | 0x22:2 | 20 | 0 | 0x22 | 0096C800 |
| `set3` | 0x4:1 | 4 | 0 | 0x4 | 0 |
| `val3` | 0xE:2 | 3 | 0 | 0xE | 0 |
| `func3` | 0x1A:1 | 4 | 0 | 0x1A | 0 |
| `stat3` | 0x24:2 | 20 | 0 | 0x24 | 0096C800 |
| `set4` | 0x5:1 | 4 | 0 | 0x5 | 0 |
| `val4` | 0x10:2 | 3 | 0 | 0x10 | 0 |
| `func4` | 0x1B:1 | 4 | 0 | 0x1B | 0 |
| `stat4` | 0x26:2 | 20 | 0 | 0x26 | 0096C800 |
| `set5` | 0x6:1 | 4 | 0 | 0x6 | 0 |
| `val5` | 0x12:2 | 3 | 0 | 0x12 | 0 |
| `func5` | 0x1C:1 | 4 | 0 | 0x1C | 0 |
| `stat5` | 0x28:2 | 20 | 0 | 0x28 | 0096C800 |
| `set6` | 0x7:1 | 4 | 0 | 0x7 | 0 |
| `val6` | 0x14:2 | 3 | 0 | 0x14 | 0 |
| `func6` | 0x1D:1 | 4 | 0 | 0x1D | 0 |
| `stat6` | 0x2A:2 | 20 | 0 | 0x2A | 0096C800 |
| `set7` | 0x8:1 | 4 | 0 | 0x8 | 0 |
| `val7` | 0x16:2 | 3 | 0 | 0x16 | 0 |
| `func7` | 0x1E:1 | 4 | 0 | 0x1E | 0 |
| `stat7` | 0x2C:2 | 20 | 0 | 0x2C | 0096C800 |

### setitems

Loader `00634dc0`, schema `EBP-0xCA0`, call `00636651`, stride **440** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `index` | 0x2:32 | 1 | 31 | 0x2 | 0 |
| `item` | 0x28:4 | 9 | 0 | 0x28 | 0 |
| `set` | 0x2C:2 | 20 | 0 | 0x2C | 0096C838 |
| `lvl` | 0x30:2 | 3 | 0 | 0x30 | 0 |
| `lvl req` | 0x32:2 | 3 | 0 | 0x32 | 0 |
| `rarity` | 0x34:4 | 2 | 0 | 0x34 | 0 |
| `cost mult` | 0x38:4 | 2 | 0 | 0x38 | 0 |
| `cost add` | 0x3C:4 | 2 | 0 | 0x3C | 0 |
| `chrtransform` | 0x40:1 | 13 | 0 | 0x40 | 0096C5E4 |
| `invtransform` | 0x41:1 | 13 | 0 | 0x41 | 0096C5E4 |
| `flippyfile` | 0x42:32 | 1 | 31 | 0x42 | 0 |
| `invfile` | 0x62:32 | 1 | 31 | 0x62 | 0 |
| `dropsound` | 0x82:2 | 20 | 0 | 0x82 | 0096BDC8 |
| `dropsfxframe` | 0x86:1 | 4 | 0 | 0x86 | 0 |
| `usesound` | 0x84:2 | 20 | 0 | 0x84 | 0096BDC8 |
| `add func` | 0x87:1 | 4 | 0 | 0x87 | 0 |
| `prop1` | 0x88:4 | 19 | 0 | 0x88 | 0096BCD8 |
| `par1` | 0x8C:4 | 25 | 0 | 0x8C | 006336A0 |
| `min1` | 0x90:4 | 2 | 0 | 0x90 | 0 |
| `max1` | 0x94:4 | 2 | 0 | 0x94 | 0 |
| `prop2` | 0x98:4 | 19 | 0 | 0x98 | 0096BCD8 |
| `par2` | 0x9C:4 | 25 | 0 | 0x9C | 006336A0 |
| `min2` | 0xA0:4 | 2 | 0 | 0xA0 | 0 |
| `max2` | 0xA4:4 | 2 | 0 | 0xA4 | 0 |
| `prop3` | 0xA8:4 | 19 | 0 | 0xA8 | 0096BCD8 |
| `par3` | 0xAC:4 | 25 | 0 | 0xAC | 006336A0 |
| `min3` | 0xB0:4 | 2 | 0 | 0xB0 | 0 |
| `max3` | 0xB4:4 | 2 | 0 | 0xB4 | 0 |
| `prop4` | 0xB8:4 | 19 | 0 | 0xB8 | 0096BCD8 |
| `par4` | 0xBC:4 | 25 | 0 | 0xBC | 006336A0 |
| `min4` | 0xC0:4 | 2 | 0 | 0xC0 | 0 |
| `max4` | 0xC4:4 | 2 | 0 | 0xC4 | 0 |
| `prop5` | 0xC8:4 | 19 | 0 | 0xC8 | 0096BCD8 |
| `par5` | 0xCC:4 | 25 | 0 | 0xCC | 006336A0 |
| `min5` | 0xD0:4 | 2 | 0 | 0xD0 | 0 |
| `max5` | 0xD4:4 | 2 | 0 | 0xD4 | 0 |
| `prop6` | 0xD8:4 | 19 | 0 | 0xD8 | 0096BCD8 |
| `par6` | 0xDC:4 | 25 | 0 | 0xDC | 006336A0 |
| `min6` | 0xE0:4 | 2 | 0 | 0xE0 | 0 |
| `max6` | 0xE4:4 | 2 | 0 | 0xE4 | 0 |
| `prop7` | 0xE8:4 | 19 | 0 | 0xE8 | 0096BCD8 |
| `par7` | 0xEC:4 | 25 | 0 | 0xEC | 006336A0 |
| `min7` | 0xF0:4 | 2 | 0 | 0xF0 | 0 |
| `max7` | 0xF4:4 | 2 | 0 | 0xF4 | 0 |
| `prop8` | 0xF8:4 | 19 | 0 | 0xF8 | 0096BCD8 |
| `par8` | 0xFC:4 | 25 | 0 | 0xFC | 006336A0 |
| `min8` | 0x100:4 | 2 | 0 | 0x100 | 0 |
| `max8` | 0x104:4 | 2 | 0 | 0x104 | 0 |
| `prop9` | 0x108:4 | 19 | 0 | 0x108 | 0096BCD8 |
| `par9` | 0x10C:4 | 25 | 0 | 0x10C | 006336A0 |
| `min9` | 0x110:4 | 2 | 0 | 0x110 | 0 |
| `max9` | 0x114:4 | 2 | 0 | 0x114 | 0 |
| `aprop1a` | 0x118:4 | 19 | 0 | 0x118 | 0096BCD8 |
| `apar1a` | 0x11C:4 | 25 | 0 | 0x11C | 006336A0 |
| `amin1a` | 0x120:4 | 2 | 0 | 0x120 | 0 |
| `amax1a` | 0x124:4 | 2 | 0 | 0x124 | 0 |
| `aprop1b` | 0x128:4 | 19 | 0 | 0x128 | 0096BCD8 |
| `apar1b` | 0x12C:4 | 25 | 0 | 0x12C | 006336A0 |
| `amin1b` | 0x130:4 | 2 | 0 | 0x130 | 0 |
| `amax1b` | 0x134:4 | 2 | 0 | 0x134 | 0 |
| `aprop2a` | 0x138:4 | 19 | 0 | 0x138 | 0096BCD8 |
| `apar2a` | 0x13C:4 | 25 | 0 | 0x13C | 006336A0 |
| `amin2a` | 0x140:4 | 2 | 0 | 0x140 | 0 |
| `amax2a` | 0x144:4 | 2 | 0 | 0x144 | 0 |
| `aprop2b` | 0x148:4 | 19 | 0 | 0x148 | 0096BCD8 |
| `apar2b` | 0x14C:4 | 25 | 0 | 0x14C | 006336A0 |
| `amin2b` | 0x150:4 | 2 | 0 | 0x150 | 0 |
| `amax2b` | 0x154:4 | 2 | 0 | 0x154 | 0 |
| `aprop3a` | 0x158:4 | 19 | 0 | 0x158 | 0096BCD8 |
| `apar3a` | 0x15C:4 | 25 | 0 | 0x15C | 006336A0 |
| `amin3a` | 0x160:4 | 2 | 0 | 0x160 | 0 |
| `amax3a` | 0x164:4 | 2 | 0 | 0x164 | 0 |
| `aprop3b` | 0x168:4 | 19 | 0 | 0x168 | 0096BCD8 |
| `apar3b` | 0x16C:4 | 25 | 0 | 0x16C | 006336A0 |
| `amin3b` | 0x170:4 | 2 | 0 | 0x170 | 0 |
| `amax3b` | 0x174:4 | 2 | 0 | 0x174 | 0 |
| `aprop4a` | 0x178:4 | 19 | 0 | 0x178 | 0096BCD8 |
| `apar4a` | 0x17C:4 | 25 | 0 | 0x17C | 006336A0 |
| `amin4a` | 0x180:4 | 2 | 0 | 0x180 | 0 |
| `amax4a` | 0x184:4 | 2 | 0 | 0x184 | 0 |
| `aprop4b` | 0x188:4 | 19 | 0 | 0x188 | 0096BCD8 |
| `apar4b` | 0x18C:4 | 25 | 0 | 0x18C | 006336A0 |
| `amin4b` | 0x190:4 | 2 | 0 | 0x190 | 0 |
| `amax4b` | 0x194:4 | 2 | 0 | 0x194 | 0 |
| `aprop5a` | 0x198:4 | 19 | 0 | 0x198 | 0096BCD8 |
| `apar5a` | 0x19C:4 | 25 | 0 | 0x19C | 006336A0 |
| `amin5a` | 0x1A0:4 | 2 | 0 | 0x1A0 | 0 |
| `amax5a` | 0x1A4:4 | 2 | 0 | 0x1A4 | 0 |
| `aprop5b` | 0x1A8:4 | 19 | 0 | 0x1A8 | 0096BCD8 |
| `apar5b` | 0x1AC:4 | 25 | 0 | 0x1AC | 006336A0 |
| `amin5b` | 0x1B0:4 | 2 | 0 | 0x1B0 | 0 |
| `amax5b` | 0x1B4:4 | 2 | 0 | 0x1B4 | 0 |

### skillcalc

Loader `00612750`, schema `EBP-0x194`, call `00612D23`, stride **4** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `code` | 0x0:4 | 10 | 0 | 0x0 | 0096BC6C |

### skilldesc

Loader `00613f80`, schema `EBP-0x94C`, call `006178E1`, stride **288** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `skilldesc` | 0x0:2 | 17 | 0 | 0x0 | 0096C7C0 |
| `skillpage` | 0x2:1 | 4 | 0 | 0x2 | 0 |
| `skillrow` | 0x3:1 | 4 | 0 | 0x3 | 0 |
| `skillcolumn` | 0x4:1 | 4 | 0 | 0x4 | 0 |
| `ListRow` | 0x5:1 | 4 | 0 | 0x5 | 0 |
| `ListPool` | 0x6:1 | 4 | 0 | 0x6 | 0 |
| `iconcel` | 0x7:1 | 4 | 0 | 0x7 | 0 |
| `str name` | 0x8:2 | 22 | 0 | 0x8 | 006117B0 |
| `str short` | 0xA:2 | 22 | 0 | 0xA | 006117B0 |
| `str long` | 0xC:2 | 22 | 0 | 0xC | 006117B0 |
| `str alt` | 0xE:2 | 22 | 0 | 0xE | 006117B0 |
| `str mana` | 0x10:2 | 22 | 0 | 0x10 | 006117B0 |
| `descdam` | 0x12:2 | 3 | 0 | 0x12 | 0 |
| `descatt` | 0x14:2 | 3 | 0 | 0x14 | 0 |
| `ddam calc1` | 0x18:4 | 25 | 0 | 0x18 | 00611C70 |
| `ddam calc2` | 0x1C:4 | 25 | 0 | 0x1C | 00611C70 |
| `p1dmelem` | 0x20:1 | 13 | 0 | 0x20 | 0096BC4C |
| `p1dmmin` | 0x24:4 | 25 | 0 | 0x24 | 00611C70 |
| `p1dmmax` | 0x30:4 | 25 | 0 | 0x30 | 00611C70 |
| `p2dmelem` | 0x21:1 | 13 | 0 | 0x21 | 0096BC4C |
| `p2dmmin` | 0x28:4 | 25 | 0 | 0x28 | 00611C70 |
| `p2dmmax` | 0x34:4 | 25 | 0 | 0x34 | 00611C70 |
| `p3dmelem` | 0x22:1 | 13 | 0 | 0x22 | 0096BC4C |
| `p3dmmin` | 0x2C:4 | 25 | 0 | 0x2C | 00611C70 |
| `p3dmmax` | 0x38:4 | 25 | 0 | 0x38 | 00611C70 |
| `descmissile1` | 0x3C:2 | 20 | 0 | 0x3C | 0096C798 |
| `descmissile2` | 0x3E:2 | 20 | 0 | 0x3E | 0096C798 |
| `descmissile3` | 0x40:2 | 20 | 0 | 0x40 | 0096C798 |
| `descline1` | 0x42:1 | 4 | 0 | 0x42 | 0 |
| `desctexta1` | 0x54:2 | 22 | 0 | 0x54 | 006117B0 |
| `desctextb1` | 0x76:2 | 22 | 0 | 0x76 | 006117B0 |
| `desccalca1` | 0x98:4 | 25 | 0 | 0x98 | 00611C70 |
| `desccalcb1` | 0xDC:4 | 25 | 0 | 0xDC | 00611C70 |
| `descline2` | 0x43:1 | 4 | 0 | 0x43 | 0 |
| `desctexta2` | 0x56:2 | 22 | 0 | 0x56 | 006117B0 |
| `desctextb2` | 0x78:2 | 22 | 0 | 0x78 | 006117B0 |
| `desccalca2` | 0x9C:4 | 25 | 0 | 0x9C | 00611C70 |
| `desccalcb2` | 0xE0:4 | 25 | 0 | 0xE0 | 00611C70 |
| `descline3` | 0x44:1 | 4 | 0 | 0x44 | 0 |
| `desctexta3` | 0x58:2 | 22 | 0 | 0x58 | 006117B0 |
| `desctextb3` | 0x7A:2 | 22 | 0 | 0x7A | 006117B0 |
| `desccalca3` | 0xA0:4 | 25 | 0 | 0xA0 | 00611C70 |
| `desccalcb3` | 0xE4:4 | 25 | 0 | 0xE4 | 00611C70 |
| `descline4` | 0x45:1 | 4 | 0 | 0x45 | 0 |
| `desctexta4` | 0x5A:2 | 22 | 0 | 0x5A | 006117B0 |
| `desctextb4` | 0x7C:2 | 22 | 0 | 0x7C | 006117B0 |
| `desccalca4` | 0xA4:4 | 25 | 0 | 0xA4 | 00611C70 |
| `desccalcb4` | 0xE8:4 | 25 | 0 | 0xE8 | 00611C70 |
| `descline5` | 0x46:1 | 4 | 0 | 0x46 | 0 |
| `desctexta5` | 0x5C:2 | 22 | 0 | 0x5C | 006117B0 |
| `desctextb5` | 0x7E:2 | 22 | 0 | 0x7E | 006117B0 |
| `desccalca5` | 0xA8:4 | 25 | 0 | 0xA8 | 00611C70 |
| `desccalcb5` | 0xEC:4 | 25 | 0 | 0xEC | 00611C70 |
| `descline6` | 0x47:1 | 4 | 0 | 0x47 | 0 |
| `desctexta6` | 0x5E:2 | 22 | 0 | 0x5E | 006117B0 |
| `desctextb6` | 0x80:2 | 22 | 0 | 0x80 | 006117B0 |
| `desccalca6` | 0xAC:4 | 25 | 0 | 0xAC | 00611C70 |
| `desccalcb6` | 0xF0:4 | 25 | 0 | 0xF0 | 00611C70 |
| `dsc2line1` | 0x48:1 | 4 | 0 | 0x48 | 0 |
| `dsc2texta1` | 0x60:2 | 22 | 0 | 0x60 | 006117B0 |
| `dsc2textb1` | 0x82:2 | 22 | 0 | 0x82 | 006117B0 |
| `dsc2calca1` | 0xB0:4 | 25 | 0 | 0xB0 | 00611C70 |
| `dsc2calcb1` | 0xF4:4 | 25 | 0 | 0xF4 | 00611C70 |
| `dsc2line2` | 0x49:1 | 4 | 0 | 0x49 | 0 |
| `dsc2texta2` | 0x62:2 | 22 | 0 | 0x62 | 006117B0 |
| `dsc2textb2` | 0x84:2 | 22 | 0 | 0x84 | 006117B0 |
| `dsc2calca2` | 0xB4:4 | 25 | 0 | 0xB4 | 00611C70 |
| `dsc2calcb2` | 0xF8:4 | 25 | 0 | 0xF8 | 00611C70 |
| `dsc2line3` | 0x4A:1 | 4 | 0 | 0x4A | 0 |
| `dsc2texta3` | 0x64:2 | 22 | 0 | 0x64 | 006117B0 |
| `dsc2textb3` | 0x86:2 | 22 | 0 | 0x86 | 006117B0 |
| `dsc2calca3` | 0xB8:4 | 25 | 0 | 0xB8 | 00611C70 |
| `dsc2calcb3` | 0xFC:4 | 25 | 0 | 0xFC | 00611C70 |
| `dsc2line4` | 0x4B:1 | 4 | 0 | 0x4B | 0 |
| `dsc2texta4` | 0x66:2 | 22 | 0 | 0x66 | 006117B0 |
| `dsc2textb4` | 0x88:2 | 22 | 0 | 0x88 | 006117B0 |
| `dsc2calca4` | 0xBC:4 | 25 | 0 | 0xBC | 00611C70 |
| `dsc2calcb4` | 0x100:4 | 25 | 0 | 0x100 | 00611C70 |
| `dsc3line1` | 0x4C:1 | 4 | 0 | 0x4C | 0 |
| `dsc3texta1` | 0x68:2 | 22 | 0 | 0x68 | 006117B0 |
| `dsc3textb1` | 0x8A:2 | 22 | 0 | 0x8A | 006117B0 |
| `dsc3calca1` | 0xC0:4 | 25 | 0 | 0xC0 | 00611C70 |
| `dsc3calcb1` | 0x104:4 | 25 | 0 | 0x104 | 00611C70 |
| `dsc3line2` | 0x4D:1 | 4 | 0 | 0x4D | 0 |
| `dsc3texta2` | 0x6A:2 | 22 | 0 | 0x6A | 006117B0 |
| `dsc3textb2` | 0x8C:2 | 22 | 0 | 0x8C | 006117B0 |
| `dsc3calca2` | 0xC4:4 | 25 | 0 | 0xC4 | 00611C70 |
| `dsc3calcb2` | 0x108:4 | 25 | 0 | 0x108 | 00611C70 |
| `dsc3line3` | 0x4E:1 | 4 | 0 | 0x4E | 0 |
| `dsc3texta3` | 0x6C:2 | 22 | 0 | 0x6C | 006117B0 |
| `dsc3textb3` | 0x8E:2 | 22 | 0 | 0x8E | 006117B0 |
| `dsc3calca3` | 0xC8:4 | 25 | 0 | 0xC8 | 00611C70 |
| `dsc3calcb3` | 0x10C:4 | 25 | 0 | 0x10C | 00611C70 |
| `dsc3line4` | 0x4F:1 | 4 | 0 | 0x4F | 0 |
| `dsc3texta4` | 0x6E:2 | 22 | 0 | 0x6E | 006117B0 |
| `dsc3textb4` | 0x90:2 | 22 | 0 | 0x90 | 006117B0 |
| `dsc3calca4` | 0xCC:4 | 25 | 0 | 0xCC | 00611C70 |
| `dsc3calcb4` | 0x110:4 | 25 | 0 | 0x110 | 00611C70 |
| `dsc3line5` | 0x50:1 | 4 | 0 | 0x50 | 0 |
| `dsc3texta5` | 0x70:2 | 22 | 0 | 0x70 | 006117B0 |
| `dsc3textb5` | 0x92:2 | 22 | 0 | 0x92 | 006117B0 |
| `dsc3calca5` | 0xD0:4 | 25 | 0 | 0xD0 | 00611C70 |
| `dsc3calcb5` | 0x114:4 | 25 | 0 | 0x114 | 00611C70 |
| `dsc3line6` | 0x51:1 | 4 | 0 | 0x51 | 0 |
| `dsc3texta6` | 0x72:2 | 22 | 0 | 0x72 | 006117B0 |
| `dsc3textb6` | 0x94:2 | 22 | 0 | 0x94 | 006117B0 |
| `dsc3calca6` | 0xD4:4 | 25 | 0 | 0xD4 | 00611C70 |
| `dsc3calcb6` | 0x118:4 | 25 | 0 | 0x118 | 00611C70 |
| `dsc3line7` | 0x52:1 | 4 | 0 | 0x52 | 0 |
| `dsc3texta7` | 0x74:2 | 22 | 0 | 0x74 | 006117B0 |
| `dsc3textb7` | 0x96:2 | 22 | 0 | 0x96 | 006117B0 |
| `dsc3calca7` | 0xD8:4 | 25 | 0 | 0xD8 | 00611C70 |
| `dsc3calcb7` | 0x11C:4 | 25 | 0 | 0x11C | 00611C70 |

### skills

Loader `00613f80`, schema `EBP-0x1BF8`, call `0061787B`, stride **572** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `skill` | 0x0:2 | 17 | 0 | 0x0 | 0096C7CC |
| `charclass` | 0xC:1 | 13 | 0 | 0xC | 0096BC34 |
| `skilldesc` | 0x194:2 | 20 | 0 | 0x194 | EBP-0xC |
| `srvstfunc` | 0x2C:2 | 3 | 0 | 0x2C | 0 |
| `srvdofunc` | 0x2E:2 | 3 | 0 | 0x2E | 0 |
| `srvprgfunc1` | 0x30:2 | 3 | 0 | 0x30 | 0 |
| `srvprgfunc2` | 0x32:2 | 3 | 0 | 0x32 | 0 |
| `srvprgfunc3` | 0x34:2 | 3 | 0 | 0x34 | 0 |
| `prgcalc1` | 0x38:4 | 25 | 0 | 0x38 | 00611BD0 |
| `prgcalc2` | 0x3C:4 | 25 | 0 | 0x3C | 00611BD0 |
| `prgcalc3` | 0x40:4 | 25 | 0 | 0x40 | 00611BD0 |
| `prgdam` | 0x44:1 | 4 | 0 | 0x44 | 0 |
| `srvmissile` | 0x46:2 | 20 | 0 | 0x46 | 0096C798 |
| `srvmissilea` | 0x48:2 | 20 | 0 | 0x48 | 0096C798 |
| `srvmissileb` | 0x4A:2 | 20 | 0 | 0x4A | 0096C798 |
| `srvmissilec` | 0x4C:2 | 20 | 0 | 0x4C | 0096C798 |
| `srvoverlay` | 0x4E:2 | 20 | 0 | 0x4E | 0096C7E8 |
| `lob` | 0x4:1 bit 1 | 26 | 1 | 0x4 | 0 |
| `decquant` | 0x4:1 bit 0 | 26 | 0 | 0x4 | 0 |
| `immediate` | 0x5:1 bit 7 | 26 | 15 | 0x4 | 0 |
| `aurafilter` | 0x50:4 | 2 | 0 | 0x50 | 0 |
| `aurastate` | 0x80:2 | 20 | 0 | 0x80 | 0096BCF0 |
| `auratargetstate` | 0x82:2 | 20 | 0 | 0x82 | 0096BCF0 |
| `auralencalc` | 0x60:4 | 25 | 0 | 0x60 | 00611BD0 |
| `aurarangecalc` | 0x64:4 | 25 | 0 | 0x64 | 00611BD0 |
| `aurastat1` | 0x54:2 | 20 | 0 | 0x54 | 0096C800 |
| `aurastatcalc1` | 0x68:4 | 25 | 0 | 0x68 | 00611BD0 |
| `aurastat2` | 0x56:2 | 20 | 0 | 0x56 | 0096C800 |
| `aurastatcalc2` | 0x6C:4 | 25 | 0 | 0x6C | 00611BD0 |
| `aurastat3` | 0x58:2 | 20 | 0 | 0x58 | 0096C800 |
| `aurastatcalc3` | 0x70:4 | 25 | 0 | 0x70 | 00611BD0 |
| `aurastat4` | 0x5A:2 | 20 | 0 | 0x5A | 0096C800 |
| `aurastatcalc4` | 0x74:4 | 25 | 0 | 0x74 | 00611BD0 |
| `aurastat5` | 0x5C:2 | 20 | 0 | 0x5C | 0096C800 |
| `aurastatcalc5` | 0x78:4 | 25 | 0 | 0x78 | 00611BD0 |
| `aurastat6` | 0x5E:2 | 20 | 0 | 0x5E | 0096C800 |
| `aurastatcalc6` | 0x7C:4 | 25 | 0 | 0x7C | 00611BD0 |
| `auraevent1` | 0x84:2 | 20 | 0 | 0x84 | 0096BCA8 |
| `auraeventfunc1` | 0x8A:2 | 3 | 0 | 0x8A | 0 |
| `auraevent2` | 0x86:2 | 20 | 0 | 0x86 | 0096BCA8 |
| `auraeventfunc2` | 0x8C:2 | 3 | 0 | 0x8C | 0 |
| `auraevent3` | 0x88:2 | 20 | 0 | 0x88 | 0096BCA8 |
| `auraeventfunc3` | 0x8E:2 | 3 | 0 | 0x8E | 0 |
| `auratgtevent` | 0x90:2 | 20 | 0 | 0x90 | 0096BCA8 |
| `auratgteventfunc` | 0x92:2 | 3 | 0 | 0x92 | 0 |
| `passivestate` | 0x94:2 | 20 | 0 | 0x94 | 0096BCF0 |
| `passiveitype` | 0x96:2 | 15 | 0 | 0x96 | 0096C824 |
| `passivestat1` | 0x98:2 | 20 | 0 | 0x98 | 0096C800 |
| `passivecalc1` | 0xA4:4 | 25 | 0 | 0xA4 | 00611BD0 |
| `passivestat2` | 0x9A:2 | 20 | 0 | 0x9A | 0096C800 |
| `passivecalc2` | 0xA8:4 | 25 | 0 | 0xA8 | 00611BD0 |
| `passivestat3` | 0x9C:2 | 20 | 0 | 0x9C | 0096C800 |
| `passivecalc3` | 0xAC:4 | 25 | 0 | 0xAC | 00611BD0 |
| `passivestat4` | 0x9E:2 | 20 | 0 | 0x9E | 0096C800 |
| `passivecalc4` | 0xB0:4 | 25 | 0 | 0xB0 | 00611BD0 |
| `passivestat5` | 0xA0:2 | 20 | 0 | 0xA0 | 0096C800 |
| `passivecalc5` | 0xB4:4 | 25 | 0 | 0xB4 | 00611BD0 |
| `passiveevent` | 0xB8:2 | 20 | 0 | 0xB8 | 0096BCA8 |
| `passiveeventfunc` | 0xBA:2 | 3 | 0 | 0xBA | 0 |
| `summon` | 0xBC:2 | 20 | 0 | 0xBC | EBP-0x8 |
| `pettype` | 0xBE:1 | 21 | 0 | 0xBE | 0096C81C |
| `summode` | 0xBF:1 | 13 | 0 | 0xBF | 0096BC5C |
| `petmax` | 0xC0:4 | 25 | 0 | 0xC0 | 00611BD0 |
| `sumskill1` | 0xC4:2 | 20 | 0 | 0xC4 | 0096C7CC |
| `sumsk1calc` | 0xD0:4 | 25 | 0 | 0xD0 | 00611BD0 |
| `sumskill2` | 0xC6:2 | 20 | 0 | 0xC6 | 0096C7CC |
| `sumsk2calc` | 0xD4:4 | 25 | 0 | 0xD4 | 00611BD0 |
| `sumskill3` | 0xC8:2 | 20 | 0 | 0xC8 | 0096C7CC |
| `sumsk3calc` | 0xD8:4 | 25 | 0 | 0xD8 | 00611BD0 |
| `sumskill4` | 0xCA:2 | 20 | 0 | 0xCA | 0096C7CC |
| `sumsk4calc` | 0xDC:4 | 25 | 0 | 0xDC | 00611BD0 |
| `sumskill5` | 0xCC:2 | 20 | 0 | 0xCC | 0096C7CC |
| `sumsk5calc` | 0xE0:4 | 25 | 0 | 0xE0 | 00611BD0 |
| `sumumod` | 0xE4:2 | 3 | 0 | 0xE4 | 0 |
| `sumoverlay` | 0xE6:2 | 20 | 0 | 0xE6 | 0096C7E8 |
| `cltmissile` | 0xE8:2 | 20 | 0 | 0xE8 | 0096C798 |
| `cltmissilea` | 0xEA:2 | 20 | 0 | 0xEA | 0096C798 |
| `cltmissileb` | 0xEC:2 | 20 | 0 | 0xEC | 0096C798 |
| `cltmissilec` | 0xEE:2 | 20 | 0 | 0xEE | 0096C798 |
| `cltmissiled` | 0xF0:2 | 20 | 0 | 0xF0 | 0096C798 |
| `cltstfunc` | 0xF2:2 | 3 | 0 | 0xF2 | 0 |
| `cltdofunc` | 0xF4:2 | 3 | 0 | 0xF4 | 0 |
| `cltprgfunc1` | 0xF6:2 | 3 | 0 | 0xF6 | 0 |
| `cltprgfunc2` | 0xF8:2 | 3 | 0 | 0xF8 | 0 |
| `cltprgfunc3` | 0xFA:2 | 3 | 0 | 0xFA | 0 |
| `stsuccessonly` | 0x5:1 bit 4 | 26 | 12 | 0x4 | 0 |
| `stsound` | 0xFC:2 | 20 | 0 | 0xFC | 0096BDC8 |
| `stsoundclass` | 0xFE:2 | 20 | 0 | 0xFE | 0096BDC8 |
| `stsounddelay` | 0x5:1 bit 5 | 26 | 13 | 0x4 | 0 |
| `weaponsnd` | 0x5:1 bit 6 | 26 | 14 | 0x4 | 0 |
| `dosound` | 0x100:2 | 20 | 0 | 0x100 | 0096BDC8 |
| `dosound a` | 0x102:2 | 20 | 0 | 0x102 | 0096BDC8 |
| `dosound b` | 0x104:2 | 20 | 0 | 0x104 | 0096BDC8 |
| `tgtsound` | 0x10A:2 | 20 | 0 | 0x10A | 0096BDC8 |
| `tgtoverlay` | 0x108:2 | 20 | 0 | 0x108 | 0096C7E8 |
| `castoverlay` | 0x106:2 | 20 | 0 | 0x106 | 0096C7E8 |
| `cltoverlaya` | 0x110:2 | 20 | 0 | 0x110 | 0096C7E8 |
| `cltoverlayb` | 0x112:2 | 20 | 0 | 0x112 | 0096C7E8 |
| `prgsound` | 0x10E:2 | 20 | 0 | 0x10E | 0096BDC8 |
| `prgoverlay` | 0x10C:2 | 20 | 0 | 0x10C | 0096C7E8 |
| `cltcalc1` | 0x114:4 | 25 | 0 | 0x114 | 00611BD0 |
| `cltcalc2` | 0x118:4 | 25 | 0 | 0x118 | 00611BD0 |
| `cltcalc3` | 0x11C:4 | 25 | 0 | 0x11C | 00611BD0 |
| `warp` | 0x8:1 bit 6 | 26 | 38 | 0x4 | 0 |
| `anim` | 0x10:1 | 13 | 0 | 0x10 | 0096BC64 |
| `seqtrans` | 0x12:1 | 13 | 0 | 0x12 | 0096BC64 |
| `monanim` | 0x11:1 | 13 | 0 | 0x11 | 0096BC5C |
| `seqnum` | 0x13:1 | 4 | 0 | 0x13 | 0 |
| `seqinput` | 0x16:1 | 4 | 0 | 0x16 | 0 |
| `range` | 0x14:1 | 13 | 0 | 0x14 | EBP-0x4 |
| `weapsel` | 0x168:1 | 4 | 0 | 0x168 | 0 |
| `itypea1` | 0x18:2 | 15 | 0 | 0x18 | 0096C824 |
| `itypea2` | 0x1A:2 | 15 | 0 | 0x1A | 0096C824 |
| `itypea3` | 0x1C:2 | 15 | 0 | 0x1C | 0096C824 |
| `etypea1` | 0x24:2 | 15 | 0 | 0x24 | 0096C824 |
| `etypea2` | 0x26:2 | 15 | 0 | 0x26 | 0096C824 |
| `itypeb1` | 0x1E:2 | 15 | 0 | 0x1E | 0096C824 |
| `itypeb2` | 0x20:2 | 15 | 0 | 0x20 | 0096C824 |
| `itypeb3` | 0x22:2 | 15 | 0 | 0x22 | 0096C824 |
| `etypeb1` | 0x28:2 | 15 | 0 | 0x28 | 0096C824 |
| `etypeb2` | 0x2A:2 | 15 | 0 | 0x2A | 0096C824 |
| `maxlvl` | 0x12C:2 | 3 | 0 | 0x12C | 0 |
| `progressive` | 0x4:1 bit 2 | 26 | 2 | 0x4 | 0 |
| `finishing` | 0x4:1 bit 3 | 26 | 3 | 0x4 | 0 |
| `prgstack` | 0x4:1 bit 7 | 26 | 7 | 0x4 | 0 |
| `InTown` | 0x5:1 bit 0 | 26 | 8 | 0x4 | 0 |
| `ResultFlags` | 0x12E:2 | 3 | 0 | 0x12E | 0 |
| `HitFlags` | 0x130:4 | 8 | 0 | 0x130 | 0 |
| `HitClass` | 0x134:4 | 8 | 0 | 0x134 | 0 |
| `Kick` | 0x5:1 bit 1 | 26 | 9 | 0x4 | 0 |
| `passive` | 0x4:1 bit 4 | 26 | 4 | 0x4 | 0 |
| `aura` | 0x4:1 bit 5 | 26 | 5 | 0x4 | 0 |
| `periodic` | 0x4:1 bit 6 | 26 | 6 | 0x4 | 0 |
| `perdelay` | 0x128:4 | 25 | 0 | 0x128 | 00611BD0 |
| `general` | 0x8:1 bit 3 | 26 | 35 | 0x4 | 0 |
| `scroll` | 0x8:1 bit 4 | 26 | 36 | 0x4 | 0 |
| `ItemEffect` | 0x16A:2 | 3 | 0 | 0x16A | 0 |
| `ItemCltEffect` | 0x16C:2 | 3 | 0 | 0x16C | 0 |
| `ItemTgtDo` | 0x7:1 bit 5 | 26 | 29 | 0x4 | 0 |
| `ItemCheckStart` | 0x8:1 bit 1 | 26 | 33 | 0x4 | 0 |
| `ItemCltCheckStart` | 0x8:1 bit 2 | 26 | 34 | 0x4 | 0 |
| `ItemTarget` | 0x120:1 | 4 | 0 | 0x120 | 0 |
| `ItemCastSound` | 0x122:2 | 20 | 0 | 0x122 | 0096BDC8 |
| `ItemCastOverlay` | 0x124:2 | 20 | 0 | 0x124 | 0096C7E8 |
| `InGame` | 0x5:1 bit 2 | 26 | 10 | 0x4 | 0 |
| `lineofsight` | 0x18F:1 | 4 | 0 | 0x18F | 0 |
| `attackrank` | 0x18E:1 | 4 | 0 | 0x18E | 0 |
| `noammo` | 0x6:1 bit 0 | 26 | 16 | 0x4 | 0 |
| `enhanceable` | 0x6:1 bit 1 | 26 | 17 | 0x4 | 0 |
| `durability` | 0x6:1 bit 2 | 26 | 18 | 0x4 | 0 |
| `UseAttackRate` | 0x6:1 bit 3 | 26 | 19 | 0x4 | 0 |
| `SelectProc` | 0x15:1 | 4 | 0 | 0x15 | 0 |
| `TargetableOnly` | 0x6:1 bit 4 | 26 | 20 | 0x4 | 0 |
| `SearchEnemyXY` | 0x6:1 bit 5 | 26 | 21 | 0x4 | 0 |
| `SearchEnemyNear` | 0x6:1 bit 6 | 26 | 22 | 0x4 | 0 |
| `SearchOpenXY` | 0x6:1 bit 7 | 26 | 23 | 0x4 | 0 |
| `TargetCorpse` | 0x7:1 bit 0 | 26 | 24 | 0x4 | 0 |
| `TargetPet` | 0x7:1 bit 1 | 26 | 25 | 0x4 | 0 |
| `TargetAlly` | 0x7:1 bit 2 | 26 | 26 | 0x4 | 0 |
| `TargetItem` | 0x7:1 bit 3 | 26 | 27 | 0x4 | 0 |
| `AttackNoMana` | 0x7:1 bit 4 | 26 | 28 | 0x4 | 0 |
| `leftskill` | 0x7:1 bit 6 | 26 | 30 | 0x4 | 0 |
| `interrupt` | 0x7:1 bit 7 | 26 | 31 | 0x4 | 0 |
| `TgtPlaceCheck` | 0x8:1 bit 0 | 26 | 32 | 0x4 | 0 |
| `repeat` | 0x5:1 bit 3 | 26 | 11 | 0x4 | 0 |
| `skpoints` | 0x170:4 | 25 | 0 | 0x170 | 00611BD0 |
| `reqlevel` | 0x174:2 | 3 | 0 | 0x174 | 0 |
| `reqstr` | 0x176:2 | 3 | 0 | 0x176 | 0 |
| `reqdex` | 0x178:2 | 3 | 0 | 0x178 | 0 |
| `reqint` | 0x17A:2 | 3 | 0 | 0x17A | 0 |
| `reqvit` | 0x17C:2 | 3 | 0 | 0x17C | 0 |
| `reqskill1` | 0x17E:2 | 20 | 0 | 0x17E | 0096C7CC |
| `reqskill2` | 0x180:2 | 20 | 0 | 0x180 | 0096C7CC |
| `reqskill3` | 0x182:2 | 20 | 0 | 0x182 | 0096C7CC |
| `delay` | 0x190:4 | 25 | 0 | 0x190 | 00611BD0 |
| `usemanaondo` | 0x8:1 bit 5 | 26 | 37 | 0x4 | 0 |
| `startmana` | 0x184:2 | 3 | 0 | 0x184 | 0 |
| `minmana` | 0x186:2 | 3 | 0 | 0x186 | 0 |
| `manashift` | 0x188:2 | 3 | 0 | 0x188 | 0 |
| `mana` | 0x18A:2 | 3 | 0 | 0x18A | 0 |
| `lvlmana` | 0x18C:2 | 3 | 0 | 0x18C | 0 |
| `Param1` | 0x148:4 | 2 | 0 | 0x148 | 0 |
| `Param2` | 0x14C:4 | 2 | 0 | 0x14C | 0 |
| `Param3` | 0x150:4 | 2 | 0 | 0x150 | 0 |
| `Param4` | 0x154:4 | 2 | 0 | 0x154 | 0 |
| `Param5` | 0x158:4 | 2 | 0 | 0x158 | 0 |
| `Param6` | 0x15C:4 | 2 | 0 | 0x15C | 0 |
| `Param7` | 0x160:4 | 2 | 0 | 0x160 | 0 |
| `Param8` | 0x164:4 | 2 | 0 | 0x164 | 0 |
| `calc1` | 0x138:4 | 25 | 0 | 0x138 | 00611BD0 |
| `calc2` | 0x13C:4 | 25 | 0 | 0x13C | 00611BD0 |
| `calc3` | 0x140:4 | 25 | 0 | 0x140 | 00611BD0 |
| `calc4` | 0x144:4 | 25 | 0 | 0x144 | 00611BD0 |
| `ToHit` | 0x198:4 | 2 | 0 | 0x198 | 0 |
| `LevToHit` | 0x19C:4 | 2 | 0 | 0x19C | 0 |
| `ToHitCalc` | 0x1A0:4 | 25 | 0 | 0x1A0 | 00611BD0 |
| `HitShift` | 0x1A4:1 | 4 | 0 | 0x1A4 | 0 |
| `SrcDam` | 0x1A5:1 | 4 | 0 | 0x1A5 | 0 |
| `MinDam` | 0x1A8:4 | 2 | 0 | 0x1A8 | 0 |
| `MinLevDam1` | 0x1B0:4 | 2 | 0 | 0x1B0 | 0 |
| `MinLevDam2` | 0x1B4:4 | 2 | 0 | 0x1B4 | 0 |
| `MinLevDam3` | 0x1B8:4 | 2 | 0 | 0x1B8 | 0 |
| `MinLevDam4` | 0x1BC:4 | 2 | 0 | 0x1BC | 0 |
| `MinLevDam5` | 0x1C0:4 | 2 | 0 | 0x1C0 | 0 |
| `MaxDam` | 0x1AC:4 | 2 | 0 | 0x1AC | 0 |
| `MaxLevDam1` | 0x1C4:4 | 2 | 0 | 0x1C4 | 0 |
| `MaxLevDam2` | 0x1C8:4 | 2 | 0 | 0x1C8 | 0 |
| `MaxLevDam3` | 0x1CC:4 | 2 | 0 | 0x1CC | 0 |
| `MaxLevDam4` | 0x1D0:4 | 2 | 0 | 0x1D0 | 0 |
| `MaxLevDam5` | 0x1D4:4 | 2 | 0 | 0x1D4 | 0 |
| `DmgSymPerCalc` | 0x1D8:4 | 25 | 0 | 0x1D8 | 00611BD0 |
| `EType` | 0x1DC:1 | 13 | 0 | 0x1DC | 0096BC4C |
| `EMin` | 0x1E0:4 | 2 | 0 | 0x1E0 | 0 |
| `EMinLev1` | 0x1E8:4 | 2 | 0 | 0x1E8 | 0 |
| `EMinLev2` | 0x1EC:4 | 2 | 0 | 0x1EC | 0 |
| `EMinLev3` | 0x1F0:4 | 2 | 0 | 0x1F0 | 0 |
| `EMinLev4` | 0x1F4:4 | 2 | 0 | 0x1F4 | 0 |
| `EMinLev5` | 0x1F8:4 | 2 | 0 | 0x1F8 | 0 |
| `EMax` | 0x1E4:4 | 2 | 0 | 0x1E4 | 0 |
| `EMaxLev1` | 0x1FC:4 | 2 | 0 | 0x1FC | 0 |
| `EMaxLev2` | 0x200:4 | 2 | 0 | 0x200 | 0 |
| `EMaxLev3` | 0x204:4 | 2 | 0 | 0x204 | 0 |
| `EMaxLev4` | 0x208:4 | 2 | 0 | 0x208 | 0 |
| `EMaxLev5` | 0x20C:4 | 2 | 0 | 0x20C | 0 |
| `EDmgSymPerCalc` | 0x210:4 | 25 | 0 | 0x210 | 00611BD0 |
| `ELen` | 0x214:4 | 2 | 0 | 0x214 | 0 |
| `ELevLen1` | 0x218:4 | 2 | 0 | 0x218 | 0 |
| `ELevLen2` | 0x21C:4 | 2 | 0 | 0x21C | 0 |
| `ELevLen3` | 0x220:4 | 2 | 0 | 0x220 | 0 |
| `ELenSymPerCalc` | 0x224:4 | 25 | 0 | 0x224 | 00611BD0 |
| `restrict` | 0x228:1 | 4 | 0 | 0x228 | 0 |
| `state1` | 0x22A:2 | 20 | 0 | 0x22A | 0096BCF0 |
| `state2` | 0x22C:2 | 20 | 0 | 0x22C | 0096BCF0 |
| `state3` | 0x22E:2 | 20 | 0 | 0x22E | 0096BCF0 |
| `aitype` | 0x230:1 | 4 | 0 | 0x230 | 0 |
| `aibonus` | 0x232:2 | 3 | 0 | 0x232 | 0 |
| `cost mult` | 0x234:4 | 2 | 0 | 0x234 | 0 |
| `cost add` | 0x238:4 | 2 | 0 | 0x238 | 0 |

### sounds

Loader `00659bb0`, schema `EBP-0x28`, call `00659C16`, stride **2** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Sound` | 0x0:2 | 17 | 0 | 0x0 | 0096BDC8 |

### states

Loader `00618100`, schema `EBP-0x580`, call `00618B7D`, stride **60** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `state` | 0x0:2 | 17 | 0 | 0x0 | 0096BCF0 |
| `group` | 0x1E:2 | 3 | 0 | 0x1E | 0 |
| `nosend` | 0x10:1 bit 0 | 26 | 0 | 0x10 | 0 |
| `hide` | 0x10:1 bit 2 | 26 | 2 | 0x10 | 0 |
| `transform` | 0x10:1 bit 3 | 26 | 3 | 0x10 | 0 |
| `aura` | 0x10:1 bit 1 | 26 | 1 | 0x10 | 0 |
| `pgsv` | 0x10:1 bit 4 | 26 | 4 | 0x10 | 0 |
| `active` | 0x10:1 bit 5 | 26 | 5 | 0x10 | 0 |
| `remhit` | 0x10:1 bit 6 | 26 | 6 | 0x10 | 0 |
| `damblue` | 0x10:1 bit 7 | 26 | 7 | 0x10 | 0 |
| `damred` | 0x11:1 bit 0 | 26 | 8 | 0x10 | 0 |
| `attblue` | 0x11:1 bit 1 | 26 | 9 | 0x10 | 0 |
| `attred` | 0x11:1 bit 2 | 26 | 10 | 0x10 | 0 |
| `curse` | 0x11:1 bit 3 | 26 | 11 | 0x10 | 0 |
| `curable` | 0x11:1 bit 4 | 26 | 12 | 0x10 | 0 |
| `plrstaydeath` | 0x11:1 bit 5 | 26 | 13 | 0x10 | 0 |
| `monstaydeath` | 0x11:1 bit 6 | 26 | 14 | 0x10 | 0 |
| `bossstaydeath` | 0x11:1 bit 7 | 26 | 15 | 0x10 | 0 |
| `disguise` | 0x12:1 bit 0 | 26 | 16 | 0x10 | 0 |
| `bossinv` | 0x14:1 bit 5 | 26 | 37 | 0x10 | 0 |
| `meleeonly` | 0x14:1 bit 6 | 26 | 38 | 0x10 | 0 |
| `restrict` | 0x12:1 bit 1 | 26 | 17 | 0x10 | 0 |
| `blue` | 0x12:1 bit 2 | 26 | 18 | 0x10 | 0 |
| `armblue` | 0x12:1 bit 3 | 26 | 19 | 0x10 | 0 |
| `rfblue` | 0x12:1 bit 4 | 26 | 20 | 0x10 | 0 |
| `rcblue` | 0x12:1 bit 5 | 26 | 21 | 0x10 | 0 |
| `rlblue` | 0x12:1 bit 6 | 26 | 22 | 0x10 | 0 |
| `rpblue` | 0x12:1 bit 7 | 26 | 23 | 0x10 | 0 |
| `stambarblue` | 0x13:1 bit 0 | 26 | 24 | 0x10 | 0 |
| `armred` | 0x13:1 bit 1 | 26 | 25 | 0x10 | 0 |
| `rfred` | 0x13:1 bit 2 | 26 | 26 | 0x10 | 0 |
| `rcred` | 0x13:1 bit 3 | 26 | 27 | 0x10 | 0 |
| `rlred` | 0x13:1 bit 4 | 26 | 28 | 0x10 | 0 |
| `rpred` | 0x13:1 bit 5 | 26 | 29 | 0x10 | 0 |
| `exp` | 0x13:1 bit 6 | 26 | 30 | 0x10 | 0 |
| `shatter` | 0x13:1 bit 7 | 26 | 31 | 0x10 | 0 |
| `life` | 0x14:1 bit 0 | 26 | 32 | 0x10 | 0 |
| `udead` | 0x14:1 bit 1 | 26 | 33 | 0x10 | 0 |
| `green` | 0x14:1 bit 2 | 26 | 34 | 0x10 | 0 |
| `nooverlays` | 0x14:1 bit 3 | 26 | 35 | 0x10 | 0 |
| `notondead` | 0x14:1 bit 7 | 26 | 39 | 0x10 | 0 |
| `noclear` | 0x14:1 bit 4 | 26 | 36 | 0x10 | 0 |
| `overlay1` | 0x2:2 | 20 | 0 | 0x2 | 0096C7E8 |
| `overlay2` | 0x4:2 | 20 | 0 | 0x4 | 0096C7E8 |
| `overlay3` | 0x6:2 | 20 | 0 | 0x6 | 0096C7E8 |
| `overlay4` | 0x8:2 | 20 | 0 | 0x8 | 0096C7E8 |
| `pgsvoverlay` | 0xE:2 | 20 | 0 | 0xE | 0096C7E8 |
| `castoverlay` | 0xA:2 | 20 | 0 | 0xA | 0096C7E8 |
| `removerlay` | 0xC:2 | 20 | 0 | 0xC | 0096C7E8 |
| `stat` | 0x18:2 | 20 | 0 | 0x18 | 0096C800 |
| `setfunc` | 0x1A:2 | 3 | 0 | 0x1A | 0 |
| `remfunc` | 0x1C:2 | 3 | 0 | 0x1C | 0 |
| `missile` | 0x3A:2 | 20 | 0 | 0x3A | 0096C798 |
| `skill` | 0x38:2 | 20 | 0 | 0x38 | 0096BCA0 |
| `colorpri` | 0x20:1 | 4 | 0 | 0x20 | 0 |
| `colorshift` | 0x21:1 | 4 | 0 | 0x21 | 0 |
| `light-r` | 0x22:1 | 4 | 0 | 0x22 | 0 |
| `light-g` | 0x23:1 | 4 | 0 | 0x23 | 0 |
| `light-b` | 0x24:1 | 4 | 0 | 0x24 | 0 |
| `onsound` | 0x26:2 | 20 | 0 | 0x26 | 0096BDC8 |
| `offsound` | 0x28:2 | 20 | 0 | 0x28 | 0096BDC8 |
| `itemtype` | 0x2A:2 | 15 | 0 | 0x2A | 0096C824 |
| `itemtrans` | 0x2C:1 | 13 | 0 | 0x2C | 0096C5E4 |
| `gfxtype` | 0x2D:1 | 4 | 0 | 0x2D | 0 |
| `gfxclass` | 0x2E:2 | 3 | 0 | 0x2E | 0 |
| `cltevent` | 0x30:2 | 20 | 0 | 0x30 | 0096BCA8 |
| `clteventfunc` | 0x32:2 | 3 | 0 | 0x32 | 0 |
| `cltactivefunc` | 0x34:2 | 3 | 0 | 0x34 | 0 |
| `srvactivefunc` | 0x36:2 | 3 | 0 | 0x36 | 0 |

### superuniques

Loader `006552e0`, schema `EBP-0x1A4`, call `006555F3`, stride **52** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Superunique` | 0x0:2 | 17 | 0 | 0x0 | 0096C708 |
| `Name` | 0x2:2 | 22 | 0 | 0x2 | 006117B0 |
| `Class` | 0x4:4 | 19 | 0 | 0x4 | 0096C6AC |
| `hcIdx` | 0x8:4 | 2 | 0 | 0x8 | 0 |
| `MonSound` | 0x18:4 | 19 | 0 | 0x18 | 0096C6B8 |
| `Mod1` | 0xC:4 | 2 | 0 | 0xC | 0 |
| `Mod2` | 0x10:4 | 2 | 0 | 0x10 | 0 |
| `Mod3` | 0x14:4 | 2 | 0 | 0x14 | 0 |
| `MinGrp` | 0x1C:4 | 2 | 0 | 0x1C | 0 |
| `MaxGrp` | 0x20:4 | 2 | 0 | 0x20 | 0 |
| `AutoPos` | 0x24:1 | 4 | 0 | 0x24 | 0 |
| `EClass` | 0x25:1 | 4 | 0 | 0x25 | 0 |
| `Stacks` | 0x26:1 | 4 | 0 | 0x26 | 0 |
| `Replaceable` | 0x27:1 | 4 | 0 | 0x27 | 0 |
| `Utrans` | 0x28:1 | 4 | 0 | 0x28 | 0 |
| `Utrans(N)` | 0x29:1 | 4 | 0 | 0x29 | 0 |
| `Utrans(H)` | 0x2A:1 | 4 | 0 | 0x2A | 0 |
| `TC` | 0x2C:2 | 20 | 0 | 0x2C | 0096C5E8 |
| `TC(N)` | 0x2E:2 | 20 | 0 | 0x2E | 0096C5E8 |
| `TC(H)` | 0x30:2 | 20 | 0 | 0x30 | 0096C5E8 |

### uniqueappellation

Loader `0065a400`, schema `EBP-0x28`, call `0065A51C`, stride **2** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Name` | 0x0:2 | 22 | 0 | 0x0 | 006117B0 |

### uniqueitems

Loader `006342b0`, schema `EBP-0x55C`, call `00634CEA`, stride **332** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `index` | 0x2:32 | 1 | 31 | 0x2 | 0 |
| `version` | 0x24:2 | 3 | 0 | 0x24 | 0 |
| `enabled` | 0x2C:1 bit 0 | 26 | 0 | 0x2C | 0 |
| `ladder` | 0x2C:1 bit 3 | 26 | 3 | 0x2C | 0 |
| `code` | 0x28:4 | 9 | 0 | 0x28 | 0 |
| `rarity` | 0x30:2 | 3 | 0 | 0x30 | 0 |
| `lvl` | 0x34:2 | 3 | 0 | 0x34 | 0 |
| `lvl req` | 0x36:2 | 3 | 0 | 0x36 | 0 |
| `nolimit` | 0x2C:1 bit 1 | 26 | 1 | 0x2C | 0 |
| `carry1` | 0x2C:1 bit 2 | 26 | 2 | 0x2C | 0 |
| `chrtransform` | 0x38:1 | 13 | 0 | 0x38 | 0096C5E4 |
| `invtransform` | 0x39:1 | 13 | 0 | 0x39 | 0096C5E4 |
| `flippyfile` | 0x3A:32 | 1 | 31 | 0x3A | 0 |
| `invfile` | 0x5A:32 | 1 | 31 | 0x5A | 0 |
| `cost mult` | 0x7C:4 | 2 | 0 | 0x7C | 0 |
| `cost add` | 0x80:4 | 2 | 0 | 0x80 | 0 |
| `dropsound` | 0x84:2 | 20 | 0 | 0x84 | 0096BDC8 |
| `dropsfxframe` | 0x88:1 | 4 | 0 | 0x88 | 0 |
| `usesound` | 0x86:2 | 20 | 0 | 0x86 | 0096BDC8 |
| `prop1` | 0x8C:4 | 19 | 0 | 0x8C | 0096BCD8 |
| `par1` | 0x90:4 | 25 | 0 | 0x90 | 006336A0 |
| `min1` | 0x94:4 | 2 | 0 | 0x94 | 0 |
| `max1` | 0x98:4 | 2 | 0 | 0x98 | 0 |
| `prop2` | 0x9C:4 | 19 | 0 | 0x9C | 0096BCD8 |
| `par2` | 0xA0:4 | 25 | 0 | 0xA0 | 006336A0 |
| `min2` | 0xA4:4 | 2 | 0 | 0xA4 | 0 |
| `max2` | 0xA8:4 | 2 | 0 | 0xA8 | 0 |
| `prop3` | 0xAC:4 | 19 | 0 | 0xAC | 0096BCD8 |
| `par3` | 0xB0:4 | 25 | 0 | 0xB0 | 006336A0 |
| `min3` | 0xB4:4 | 2 | 0 | 0xB4 | 0 |
| `max3` | 0xB8:4 | 2 | 0 | 0xB8 | 0 |
| `prop4` | 0xBC:4 | 19 | 0 | 0xBC | 0096BCD8 |
| `par4` | 0xC0:4 | 25 | 0 | 0xC0 | 006336A0 |
| `min4` | 0xC4:4 | 2 | 0 | 0xC4 | 0 |
| `max4` | 0xC8:4 | 2 | 0 | 0xC8 | 0 |
| `prop5` | 0xCC:4 | 19 | 0 | 0xCC | 0096BCD8 |
| `par5` | 0xD0:4 | 25 | 0 | 0xD0 | 006336A0 |
| `min5` | 0xD4:4 | 2 | 0 | 0xD4 | 0 |
| `max5` | 0xD8:4 | 2 | 0 | 0xD8 | 0 |
| `prop6` | 0xDC:4 | 19 | 0 | 0xDC | 0096BCD8 |
| `par6` | 0xE0:4 | 25 | 0 | 0xE0 | 006336A0 |
| `min6` | 0xE4:4 | 2 | 0 | 0xE4 | 0 |
| `max6` | 0xE8:4 | 2 | 0 | 0xE8 | 0 |
| `prop7` | 0xEC:4 | 19 | 0 | 0xEC | 0096BCD8 |
| `par7` | 0xF0:4 | 25 | 0 | 0xF0 | 006336A0 |
| `min7` | 0xF4:4 | 2 | 0 | 0xF4 | 0 |
| `max7` | 0xF8:4 | 2 | 0 | 0xF8 | 0 |
| `prop8` | 0xFC:4 | 19 | 0 | 0xFC | 0096BCD8 |
| `par8` | 0x100:4 | 25 | 0 | 0x100 | 006336A0 |
| `min8` | 0x104:4 | 2 | 0 | 0x104 | 0 |
| `max8` | 0x108:4 | 2 | 0 | 0x108 | 0 |
| `prop9` | 0x10C:4 | 19 | 0 | 0x10C | 0096BCD8 |
| `par9` | 0x110:4 | 25 | 0 | 0x110 | 006336A0 |
| `min9` | 0x114:4 | 2 | 0 | 0x114 | 0 |
| `max9` | 0x118:4 | 2 | 0 | 0x118 | 0 |
| `prop10` | 0x11C:4 | 19 | 0 | 0x11C | 0096BCD8 |
| `par10` | 0x120:4 | 25 | 0 | 0x120 | 006336A0 |
| `min10` | 0x124:4 | 2 | 0 | 0x124 | 0 |
| `max10` | 0x128:4 | 2 | 0 | 0x128 | 0 |
| `prop11` | 0x12C:4 | 19 | 0 | 0x12C | 0096BCD8 |
| `par11` | 0x130:4 | 25 | 0 | 0x130 | 006336A0 |
| `min11` | 0x134:4 | 2 | 0 | 0x134 | 0 |
| `max11` | 0x138:4 | 2 | 0 | 0x138 | 0 |
| `prop12` | 0x13C:4 | 19 | 0 | 0x13C | 0096BCD8 |
| `par12` | 0x140:4 | 25 | 0 | 0x140 | 006336A0 |
| `min12` | 0x144:4 | 2 | 0 | 0x144 | 0 |
| `max12` | 0x148:4 | 2 | 0 | 0x148 | 0 |

### uniqueprefix

Loader `0065a400`, schema `EBP-0x28`, call `0065A492`, stride **2** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Name` | 0x0:2 | 22 | 0 | 0x0 | 006117B0 |

### uniquesuffix

Loader `0065a400`, schema `EBP-0x28`, call `0065A4D7`, stride **2** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Name` | 0x0:2 | 22 | 0 | 0x0 | 006117B0 |

### uniquetitle

Loader `0065a400`, schema `EBP-0x28`, call `0065A44D`, stride **2** bytes.

| Column | Destination | Type | Aux | Offset slot | Link/callback |
|---|---|---:|---:|---|---|
| `Name` | 0x0:2 | 22 | 0 | 0x0 | 006117B0 |

### weapons

Loader `006315d0`, schema `EBP-0xF34`, call `00633357`, stride **424** bytes.

Exactly the same ordered 193 descriptors as [armor](#armor), using the same stack array in the same loader.
