# status — glm2-sequence-object-re (wave 44, bench #55)

Lane: characterize the sequence-object 6-byte-stride event row (unit+0x30)
— the third event buffer COF_FIRING_PATH_RE named but never traced.

- DONE 2026-10-09. Suite 12/12 OK (x3 runs); `make poc test runtime`
  exit 0; `python3 tools/repo_guard.py tree` clean.
- Sandbox: build/glm2-sequence-object-re/Game.exe (reflink of the
  predecessor sandbox; sha256 631066c1649c…adaaf verified pre-import).
  Ghidra project import /Game.exe-af0ea9 (same sha) used read-only.
- Verdict: the buffer is the MONSEQ script — 6 bytes per game tick
  {u16 sequence_id | u8 mode | u8 frame | u8 dir | u8 event}; monsters
  load it from data\global\excel monseq (FUN_006122f0 rowsize 6 + the
  FUN_00659c60 grouping loop, MonsterTbls.cpp); players use 15
  compiled-in descriptor tables at [0x7483b8+i*4] with static .data rows
  (0x746708/0x7467b0 dumped, digest-pinned, no code writers).
- Bind: only when anim mode == 0x12 (player) / 0xe (monster) at
  FUN_005533d0 init (0x553402/0x553410) or FUN_00624390 mode-set, AND a
  script exists; FUN_00621260 fills unit+0x30/+0x34/+0x38/+0x3c/+0x48
  and raises +0xc4 0x4000. Probe zero -> AnimData record path.
- Tick: FUN_00623e00 else-branch advances +0x38 by +0x3c (wrap at +0x34),
  FUN_00621210 -> FUN_00663410 latches row[+5] (last-nonzero over the
  crossed ticks) into the SHARED latch byte unit+0x4e; mode changes
  re-arm 0x4000. Queue/next-event consumers branch on unit+0x30.
- Consistency: record verdict stands — mutually exclusive buffers, one
  latch byte, identical 1..4 consumer switch; pinned behaviorally.
- Deliverables: docs/fleet/SEQUENCE_OBJECT_RE.md (65 lines), suite,
  evidence.json (digest 99c34e2c…, x2 identical).
