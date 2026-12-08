# glm2-cof-sprite-animate — lane status (wave 44)

Status: DONE 2026-10-08 (deps landed: cof-anim-timeline, sprite-over-map).

Deliverable: a real COF-timed walk sequence — Greater Mummy (MP, WL mode,
HTH weapon class) animated frame-by-frame over the real composed town
render (townE1.ds1 + 4 TOWN DT1s, pin a700482d), 13 PPM frames = one full
COF cycle at 13 documented walk positions.

- Suite: tests/glm_wave2/cof_sprite_animate_test.c (authored tier
  86,293 checks, never skips; REAL tier explicit-args smoke, pins
  asserted). Build dir build/glm2-cof-sprite-animate/ (gcc + clang,
  -Wall -Wextra -Werror clean; ASan+UBSan clean).
- Frame selection from the COF/AnimData timeline: N = frames_per_dir =
  13, rate 184 == AnimData speed 184, fps = 17 (speed*25/256), frame =
  256000/184 ms — the cof-anim corpus invariants re-asserted on
  MPWLHTH.COF (newly verified; outside that corpus).
- Draw order from the COF priority table per (dir, frame); dir 0 only
  (documented policy); all 8 dir orders printed as evidence.
- Per-frame verification: production == sequential town+canvas recompose
  (whole-surface memcmp + 9 probes/frame), canvas == independent oracle,
  42 FNV pins (39 walk-frame + 3 decode) + cross-lane town pin.
- Rerun byte-identical x2: run-001 vs run-002, 13 PPMs, cmp clean;
  gcc == clang.

Gates: suite PASS; `make poc test runtime` exit 0; repo_guard clean.
Docs: docs/fleet/COF_SPRITE_ANIMATE.md (facts + pins + reproduce).
