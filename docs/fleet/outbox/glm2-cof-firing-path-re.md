# glm2-cof-firing-path-re — final report (wave 44, bench #45)

## FILES

- tests/glm_wave2/cof_firing_path_re_test.py (NEW; 20 stdlib unittests in
  three tiers: rule mirrors (FUN_00623e00 tick latch + FUN_005539b0 queue
  fill over authored 160-byte record images) + doc pins never skip;
  artifact tier SKIP-not-fail without build/glm2-cof-firing-path-re/;
  real tier SKIPs without the sandbox Game.exe. Standalone lane-test
  convention, not under make test/runtime).
- docs/fleet/COF_FIRING_PATH_RE.md (NEW; exactly 70 lines; every pinned
  token enforced once-only by the suite).
- docs/fleet/status/glm2-cof-firing-path-re.md (NEW).
- docs/fleet/outbox/glm2-cof-firing-path-re.md (this file).
- build/glm2-cof-firing-path-re/ (gitignored): reflinked sandbox Game.exe
  (sha256 631066c1649c…adaaf verified pre-import), cof_fire_probe{,2,3}.py
  Ghidra post-scripts, probe outputs + x2 reruns (byte-identical), Python
  machine-code census scanner, gate logs, persistent Ghidra project
  cof114d-b45 (/tmp/opencode/ghidra-keep/, lane-owned). No shared/runtime/
  Makefile files touched; no git writes; priv/ read-only; no Blizzard
  bytes in tracked files.

## VERIFY

    $ timeout 600 python3 tests/glm_wave2/cof_firing_path_re_test.py
    Ran 20 tests in 0.479s   OK     (x3 identical; -W error::ResourceWarning run also OK)

    $ make poc test runtime ; echo exit=$?     # exit=0 (102 PASS lines)
    $ python3 tools/repo_guard.py tree         # clean (0 violations)

    Probe determinism (sha256 prefixes, original + 2 reruns identical):
    probe_out.json cfe8e0720b01828d / probe2_out.json f37db399bd447592 /
    probe3_out.json 48d949682d28b638

## STATUS

done — the mission question is CLOSED at the code level:

**The ANIMDATA RECORD drives skill/attack event-frame firing; the COF
keyframe row is never read at fire time.**

Instruction-cited chain (1.14d Game.exe, sha 631066c1649c…adaaf):
1. Record cache: unit+0x50 <- FUN_00620f00 (nth0 first-match lookup,
   NTH_SEMANTICS_RE). FUN_00623f50 scales record speed (+0xc) into
   unit+0x4c/+0x3c; anim init FUN_005533d0 sets unit+0x48 = frames(+8)<<8
   (assert tag `.\UNIT\SUnit.cpp`).
2. PER-TICK FIRE-LATCH FUN_00623e00: clears unit+0x4e (cite 0x623e0c
   `c6 46 4e 00`), advances accumulator unit+0x44 += (short)unit+0x4c,
   and for every crossed frame f scans `cmp byte [record+f+0x10], 1/2/3/4`
   (cites 0x623e9c `38 5c 01 10`, 0x623f0b, imm forms 0x623ea5..0x623f2a),
   latching the code into unit+0x4e — capped at 0x90 = 144 = the 160-byte
   record's events[144]. THE compare/fire function.
3. Latch consumers: FUN_00463390 (mode-finish switch: 1/2/3 -> action +
   frame-acc restart), FUN_005a8670 (4 or 1|2+flag), getter FUN_005dc920;
   attack pacing = FUN_0063e6b0 scanning FUN_00621920 (record->events[frame],
   cite 0x621971 `mov eax,[eax+0x50]` + `movzx eax,[eax+esi+0x10]`) for
   codes 1/2.
4. Client queue path: FUN_005539b0/00553b10/00553c70/00553dc0 (after the
   same SUnit init) pre-queue `movzx eax, byte [rec+f+0x10]`
   (0x553a67/0x553bff/0x553d5f/0x553e93; switch 1|2|4(+aux)/3) through
   FUN_005417d0 (push FUN_005416b0; cleared by FUN_00540e60).
5. Third buffer, NOT COF: sequence-object animations (unit+0x30 != 0) read
   a 6-byte-stride per-object row (FUN_006634c0: `*(byte*)(obj+5+frame*6)`);
   the tick path latches NOTHING on that branch.
6. COF side closed: cache roots 0x7a78f0/0x7a8100 referenced ONLY by the
   render/DCC module (FUN_0046e740/0046f650 + helpers
   0046f310/0046f3f0/0046f440/00470200/00470290) — none reaches any
   fire-path function. Dead twin latch FUN_006218d0: zero callers, zero
   data refs (single dword hit 0x6b41e3 = instruction immediate false
   positive).
7. Independent second read: full .text census of byte accesses
   `[base+idx+0x10]` (SIB disp8, opcode families cmp-imm/cmp-r8/mov-r8/
   movzx) re-run in the suite over the sandbox — every fire-relevant site
   dereferences unit+0x50 or the record; the only other hits are a u8
   table copy (0x4f6d79) and a u16 scan (0x55acd9).

Testable prediction (cross-checked vs the 132-file trigger table):
MPA1HTH (18f @192, events[6]=0x01) latches code 1 crossing frame 6 =
8 game ticks; MPA2HTH (17f @184, 7->0x02) at tick 10. The 144 cap vs a
COF row capped at frames_per_dir (<= 38 corpus-wide) identifies the
buffer. Differential: patch only the nth0 record events[6]->0/[7]->1 and
the hit moves to frame 7 with the standard COF unchanged; patching COF
keyframe bytes alone changes nothing (boot confirmation = boot lane).

## PROPOSALS

1. docs/reversing/UNIT_ASSETS.md owner: record the firing-path chain
   (COF_FIRING_PATH_RE.md is the authoritative record) next to the
   nth0-consumption fact — one link closes the loop.
2. runtime/src/animdata.c owner (doc nit): the events row offset (+0x10)
   and the game's 0x90 cap are now code-pinned; a cross-reference to
   COF_FIRING_PATH_RE.md would help future readers.
3. Bench candidate: characterize the sequence-object event row
   (FUN_006634c0's 6-byte-stride per-object table at unit+0x30; producer
   path FUN_00621260/FUN_006633b0 named, not fully traced) — the one
   remaining buffer in the event story.
4. Corpus-lane note: trigger codes are dispatched as exactly 1..4 by the
   latch; corpus rows carrying 0x01/0x02/0x03 are subsets — no code table
   update needed, but a one-line note in TRIGGER_CORPUS_SWEEP.md would
   pre-empt "where is 4?" questions.

## NEXT

- Boot-lane confirmation of the differential (one patched AnimData
  record, two timed captures) would upgrade the prediction to measured
  fact (boot lane sovereign; not this lane's scope).
- If a future lane extends the trigger map to non-A1/A2 modes, watch for
  the 0x04 latch arm (present in FUN_00623e00, absent from corpus A1/A2
  rows) — SQ/sequence modes are its likely home.
