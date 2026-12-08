# glm2-unitcomp-cof-layers — outbox (wave 44, requeue landed 2026-10-08)

FILES:
- tests/glm_wave2/unitcomp_cof_layers_test.c (new; authored + REAL tiers)
- docs/fleet/UNITCOMP_COF_LAYERS.md (new, 70 lines)
- docs/fleet/status/glm2-unitcomp-cof-layers.md (new)
- docs/fleet/outbox/glm2-unitcomp-cof-layers.md (this file)
- build/glm2-unitcomp-cof-layers/ (gitignored): sandbox/ (reflink town
  staging from build/glm2-sprite-over-map/sandbox + 10 files extracted
  from priv/game/1.14d/d2char.mpq via tools/mpq.py; MANIFEST.sha256),
  run-001/ + run-002/ (PPMs + logs, byte-identical), run-san/, ucl_gcc,
  ucl_clang, ucl_san. The prior attempt's *.partial stash left untouched.

VERIFY:
- gcc + clang -std=c11 -O2 -Wall -Wextra -Werror: both build clean.
- ./ucl_gcc               -> "unitcomp_cof_layers: PASS (18149 checks)"
- ./ucl_clang             -> identical stdout (diff clean)
- ./ucl_gcc REAL run-001 sandbox -> "real tier: OK (259518 checks)"
- ./ucl_gcc REAL run-002 sandbox -> exit 0; both PPMs cmp-identical
  across runs; stdout identical modulo run dir; clang REAL identical.
- ./ucl_san (+ASan/UBSan) authored + REAL: exit 0, 0 sanitizer reports;
  san PPM == O2 PPM (cmp).
- make poc test runtime   -> exit 0 (55 PASS lines).
- python3 tools/repo_guard.py tree -> "repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)".
- REAL tier key output: 9 layers decoded (dirs=16, fpd=8, streams_exact=1);
  dir0 order RH RA LG TR LA S1 HD S2 SH; unit canvas 40x83, 1392 opaque,
  FNV 480c2627; probes 674 overlap + 718 solo + 1928 transparent; ablation
  A 636/3320 px differ (fnv -> 20d9fb63, former-bottom at all 674
  multi-cover px); ablation B RH<->RA 40 px differ (fnv -> 11dec8f8);
  town 1342110 px (132/9187/29), pin a700482d asserted; composite/RGB/PPM/
  crop pins aba465ad / a5f91cb9 / d6b1f866 / 0cb35e73; PPM read-backs
  exact; in-process second pass byte-identical.

STATUS: done. Honest labels: component truth = byte-truth of real
decode (dcc.c) + real COF priority table through the shipped
parsers/composer; pixel truth = intra-pipeline (vs in-file sequential
compose + topmost-opaque oracle), NOT vs the original renderer. Anchor,
loadout and dir identity are documented lane policy.

PROPOSALS:
1. dcc.h (owner lane): consider appending one sentence to
   d2r_dcc_from_file's comment — "the buffer must stay alive until every
   d2r_dcc_decode_direction call on `out` is done" — a wave-44 lane hit
   a silent corrupted-decode UAF here that only ASan exposed (full record
   in UNITCOMP_COF_LAYERS.md). Doc-only change; no code change needed;
   the contract is already correct as written.
2. FLEET_WAVE44 bench note: a follow-on lane could animate the full 8-frame
   BAWL1HS walk cycle over the town (this lane pinned frame 0 dir 0 only),
   reusing this sandbox + harness pattern (cof-sprite-animate pattern,
   9-layer unit).

NEXT: bench "animated 9-layer walk cycle" above, or fold this lane's
frame into a town-postcard-style multi-element composition when that
lane's deps all land.
