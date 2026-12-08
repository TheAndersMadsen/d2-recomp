# glm2-attack-mode-triggers — lane status (wave 44)

Status: DONE 2026-10-08 (deps landed: cof-anim-timeline, sprite-over-map,
cof-sprite-animate).

Deliverable: the trigger tier — a real ATTACK mode (Greater Mummy, MP,
A1 mode, HTH weapon class) with NONZERO AnimData trigger bytes, its
trigger frame table extracted and asserted, and the animation rendered
frame-by-frame IN PLACE over the real composed town render (townE1.ds1
+ 4 TOWN DT1s, pin a700482d): 18 PPM frames = one full COF cycle.

- Suite: tests/glm_wave2/attack_mode_triggers_test.c (authored tier
  86,315 checks, never skips; REAL tier explicit-args smoke, pins
  asserted). Build dir build/glm2-attack-mode-triggers/ (gcc + clang,
  -Wall -Wextra -Werror clean; ASan+UBSan clean).
- Trigger tables (the new tier): MPA1HTH events[144] nonzero exactly
  {frame 6 -> 0x01}; MPA2HTH exactly {frame 7 -> 0x02}; events beyond
  frames_per_dir zero; COF keyframes == events (cof-anim corpus
  invariants re-asserted on both monster rows, newly outside it).
- Timeline math re-asserted: A1 speed 192 -> fps 18, 1333.33 ms/frame,
  24000 ms cycle (exact); A2 speed 184 -> fps 17, 1391.30 ms/frame.
- Real priority-table consumption in pixels: A1 dir-0 phase flip
  (TR>RA>LA <-> LA>TR>RA) onset == trigger frame 6; 12 of 18 frames
  order-sensitive under the two phase rows; trigger frame flips 42 px.
- Per-frame verification: production == sequential town+canvas recompose
  (whole-surface memcmp + 9 probes/frame, 162 total), canvas ==
  independent oracle, 57 real FNV pins (18x3 frames + 3 decode) +
  cross-lane town pin; authored pins 4x3.
- Rerun byte-identical x2: run-001 (gcc) vs run-002 (clang), 18 PPMs,
  cmp clean; san PPMs == gcc PPMs.
- A2 honesty: data tier only — S5/S6 layers carry ovr=1/eff=3 (screen
  blend), out of lane scope; animated A1 (fully opaque layers) instead.

Gates: suite PASS; `make poc test runtime` exit 0; repo_guard clean.
Docs: docs/fleet/ATTACK_MODE_TRIGGERS.md (facts + pins + reproduce).
