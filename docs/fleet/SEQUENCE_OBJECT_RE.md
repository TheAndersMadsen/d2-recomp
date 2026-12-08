# SEQUENCE_OBJECT_RE — the unit+0x30 script row: third event buffer (wave 44, bench #55)

Status: DONE 2026-10-09. Suite: `tests/glm_wave2/sequence_object_re_test.py` (stdlib;
mirror tier never skips; real tier SKIPs without the sandbox). Method: Ghidra over the
reflinked 1.14d sandbox (sha `631066c1649c…adaaf`) + stdlib PE byte pins, rerun x2
identical (evidence.json digest). Successor to COF_FIRING_PATH_RE.md (its proposal #3
named this buffer); the record-path verdict is extended, not contradicted.

## The 6-byte script row — monseq.bin layout / compiled player tables

`{u16 sequence_id @+0 | u8 mode @+2 | u8 frame @+3 | u8 dir @+4 | u8 event @+5}` —
one row PER GAME TICK: a scripted (mode,frame,dir,event) timeline, not a per-frame
event list. Reader outs (FUN_00663410): +2 -> unit+0x40 (per-tick anim mode, obs 7/8
= S1/S2-class), +3 -> unit+0x44 = v<<8 (frame-in-mode), +4 -> dir out (unused at the
0x621210 call site), +5 -> unit+0x4e LATCH (event code, 1..4 domain, obs 1/3). The +5
event reader (FUN_006634c0) is `sar 8, lea x3, movzx [x*2+5]` at 0x6634d3
(`8b450cc1f8088d14400fb6445105`).

## Producer chain (where the rows come from)

- Monsters: the `monseq` TXT -> .bin via FUN_006122f0 (rowsize 6, `PUSH 6` @0x659d0e,
  DataTbls.cpp); column names at 0x6ed51c("monseq") and 0x6ed530/0x6ed528/0x6ed524/
  0x6e6444, offsets 0(+0x11 str)/2/3/4/5 built at 0x659c7b..0x659cdd. FUN_00659c60
  (MonsterTbls.cpp, assert 0xcc3) groups rows by the +0 u16 into DAT_0096c7b4[idx*0xc]
  = {first_row, n, n}; DAT_0096c7b8 = max(id)+1; FUN_00659e30 bounds-checks idx*0xc.
- Players: 15 COMPILED-IN descriptor tables at [0x7483b8+i*4] (read at 0x663341
  `8b 3c bd b8 83 74 00`; i = byte +0x13 of the record FUN_00620250/FUN_006439a0
  return, i.e. *(*(unit+0xa8)+0x10)); entries are {rows_ptr, n, n}. Rows are static
  .data (0x746708 = 13-row script, event 1 @tick 8; 0x7467b0 = 18 rows cycling modes
  7/8 with events 3/1); four tables share one script; NO code writes these bytes.
- Slot lookup: picker FUN_00663310 -> player slot = FUN_006632c0 matching the composite
  query FUN_0064f380(unit, *(unit+0x60)) (Composit.cpp) against 14 keys at 0x748418 —
  (0,3,6,2,5,1,7,4,8..13) -> 0..13, -1 = fatal assert. Monster index = FUN_00643d00
  (record short 0 == 199 -> none; else an 8-entry game-ctx map at ctx+0x170).

## Consumer chain (bind -> tick -> latch)

1. Bind gate: anim mode == 0x12 (player) / 0xe (monster) at init FUN_005533d0
   (SUnit.cpp; cites 0x553402 `83 7e 10 12`, 0x553410 `83 7e 10 0e`) or mode-set
   FUN_00624390 (Units.cpp), AND the probe FUN_006633b0 (FUN_006633d0/FUN_006633f0
   read count/frames from the descriptor) returns rows. FUN_00621260 sets
   unit+0x30=rows, +0x34=count<<8, +0x38=0, +0x3c=0x100, +0x48=count<<8, +0xc4 |= 0x4000.
   Probe zero -> the pointer stays 0: record path.
2. Per-tick FUN_00623e00 else-branch: +0x38 += +0x3c (wrap at +0x34), +0x48 counts
   down, then FUN_00621210 calls the row query with (obj, t_new, t_old): mode/frame/
   dir from row[t_new>>8]; the event is the row's own +5 when t_new==t_old (bind
   time), else the LAST NONZERO +5 over the crossed ticks (t_old>>8, t_new>>8].
   Stores: 0x621251 `89 46 40` (mode), 0x621254 `88 56 4e` (latch); a mode change
   re-arms the script-active flag (call site 0x623e38 inside the tick fn).
3. Latch consumers are SHARED with the record path: unit+0x4e, codes 1..4
   (FUN_00463390/FUN_005a8670/FUN_005dc920 per COF_FIRING_PATH_RE). The client queue
   (FUN_005539b0/00553b10/00553c70/00553dc0) and next-event FUN_005cdd30 branch on
   the script pointer: script -> the +5 reader, else record[f+0x10]; same
   FUN_005417d0 queue, same switch.

## Consistency + scope

The record verdict stands: on the sequence branch the AnimData events row is never
read, and on the record branch the script rows are never read (mutual exclusion
pinned behaviorally in the suite); the COF keyframe row is never read anywhere. One
latch byte, identical code semantics. This path runs ONLY in the sequence anim modes
(player 0x12 / monster 0xe) when a script exists for the unit's slot — the trigger
corpus (A1/A2/S1-S4) never binds it, so that lane's honest negative stands; SQ
scripts supply the observed codes 1/3, and 0x04's home remains elsewhere. Boot-lane
differential: patch a script +5 byte, the SQ hit moves, record untouched.
