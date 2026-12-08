# glm2-sequence-object-re — final report (wave 44, bench #55)

## FILES

- tests/glm_wave2/sequence_object_re_test.py (NEW; 12 stdlib unittests in
  two tiers: rule-mirror tier never skips — FUN_00663410/FUN_006634c0 row
  query + last-nonzero scan, the FUN_00623e00 seq branch + FUN_00621210
  stores, the FUN_005533d0/FUN_00624390/FUN_00621260 bind gate, the
  FUN_00659c60 monseq grouping loop, buffer mutual-exclusion property,
  doc pins; real tier SKIPs without the sandbox Game.exe and re-verifies
  18 byte pins through a stdlib PE RVA walker, rerun-stability x2 via
  evidence.json digest).
- docs/fleet/SEQUENCE_OBJECT_RE.md (NEW; 65 lines, every pinned token
  enforced once-only by the suite).
- docs/fleet/status/glm2-sequence-object-re.md (NEW).
- docs/fleet/outbox/glm2-sequence-object-re.md (this file).
- build/glm2-sequence-object-re/ (gitignored): reflinked sandbox Game.exe
  (sha256 631066c1649c…adaaf verified pre-import and by the suite),
  evidence.json + x2 digest identity. No shared/runtime/Makefile files
  touched; no git writes; priv/ read-only; no Blizzard bytes in tracked
  files (row bytes pinned by sha256 digest only).

## VERIFY

    $ timeout 600 python3 tests/glm_wave2/sequence_object_re_test.py
    Ran 12 tests in 0.007s
    OK                                   (x3 runs; run 2+ exercise the
                                          evidence-digest rerun check)

    $ timeout 1800 make poc test runtime ; echo exit=$?     # exit=0
    $ python3 tools/repo_guard.py tree
    repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

## STATUS

done — the third event buffer is CLOSED at the code level:

**The unit+0x30 sequence object is a MONSEQ script: 6 bytes per game
tick, {u16 sequence_id | u8 mode | u8 frame | u8 dir | u8 event}.**

1. Layout (instruction-cited): FUN_00663410 reads row[t>>8]: +2 mode ->
   unit+0x40, +3 frame<<8 -> unit+0x44, +4 dir (dead at the 0x621210
   call), +5 event -> unit+0x4e (the SAME latch byte the AnimData record
   path uses). FUN_006634c0 (+5 only) is `sar 8, lea x3, movzx [x*2+5]`
   at 0x6634d3 — the 6-stride shape the predecessor named.
2. Producers: monsters — `monseq` TXT/BIN via FUN_006122f0 (rowsize 6,
   `PUSH 6` @0x659d0e; column names sequence/mode/frame/dir/event at
   offsets 0(+0x11 str)/2/3/4/5), grouped by FUN_00659c60 (MonsterTbls.cpp)
   into 12-byte descriptors DAT_0096c7b4[idx*0xc] = {first_row, n, n}.
   Players — 15 compiled-in descriptor tables at [0x7483b8+i*4] (read at
   0x663341), rows are static .data (0x746708 = 13-row script with event
   1 @tick 8; 0x7467b0 = 18 rows cycling modes 7/8, events 3/1); four
   tables share one script; zero code writers.
3. Selection: player slot = FUN_006632c0 maps the composite query
   FUN_0064f380(unit, *(unit+0x60)) (Composit.cpp) through the 14-key
   table at 0x748418 (permutation 0,3,6,2,5,1,7,4 then identity 8..13);
   -1 = fatal assert. Monster index = FUN_00643d00 (record short 0 == 199
   -> none; else an 8-entry game-ctx map).
4. Bind: only when anim mode == 0x12 (player) / 0xe (monster) at init
   FUN_005533d0 (SUnit.cpp; 0x553402 `83 7e 10 12` / 0x553410
   `83 7e 10 0e`) or mode-set FUN_00624390 (Units.cpp), AND the probe
   FUN_006633b0 returns rows; FUN_00621260 sets unit+0x30/+0x34/
   +0x38/+0x3c/+0x48 and +0xc4 |= 0x4000. Probe zero -> record path.
5. Tick: FUN_00623e00 else-branch advances +0x38 by +0x3c (wraps at
   +0x34, +0x48 counts down), FUN_00621210 latches the event — the row's
   own +5 at bind time, else the LAST NONZERO +5 over the crossed ticks —
   and re-arms 0x4000 on mode change. Queue path (FUN_005539b0 et al.)
   and FUN_005cdd30 branch on unit+0x30; latch consumers are shared.
6. Consistency vs COF_FIRING_PATH_RE: the record verdict stands — the
   buffers are mutually exclusive (behavioral pin in the suite), the COF
   keyframe row is never read anywhere, and both paths feed the same
   unit+0x4e latch with the same 1..4 consumer switch. Refinement, not
   contradiction: the seq branch does latch via FUN_00621210 (the
   predecessor's "latches nothing" holds only for its record-scan half).
7. Scope: entered ONLY in the sequence anim modes (player 0x12/monster
   0xe) when a script exists for the unit's slot. The trigger corpus
   (A1/A2/S1-S4) never binds it — that lane's honest negative stands.
   SQ scripts observed codes 1/3; 0x04's home remains elsewhere.
8. Independent second read: every doc cite re-verified as raw PE bytes
   through a stdlib RVA walker (no Ghidra dependency in the suite), and
   evidence.json digests matched across reruns.

## PROPOSALS

1. docs/fleet/COF_FIRING_PATH_RE.md owner: one-line refinement — the seq
   branch of FUN_00623e00 does latch unit+0x4e (via FUN_00621210), from
   the script row, not "nothing" (SEQUENCE_OBJECT_RE.md is authoritative).
2. Bench candidate: sweep monseq.txt/monseq.bin out of d2data.mpq
   (tools/mpq.py read-only) and cross-check row bytes against the
   grouping-mirror rules — would name which monsters ship SQ scripts and
   upgrade the "S1/S2-class" mode reading to per-mode tokens.
3. UNIT_ASSETS.md owner: when documenting unit+0x30..+0x50, link
   SEQUENCE_OBJECT_RE.md (the +0x30/+0x34/+0x38/+0x3c/+0x48 seq fields
   are now code-pinned alongside the record-path fields).
4. NTH_SEMANTICS_RE adjacency: FUN_00643d00's 8-entry game-ctx map
   (ctx+0x170 -> ctx+0x188) is a second per-context name->index
   translation; a future RE lane could pin its 8 entries' semantics.

## NEXT

- Boot-lane differential (boot lane sovereign): patch one monseq +5 byte
  for a scripted monster in SQ mode — the event hit moves with the row,
  record untouched; mirrors the cof-firing differential protocol.
- If a lane stages monseq.bin from the MPQ, fold its real rows into the
  suite's real tier (the grouping mirror is already row-format-exact).
