# glm2-shade-blit-promotion — lane status (wave 44, bench #25)

Owner: glm2-shade-blit-promotion (flash, delegated). Promotes the
landed glm2-pl2-shade-blit lane's test-local PL2 shade/blend blits
into a runtime module. NEW files only; no landed lane's tests or other
shared files touched beyond the owned Makefile registration line; no
git writes, no boot, no Blizzard bytes in tracked files (PPMs under
build/ only). Unblocks bench #22 a2-blend-unit (blend tables in a
landed harness) and closes the pl2-shade-blit lane's PROPOSAL 1.

## Delivered

`runtime/include/d2r/pl2_shade.h` + `runtime/src/pl2_shade.c` — the
four whole-buffer blits (d2r_shade_blit_normal total-LUT,
d2r_shade_blit_transparent skip-0, d2r_blend_blit_total /
d2r_blend_blit_skip0 over table[src*256+dst]) and d2r_shade_palette
(out.c[j] = base.c[lut[j]]), mirroring the landed contracts exactly,
with runtime-module arg guards (NULL → -ERR_ARG; n==0 → 0; n >
LONG_MAX → -ERR_RANGE, no dereference) and in-place dst==src support
(postcard-lane whole-frame light pass; blend in-place = self-blend =
identity under the real diagonal-identity tables).

`runtime/src/pl2_shade_test.c` — parity suite (127,487 checks):
rebuilds the landed authored tier byte-for-byte (verbatim town
encoders, authored 443,175-byte PL2 fixture, closed-form blend
formulas), drives the runtime module through it, enforces the landed
FNV pins; identity-L31 assertion; shaded-palette commutation; in-place
+ arg-guard + determinism checks. Opt-in REAL tier: real townE1 +
real ACT1 Pal.PL2 through the module, 8 levels, 25,028,608 probes,
every landed real pin, 11 PPMs.

`Makefile` — one DEPS_pl2_shade line registering the module with the
generic per-module test rule (compose chain + palette/d2pal).

`docs/fleet/PL2_SHADE_PROMOTION.md` — module doc (70 lines).

## Verification (2026-10-08, build/glm2-shade-blit-promotion/)

gcc 16.1.1 + clang 22.1.8 (aarch64), `-std=c11 -O0 -g -Wall -Wextra
-Werror -Iruntime/include`:

```text
pl2_shade: PASS (127487 checks)        [identical both compilers]
pl2_shade smoke: OK                    [gcc run-gcc + clang run-clang]
smoke total probes: 25028608 across 8 levels (>=128 x >=5 required)
smoke level 31: idx=a700482d rgb=db0743e9 ppm=fd31c706  (cross-lane)
smoke transparent L12 ... idx=c41a5a54 / blends da91b788 af3b3b70 e2826729
```

Parity: all 11 REAL PPMs byte-identical across gcc/clang/ASan runs and
byte-identical (cmp 11/11) to the landed lane's sealed
build/glm2-pl2-shade-blit/run-003 artifacts. Sanitizers (both
compilers, ASan+UBSan, detect_leaks=1): authored PASS 127487, REAL OK.

Aggregates at close: `make poc test runtime` exit 0 (33 PASS rows —
32 prior + pl2_shade — 0 FAIL); `python3 tools/repo_guard.py tree`
clean (0 violations).

## Status

done — the proven blits are a registered runtime module with
byte-for-byte parity against the landed lane's authored oracles and
real-asset pins, gcc+clang -Werror clean, sanitizer-clean,
deterministic across runs and compilers. Test-side copies in
postcard_present_test.c / town_postcard_test.c are now redundant by
design (left untouched — other lanes' files).
