# glm2-unitcomp-cof-layers — lane status (wave 44)

Status: DONE 2026-10-08 (requeue landed; deps landed: cof-anim-timeline,
dcc.c, dc6/sprite+town lanes).

Deliverable: a REAL nine-component unit composite in COF priority order —
BAWL1HS (barbarian walk, one-hand-swing): body HD/TR/LG/RA/LA + weapon RH
(short sword) + shield SH (buckler), DCC-decoded, composited by the
production d2r_uc_compose over the real pinned town render (a700482d).

- Suite: tests/glm_wave2/unitcomp_cof_layers_test.c (authored tier
  18,149 checks, never skips; REAL tier explicit-args, pins asserted).
  Build dir build/glm2-unitcomp-cof-layers/ (gcc + clang -Wall -Wextra
  -Werror clean; ASan+UBSan clean; gcc == clang stdout).
- Order truth: real BAWL1HS.COF 1152-byte priority table consumed
  verbatim; 128/128 rows permutations; dir0 = RH RA LG TR LA S1 HD S2 SH
  (all 8 frames); 16-dir order map + RH flip published in
  UNITCOMP_COF_LAYERS.md.
- Verification: whole-canvas memcmp vs sequential in-file reference
  compose; full-canvas per-pixel oracle classification (674 overlap +
  718 solo + 1928 transparent; >= 48 required); ablation A (full row
  reversal: 636 px differ, former-bottom surfaces at all 674 multi-cover
  px) + ablation B (RH<->RA swap differs; deterministic scan); town +
  composite probes; 7 FNV pins; rerun x2 byte-identical.
- Finding: first derivation run was tainted by a consumer-side UAF
  (dcc.c file buffer freed before decode_direction) that ASan caught —
  ownership fixed, O2/O1/ASan agree, pins re-derived (unit canvas
  480c2627, not the corrupted 3caa2ffb). Recorded in
  UNITCOMP_COF_LAYERS.md.

Gates: suite PASS; `make poc test runtime` exit 0; repo_guard clean.
Docs: docs/fleet/UNITCOMP_COF_LAYERS.md (facts + pins + reproduce).
