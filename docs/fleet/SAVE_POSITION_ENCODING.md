# SAVE_POSITION_ENCODING — the d2s position truth, its measured gameplay
# consequence, and the writer-change proposal

Status: 2026-10-11, impl-savepos (wave 44). **The v96 d2s format encodes NO
walked position — not in ours, not in retail.** The position state the
1.14b/1.14d save carries is the ACT (3 bytes at 0x0A8, bits 0–2) plus the
quest act-travel/waypoint/NPC state; a "tile x/y" field does not exist in
the documented v96 (or even v92) header. The probe pair proves the
gameplay consequence end-to-end: a hero saved deep in the Blood Moor
(automap "Blood Moor v1.14s EXPANSION" at save time) reloads at the
Rogue Encampment camp fire (automap "Rogue Encampment v1.14s
EXPANSION" at load time) — which is RETAIL single-player behavior, not a
writer defect. The impl-actexit save-surface bound and the
INTEGRATION_STATE "RESTORED (core)" caveat therefore resolve as
**retail-accurate**: reload-to-act-town-entry is what 1.14b/d itself does.

## 1. The format truth (version 96 = 1.10–1.14d)

Sources (public, facts-only; URLs + commits recorded per lane rules):

- `docs/reversing/D2S.md` — this tree's own v96 format note (cites
  krisives/d2s-format + dschu012/d2s; pinned by synthetic tests).
- krisives/d2s-format,
  https://github.com/krisives/d2s-format/blob/master/README.md @
  `ab63360` (2024-08-25): v96 header table — class @40 (0x28), level @43
  (0x2B), last-played @48 (0x30), hotkeys @56 (0x38, 64 B = 16× u32,
  0xFFFF = unassigned), difficulty @168 (0xA8, 3 B), map id @171 (0xAB),
  merc fields 177–187 (0xB1–0xBE), quests @335 (0x14F), waypoints @633
  (0x279), NPC @714 (0x2CA). **No position/tile field.**
- nokka/d2s README ("Binary layout"),
  https://github.com/nokka/d2s/blob/master/README.md @ `426ae71`
  (2022-03-08): same offsets; quests documented as also carrying "data
  about act traveling"; per-block act-travel shorts at +14/+30/+46/+62.
- Trevin's "Diablo II v1.09 File Format" (covers format **version 92**),
  https://user.xmission.com/~trevin/DiabloIIv1.09_File_Format.shtml
  (updated 2004-04-02): header byte 52 (0x34) = "unknown", 191–334 =
  "unknown"; difficulty bytes @168 = bits "Active / unknown / Which Act
  the character is in (0–4)"; map id @171 "corresponds with one of the
  longwords found in the character.map file". **No position field even in
  v92.**

The position-relevant v96 fields (offsets, widths):

| Offset | Width | Content | Re-entry relevance |
|-------:|------:|---------|--------------------|
| 0x024  | 1 | status (bit5 expansion, bit2 hardcore, bit3 died) | list UI |
| 0x028  | 1 | class; 0x02B level 1 | list UI |
| 0x030  | 4 | `time()` at last save (the impl-actexit "0x30" field) | none |
| 0x0A8  | 3 | per-difficulty: bits 0–2 **act**, bit 7 active | **THE act restore** — selects which act's town the hero re-enters |
| 0x0AB  | 4 | map id (per-game random seed; pairs with the `.map` sidecar) | map recreation |
| 0x0B1–0x0BE | 14 | merc dead / seed / name id / type / xp | merc re-entry |
| 0x14F  | 10 | quest tag `"Woo!"` + u32 6 + u16 298 | — |
| 0x159 + 96·d | 96 | quest block per difficulty d: intro shorts at +0/+16/+32/+48; **act-travel shorts at +14 (→act II), +30 (→III), +46 (→IV), +56 (→V, exp)**; quest shorts between | act-travel bits gate the caravan/ship re-entry paths |
| 0x279  | 8 | waypoint tag `"WS"` + u32 1 + u16 80 | — |
| 0x281 + 24·d | 24 | per difficulty: u16 0x0102 + **5 B waypoint bit-mask** (bits 0–8 act I … 30–38 act V) + 17 B unknown | waypoint availability on reload |
| 0x2C9  | 1 | waypoint trailer (0x01 in stock saves) | — |
| 0x2CA  | 51 | NPC record `"w4"` + 49 B (introductions/greetings) | NPC greeting state |

**The headline: there is no tile x/y anywhere.** The recurring folklore
"d2s stores tile x/y at 0x40/0x42" is refuted concretely by the bytes:
0x38..0x77 are the 16 hotkey u32s; in EVERY save examined on this tree,
0x40/0x42 read `FF FF 00 00` — the 3rd/4th unassigned-hotkey sentinel
`0x0000FFFF` — regardless of where the hero stood when the save was
written. Retail single-player semantics follow from the format: a loaded
save re-enters at the saved ACT's town entry point; walked position is
intentionally not persisted (that is why the waypoint network exists).

## 2. Reference saves on this tree (read-only; none retail-written)

Honest caveat first: **no retail-Blizzard-written .d2s exists on this
tree.** All fixtures are runtime-written (the w24 initial-save lineage;
w28's note seals them as "the exact w24 state4/state6 980-byte SaveHero
files"). They are nonetheless retail-SHAPED (they carry the tags, layout
and checksum the retail format defines) and are the byte evidence cited
here. A save written by retail 1.14b/d on a real host remains the named
follow-up (§7).

Fixtures read (never modified):

- `build/w28-real-save/run-{c8_wgsgp,i3x9y4s1,l40zwsdy}/{first,second}.d2s`
  — 980 B each; `first` is byte-identical (sha256 `be543a0e…`) across all
  three run dirs; `second` differs only in checksum + timestamp + 8
  per-item bytes (same signature as below). Name `SaveHero`, status 0x20,
  ver 96.
- `build/w24-initial-save/run-zuw3jddl/private/{0,1,2}.d2s` — the
  335-byte initial-save envelope (ver 96, status 0x21, timestamp at BOTH
  0x2C and 0x30, body terminates exactly before the quest section).
- `build/w51-save-reload/run{1,2}/saves-before/WFortyNineAsh.d2s` —
  335-byte initial envelope (sha `d8cb3989…`).
- `build/w15-save-fixture/xcheck-r1/{synthetic,corrupted}.d2s` — lane
  synthetic fixtures, not game output.

Byte readings at the position-relevant offsets (980-byte saves): 0xA8 =
`80 00 00` (act 0 = Act I, Normal active); quest travel shorts all
`00 00`; waypoint bits byte = 0x01 (bit0 = Rogue Encampment — the
retail rule "first waypoint of the act is active on entry"); NPC block
zero; 0x34 = `FF FF FF FF`; hotkeys all `0x0000FFFF`.

**The measured writer delta across positions** — cmp of three
runtime-written saves made at three different hero positions (stage-1
spawn `7ce11f3e…`, actexit bridge-head `94214825…`/seed11, Blood Moor
`08445b3b…` = our run1):

| Bytes (file offsets) | Delta | Meaning |
|---|---|---|
| 0x0C–0x0F | 4 B | checksum (rolling, §3) |
| 0x30–0x31 | 2 B | last-played `time()` low bytes |
| 0x34A, 0x358, 0x366, 0x374, 0x382, 0x390, 0x39E, 0x3B5 | 8 B, 0x20→0x00 | per-item bytes in the `"JM"` body (pitch 14 = the simple-item record stride; per-item state bits — position-irrelevant) |

Nothing else. The walked position (spawn tile → bridge head → mid-moor)
leaves NO trace in the save — exactly what §1 predicts for a
retail-shaped v96 writer.

## 3. Our writer's actual output layout (read-only citations)

- `runtime/src/d2s.c` — the save-format library. `write_header()` at
  line 1052 emits the header field-by-field (magic, version, size,
  checksum, active weapon, name, status, progression, class, level,
  unknown_2c, **timestamp @0x30**, unknown_34, hotkeys @0x38 (64),
  mouse buttons, menu appearance @0x88, **difficulty @0xA8 (3)**, map id
  @0xAB, merc @0xB1–0xBE, unknown_bf (144), quests @0x14F, waypoints
  @0x279, trailer @0x2C9, NPC @0x2CA); unknown/padding bytes are
  preserved verbatim so a parse→save cycle is byte-exact.
  `d2r_d2s_save()` at line 1364 (+ `d2r_d2s_measure()`); checksum
  `d2r_d2s_fix_checksum()` at line 71 (rotl32(sum,1)+byte over the whole
  file with 0x0C–0x0F zeroed, stored LE at 0x0C).
- `runtime/include/d2r/d2s.h` — `d2r_d2s_header` at line 139: **the
  struct has no position field at all** (offsets constants at lines
  62–68); position cannot be encoded without a change.
- `runtime/src/d2s_initial.c` — the 335-byte initial-save envelope
  inspector/writer shape (header truncated at 0x14F).
- The in-game 980-byte writer is the lifted guest save path
  (corpus-sealed; no source on this tree). Its layout is measured from
  its artifacts: the §2 delta table + the run1 sandbox output
  (`build/impl-savepos/run1/sandbox/entry/Diablo II/Save/`): d2s 980 B
  (rewritten at SAVE AND EXIT, with .ma0 5300 B), .key 1142 B and .map
  24 B sidecars carried from the load.

## 4. The measured consequence (probe pair, 2 of ≤4 boots)

Machine idle-checked before each boot (load ≤0.9 on 10 cores). Fresh
workdirs; seeds under `build/impl-savepos/`; nothing written into
`build/impl-walkfix/` or `build/impl-actexit/` (sources copied OUT of
them read-only).

- **run1 — the crossing, walked from a FRESH stage-1 seed.**
  `metadata/boot/single-player-walkfix-route.txt` VERBATIM; seed =
  fresh copy of the stage-1 save-at-spawn artifacts
  (`build/impl-actexit/stage1/sandbox/.../FleetHero.d2s` sha
  `7ce11f3e…` + sidecars) into `build/impl-savepos/seed1/`; workdir
  `build/impl-savepos/run1/` (--timeout 260, the script's own budget).
  All 30 shots to presents=3414 (the proven blocked/rc=4 watchdog end
  state). Shot 25 automap: **"Blood Moor v1.14s EXPANSION"** (PNG:
  `build/impl-savepos/png1/25-route-20-automap-after.png`); the
  in-world ESC → SAVE AND EXIT completed (shots 27–29) and rewrote the
  sandbox d2s → sha `08445b3b…`. The save was made with the hero deep
  in the moor, 2 level-widths from the camp.
- **run2 — reload THAT save, shoot the spawn.** New data-only script
  `metadata/boot/single-player-savepos-load.txt` (the proven
  single-player-load.txt prefix verbatim + spawn automap label shots +
  the aliveness walk tail). Seed2 = run1's post-save d2s (+ sidecars)
  copied plain into `build/impl-savepos/seed2/files/Diablo II/Save/`.
  Workdir `build/impl-savepos/run2/` (--timeout 120). Evidence: the
  guest enumerated `\Diablo II\Save\*.d2s` and opened FleetHero.d2s
  GENERIC_READ (entry.paths.txt lines 345/363) — the save was read, not
  ignored; the d2s stayed **byte-identical** through the reload (cmp
  clean, matching impl-reload's byte-preserving result). Shot 05
  (`world-later`) + shot 06 automap
  (`build/impl-savepos/png2/06-spawn-01-automap.png`): the hero stands
  at the **camp fire** (Warriv/Charsi/Gheed/Kashya in frame) and the
  automap label reads **"Rogue Encampment v1.14s EXPANSION"**. The
  aliveness walk (shot 08) moves the hero and pulls Warriv's greeting
  dialog ("Greetings, stranger…") — a live, interactive session at the
  camp spawn.

**Verdict: the hypothesis is CONFIRMED — and upgraded.** Reload of the
Blood-Moor-side save spawns at the act-start camp spawn; per §1 this is
not a gap in our writer but the retail format and retail behavior
(act bytes = Act I ⇒ re-enter at the Act I town). What the byte-level
save transition proof can show is therefore bounded exactly as
impl-actexit suspected, and the runtime's visible save/reload behavior
is already retail-accurate for the out-of-town case.

## 5. The precise delta (writer vs format)

For position: **NONE** — our writer is as (non-)encoding as retail v96.
Deltas that WILL matter at the act-travel milestone (proposals only; no
edits made):

1. 0x0A8 act bits (bits 0–2) must be updated on act travel; today every
   save carries `80 00 00` (correct only while the hero is in Act I).
2. The quest act-travel shorts (block+14/+30/+46/+56) and the waypoint
   mask (0x281+24·d) are the retail fields the integr-W waypoint chain
   and the act I → act II travel will populate.

## 6. PROPOSALS — encoding act+position on save-and-exit (no runtime
edits made; boot/gameplay sovereignty; root alone commits code)

- **P0 — parity (recommended default): no writer change.** Document
  reload-to-act-town-entry as retail behavior; keep the d2s byte-shape
  sacred. The §5 items are act-travel work, not position work.
- **P1 — beyond-retail position, zero d2s divergence (minimal writer
  change if QoL is wanted): a sidecar file.** The save-and-exit path
  already maintains sidecars next to the d2s (.key/.ma0/.map). Add
  `<name>.pos`: magic `'P','O','S','1'` + u16 tile x + u16 tile y + u8
  act + u8 difficulty + u32 d2s timestamp (a stale-detector keyed to
  the d2s 0x30 stamp). Written at save-and-exit; the load path consults
  it only when present, magic-matched and stamp-matched, else falls
  back to the retail act-town entry. The d2s stays retail-shaped: no
  checksum interaction, no size change, no unknown-byte risk. Delete
  policy mirrors the d2s (rename/delete together).
- **P2 — in-format encoding (NOT recommended while retail loader
  compatibility is a goal): spare bytes in the header.** `unknown_bf`
  (144 B at 0x0BF, all-zero in every observed save) or `unknown_34`
  (4 B at 0x34, 0xFFFFFFFF). Layout sketch: `unknown_bf[0..3]` =
  `'P','S','P','1'`, `[4..7]` = tile x/y u16 LE, `[8]` act, `[9]`
  difficulty; checksum recomputed by the existing
  `d2r_d2s_fix_checksum()`; size field unchanged. Risk: retail loaders
  are believed to ignore unknown bytes (they must read older formats),
  but that tolerance is UNVERIFIED on this tree — there is no
  retail-host test here — and a divergence would silently poison every
  save the project hands to real 1.14b/d code. If ever chosen, gate it
  behind a boot-probe pairing with a retail-written reference save (§7).

## 7. Verification and NEXT

- Files: `docs/fleet/SAVE_POSITION_ENCODING.md` (this doc, new);
  `metadata/boot/single-player-savepos-load.txt` (new, data-only);
  `build/impl-savepos/{seed1,seed2,run1,run2,png1,png2,*.console.log}`
  (run artifacts + PNG conversions of the decisive shots). No other
  tree changes; no git commands; no Blizzard bytes written; reference
  saves read-only.
- `make poc test runtime` re-run green at lane end (§ report);
  `tools/repo_guard.py` clean.
- NEXT:
  1. A retail-written 1.14b/d reference save (from a real Windows host
     or a trusted corpus) byte-compared at 0x0A8/0x14F/0x279 — closes
     the last assumption in §2 (all current fixtures are runtime-
     written).
  2. The act bytes at 0x0A8 + quest travel shorts become acceptance
     criteria for the act-travel milestone (integr-W chain): after an
     act I → act II travel, the save must read `81 00 00`-grade act
     bits (Normal active, act 1) and the travel short at quest block
     +14.
  3. If beyond-retail position persistence is ever chartered: P1
     (sidecar) is the minimal, zero-divergence shape (§6).

## Status

LANDED 2026-10-11: format truth pinned from four sources; 980-byte
writer delta measured = checksum + timestamp + 8 item bytes only; probe
pair ×2 boots confirms camp-spawn reload = retail behavior; proposals
P0/P1/P2 recorded; no runtime source edits.
