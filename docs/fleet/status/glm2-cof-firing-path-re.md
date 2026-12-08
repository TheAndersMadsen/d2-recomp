# status — glm2-cof-firing-path-re (wave 44, bench #45)

Lane: which side (COF keyframes vs AnimData record events) drives
skill/attack event-frame firing in the 1.14d monolith — RE, scout-first.

## Deliverables

- tests/glm_wave2/cof_firing_path_re_test.py — 20 stdlib unittests in
  three tiers (rule mirrors + doc pins never skip; artifact tier SKIPs
  without build/glm2-cof-firing-path-re/; real tier SKIPs without the
  sandbox Game.exe). Faithful Python mirrors of FUN_00623e00 (tick
  fire-latch) and FUN_005539b0 (client queue fill), driven by authored
  160-byte record images; machine-code census re-run over the sandbox.
- docs/fleet/COF_FIRING_PATH_RE.md — exactly 70 lines: determination,
  closed fire-path function set, COF-side negative, corpus prediction.
- build/glm2-cof-firing-path-re/ (gitignored): reflinked sandbox Game.exe
  (sha256 631066c1649c…adaaf verified pre-import), Ghidra probe scripts
  (cof_fire_probe{,2,3}.py), probe outputs + x2 reruns (byte-identical),
  Python census scanner, headless logs, throwaway-persistent Ghidra
  project cof114d-b45 (in /tmp/opencode/ghidra-keep/). No shared/runtime/
  Makefile files touched; no git writes; priv/ read-only.

## Result (code-level determination)

The ANIMDATA RECORD drives event-frame firing; the COF keyframe row is
never read at fire time:

- Unit record cache +0x50 (FUN_00620f00, nth0 lookup) supplies rate
  (FUN_00623f50 -> unit+0x4c/+0x3c) and end (FUN_005533d0 -> unit+0x48 =
  frames<<8) AND the events row: the per-tick latch FUN_00623e00 scans
  `cmp byte [record + f + 0x10], 1/2/3/4` (cites 0x623e0c clear,
  0x623e9c/0x623f0b + imm forms) for every frame crossed, capped at 0x90
  = 144 = the record's events[144], latching into unit+0x4e.
- Consumers: FUN_00463390 (mode-finish switch, codes 1/2/3), FUN_005a8670,
  getter FUN_005dc920; attack pacing = FUN_0063e6b0 scanning FUN_00621920
  (record->events[frame], cite 0x621971) for codes 1/2.
- Client queue path: FUN_005539b0/00553b10/00553c70/00553dc0 pre-queue
  `movzx eax, byte [rec+f+0x10]` (0x553a67/0x553bff/0x553d5f/0x553e93)
  through FUN_005417d0 (push FUN_005416b0, clear FUN_00540e60).
- Third buffer (NOT COF): sequence-object animations (unit+0x30 != 0)
  read a 6-byte-stride per-object row (FUN_006634c0: *(byte*)(obj+5+f*6));
  the tick path latches nothing on that branch.
- COF side closed: cache roots 0x7a78f0/0x7a8100 referenced ONLY by the
  render/DCC module (FUN_0046e740/0046f650 + cache helpers
  0046f310/0046f3f0/0046f440/00470200/00470290); none reaches the fire
  path. Dead twin latch FUN_006218d0: zero callers, zero data refs.
- Full .text census of byte accesses `[base+idx+0x10]` (SIB disp8, all
  opcode families): every fire-relevant site dereferences unit+0x50 or
  the record; only other hits are a u8 table copy (0x4f6d79) and a u16
  scan (0x55acd9) — different structs.

Prediction vs trigger-corpus facts: MPA1HTH (18f @192, events[6]=0x01)
latches code 1 crossing frame 6 (8 game ticks); MPA2HTH (17f @184, 7->0x02)
at tick 10. The 144 cap (vs a COF row capped at frames_per_dir <= 38)
identifies the buffer. Differential: patching only the nth0 record's
events moves the hit; patching COF keyframe bytes cannot (falsifiable,
boot lane sovereign).

## Gates (2026-10-08)

- python3 tests/glm_wave2/cof_firing_path_re_test.py: OK (20 tests),
  x3 invocations identical, one run with -W error::ResourceWarning also OK
- make poc test runtime: exit 0 (102 PASS lines)
- python3 tools/repo_guard.py tree: clean (0 violations)
- Ghidra probes: rerun x2 byte-identical (sha256 prefixes cfe8e0720b01828d
  / f37db399bd447592 / 48d949682d28b638)

## Honesty

- Determination is byte-pinned code RE; no boot was run (boot lane
  sovereign). The frame rate itself also derives from the record (speed
  +0xc through FUN_00623f50) — consistent with NTH_SEMANTICS_RE.
- The sequence-object alternate source (FUN_006634c0) is characterized
  only down to its 6-byte-stride row read; the object's producer
  (FUN_00621260/FUN_006633b0 path) is named, not fully traced.
- MCP Ghidra service was rate-limited during this lane; all analysis ran
  through the lane's own headless project (cof114d-b45) on the verified
  sandbox reflink.
