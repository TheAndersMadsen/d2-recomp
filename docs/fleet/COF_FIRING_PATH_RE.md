# COF_FIRING_PATH_RE — which side fires skill/attack event frames (wave 44, bench #45)

Status: DONE 2026-10-08. Suite: `tests/glm_wave2/cof_firing_path_re_test.py`
(stdlib; authored-rule tier never skips; artifact/real tiers SKIP if
build/glm2-cof-firing-path-re/ is pruned). Method: Ghidra headless over the
reflinked 1.14d sandbox (sha `631066c1649c…adaaf`) + a Python machine-code
census; probes rerun x2 byte-identical (sha prefixes `cfe8e0720b01828d` /
`f37db399bd447592` / `48d949682d28b638`).

## DETERMINATION (testable rule)

The ANIMDATA RECORD drives event-frame firing; the COF keyframe row is
never read at fire time. The record pointer is cached on the unit at +0x50
(FUN_00620f00 via the nth0 first-match lookup — NTH_SEMANTICS_RE.md); rate
and end derive from the SAME record: FUN_00623f50 scales record speed (+0xc)
into unit+0x4c/+0x3c; anim init FUN_005533d0 sets unit+0x48 = frames(+8)<<8.

Per-tick fire-latch FUN_00623e00: clears latch byte unit+0x4e, advances the
fixed-point frame accumulator unit+0x44 += (short)unit+0x4c, then for EVERY
frame f crossed scans the record's event row (offset +0x10, cap 0x90 = 144 =
the 160-byte record's events[144]):
    `cmp byte [record + f + 0x10], 1/2/3/4`  ->  unit+0x4e = code
(clear cite 0x623e0c `c6 46 4e 00`; scan cite 0x623e9c `38 5c 01 10`; imm
forms `80 7c 01 10 02`...). When a sequence object occupies unit+0x30 the
record-scan half above doesn't fire; that path's events come from a THIRD
buffer — FUN_006634c0 reads `*(byte*)(obj + 5 + frame*6)` (6-byte-stride
row), not COF and not AnimData. **Refinement (SEQUENCE_OBJECT_RE.md
authoritative): the SQ-mode seq branch DOES latch via FUN_00621210 into the
same unit+0x4e byte — the two buffers are mutually exclusive, one latch.**

## Closed fire-path function set (1.14d Game.exe)

- Latch consumers of unit+0x4e: mode-finish switch FUN_00463390 (codes 1/2/3
  -> action, restarts the frame acc), FUN_005a8670 (4 or 1|2+flag), getter
  FUN_005dc920. Attack pacing scans FUN_00621920 (record->events[frame],
  >=144 -> 0; cite 0x621971: `mov eax,[eax+0x50]` then
  `movzx eax,[eax+esi+0x10]`) for codes 1/2 via FUN_0063e6b0.
- Client queue path: anim init (same SUnit init, 6 call sites) then
  FUN_005539b0 / FUN_00553b10 / FUN_00553c70 / FUN_00553dc0 pre-queue
  crossed frames' codes — `movzx eax, byte [rec+f+0x10]` at 0x553a67 /
  0x553bff / 0x553d5f / 0x553e93, switch 1|2|4(+aux) / 3 into the queue
  via FUN_005417d0 (push FUN_005416b0; clear FUN_00540e60).
- More record-row readers: FUN_005cdd30 (next-event scan, cite 0x5cdda8
  `mov cl,[esi+ecx+0x10]` after `mov esi,[esi+0x50]`; seq fallback), and
  FUN_0066aa80's first-trigger scan (0x66aab8) -> gate FUN_0062a710.
- Dead twin: the byte-identical latch FUN_006218d0 has ZERO callers/refs
  (single dword hit 0x6b41e3 is an instruction immediate false positive).

## COF side — closed negative

Both COF cache roots (0x7a78f0, 0x7a8100) are referenced ONLY by the
render/DCC module (FUN_0046e740 lookup+load user, FUN_0046f650, cache
helpers FUN_0046f310/0046f3f0/0046f440/00470200/00470290); none reaches any
fire-path function — the COF node feeds DCC layer/priority work only. A
full .text census of byte accesses `[base+idx+0x10]` (SIB disp8, every
opcode family) finds every fire-relevant site dereferencing unit+0x50 or
the record; the only other hits: u8 copy (0x4f6d79), u16 scan (0x55acd9).

## PREDICTED vs trigger-corpus facts

- MPA1HTH (18f @192, events[6]=0x01): latch fires code 1 crossing frame 6
  — acc = 6*256/192 = 8 game ticks; MPA2HTH (17f @184, 7->0x02): tick 10.
- Dispatch covers exactly codes 1..4 (corpus A1/A2 rows: 0x01 x89 / 0x02
  x29 / 0x03 x3; 0x04 serves other modes). The 144 cap identifies the
  buffer: a COF keyframe row caps at frames_per_dir (<= 38 corpus); the
  code at 0x90 = events[144].

Falsifiable differential (boot lane sovereign): patch ONLY the nth0 MPA1HTH
record events[6]->0, events[7]->1 — the hit moves to frame 7; patching COF
keyframes changes nothing (keyframes == events, 528+132-file proof).
