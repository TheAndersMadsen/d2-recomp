# glm2-a2-blend-unit — lane status (wave 44)

Status: DONE 2026-10-08 (bench #22, OWED launch re-run; deps landed:
shade-blit-promotion d2r_blend_blit_* in runtime/src/pl2_shade.c +
attack-mode lane's A2 staging).

Deliverable: MPA2HTH (Greater Mummy attack2, the case the attack-mode
lane honestly skipped) animated FAITHFULLY — 3 opaque layers (TR/LA/RA)
plus the S5/S6 spell layers composited as SCREEN-blend layers through
the RUNTIME d2r_blend_blit_total with the real ACT1 PL2 screen table
(0x33500), at their COF priority slots, over the real town (a700482d):
17 PPM frames = one full COF cycle.

- Suite: tests/glm_wave2/a2_blend_unit_test.c (plumbing tier: runtime
  blend blits vs closed-form authored table, 18 checks; REAL tier
  explicit-args, pins asserted). Build dir build/glm2-a2-blend-unit/
  (gcc + clang, -Wall -Wextra -Werror clean; ASan+UBSan clean).
- Data tier re-asserted: COF 770 B, 5 layers, 17 frames, 8 dirs, rate
  184; S5/S6 ovr=1/eff=3 vs TR/LA/RA ovr=0/eff=5; trigger {frame 7 ->
  0x02}; fps 17; cycle 23652.17 ms; dir0 order TR>LA>RA>S5>S6; 4
  distinct per-dir orders; S5/S6 DC6s newly extracted from d2data.mpq
  (400,178/406,411 B, sha256 3f3f3565…/b118484f…).
- Screen table facts: row 0 = identity (total == skip0, proven per
  frame whole-surface), diagonal non-identity, 2131/65536 no-op
  entries; blend draws are the runtime module, row-wise (no region
  form yet — successor work).
- Per-frame: production == sequential direct-lookup recompose over the
  WHOLE 1616x968 surface (memcmp); ablation (S5/S6 drawn opaque)
  proven via a second oracle walk, differs on 17/17 frames (3,635..
  7,277 px/frame; 94,167 changed S-writes of 95,870) — the blend is
  load-bearing, opaque draw quantified as a misdraw.
- >= 8 probes/frame (136 total: 3 far + classified blend/opaque
  sprite probes incl. ablation-differ asserts); 56 FNV pins + town
  pin a700482d; PPM read-back byte-verified.
- Rerun x2 byte-identical (17 PPMs cmp clean); gcc == clang stdout;
  san PPMs == run-001.
- Honest labels: blend = PL2 TABLE lookup semantics (row=src/col=bg;
  engine operand order unverified); effect 3 -> screen = documented
  transform-group order, not binary-verified; no RGB equivalence
  claimed (frame-0 cite printed); placement/dir0 = lane policy;
  intra-pipeline pixel truth.

Gates: suite PASS (plumbing + REAL); `make poc test runtime` exit 0;
repo_guard clean.
Docs: docs/fleet/A2_BLEND_UNIT.md (facts + pins + reproduce).
