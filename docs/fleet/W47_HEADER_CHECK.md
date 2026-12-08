# W47_HEADER_CHECK — changed public headers (d2pal, dt1, dsound, game_audio_binding)

Lane: w47-header-check (flash, test). Date: 2026-10-08.
Test: `tests/glm_wave47/public_header_test.py` (authored this wave; harness
shape follows the proven w21/w39 `tests/astra_wave21/public_header_verify.py`,
C++ standard raised to C++17, scope focused on the four changed headers only).

## Scope

The four public headers changed by wave 45-47 work, all read-only here:

| header | change under test | provenance |
|---|---|---|
| `runtime/include/d2r/d2pal.h` | `D2R_PAL_ERR_SIZE`, `d2r_pl2_variant`, `d2r_pl2_parse_variant`, `D2R_PL2_CLASSIC_SIZE`, strict canonical-size policy (442,916 classic / 443,175 modern) | dirty tree (inherited) |
| `runtime/include/d2r/dt1.h` | `d2r_dt1_tile.declared_block_count` + decode proviso docs | dirty tree (inherited) |
| `runtime/include/d2r/dsound_adapters.h` | `d2r_dsound_try_shutdown` tri-state | commit de8b899 |
| `platform/host/game_audio_binding.h` | `d2r_game_audio_try_close` tri-state | commit de8b899 |

## Method

Per module, all four toolchains, sequential (one nice-10 compiler at a time):

1. **Standalone C11 compile** (gcc, clang; `-std=c11 -Wall -Wextra -Werror`):
   an authored TU references every published function, type and constant —
   the probe *uses* the API, it never mirrors (re-declares) it — so a
   missing/renamed declaration breaks the compile.
2. **Standalone C++17 compile** (g++, clang++; `-std=c++17 -Wall -Wextra
   -Werror`): all four headers state `extern "C"` themselves; the check is
   required and a surprise guard change is a contract mismatch failure.
3. **C++17 → C link against real implementation objects** (fail-closed,
   w25 semantics): the published impl closure is compiled once with gcc,
   linked with a C++17 caller from both g++ and clang++, and *run*.
   Closures: `d2pal.c` / `dt1.c` standalone; dsound = `dsound_adapters.c +
   mixer dispatch winshim cpu pe_image address_space -pthread -lm`;
   game audio = the exact wave-26 GAME_AUDIO_BINDING.md closure
   (binding + sdl_audio + the dsound set, SDL3 via pkg-config).
4. **Behaviour of the changed surface**, documented no-input paths only,
   authored bytes only — no game assets, no guest arena, no dispatch
   registration, no adapter activation.
5. **Frozen inputs + drift**: every used header/impl source sha256-hashed
   before and re-hashed after each run; any used-input drift fails the run.
   `excel_compile.h` (authored concurrently by w47-excel-linkers) is NOT in
   this test's include graph; it is watched anyway and reported.

## Results — 24/24 PASS, both runs (2026-10-08)

Run dirs: `build/w47-header-check/run-1791445146-399684-s1tdhq0h/` and
`run-1791445172-400013-vctsc3dh/` (unique per run; verify.log + results.json
kept). Tools: gcc/g++ 16.1.1, clang/clang++ 22.1.8, aarch64 Linux.

```
d2pal                PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++17/g++=PASS C++17/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
dt1                  PASS  externC=True  (same 6 checks PASS)
dsound_adapters      PASS  externC=True  (same 6 checks PASS)
game_audio_binding   PASS  externC=True  (same 6 checks PASS)
frozen source drift: none
overall: PASS
```

Concrete behaviour evidence (C++ link main output, identical for g++/clang++):

```
== d2pal
errstr(4)='noncanonical pl2 size'          <- new D2R_PAL_ERR_SIZE covered
AUTO classic parse ok (shifts@0x6B624)     <- 12-colour classic layout
parse_variant rejections ok                <- TRUNCATED shorter / SIZE longer, no cross-map fallback, bad variant ARG, failures clear *out
AUTO modern parse ok (shifts@0x6B627)      <- 13-colour modern layout
lut/blend_row bounds ok                    <- classic TEXT_SHIFT index 12 -> NULL (never past-the-end); modern index 12 ok, 13 NULL; HUE 111 NULL
== dt1
empty v7.6 parse ok (tile_count=0)         <- authored 276-byte header; declared_block_count field ABI-visible from C++
== dsound_adapters
try_shutdown(uninitialized)=1              <- documented "complete also when already shut down", idempotent
targets(34) sorted, Create+Enumerate present
== game_audio_binding
merge(empty base)=0 count=34               <- pure union, sorted, collision/unsorted/null-out rejections intact
try_close(NULL)=1 / try_close(&null)=1 binding=(nil)   <- new tri-state, *binding preserved
```

Frozen header hashes these verdicts apply to (first 16 hex):
`27b17944e1b7ac5f d2pal.h · 281eee1c2d70dccd dt1.h · d20f6b159b04a4f8
dsound_adapters.h · 67257bfeebdb4c95 game_audio_binding.h` (full hashes in
each run's results.json). Watched `excel_compile.h` =
`8c17f67db6f41088…`, no drift during either run.

Cross-lane confirmation (w47-audio-registration inbox request): the frozen
`dsound_adapters.h` / `game_audio_binding.h` hashes MATCH the newest
audio-recipe freeze
(`build/w47-audio-registration/run-1791445300966802074/inputs.json`), so
this green covers exactly the audio-closure bytes that lane froze.

## Findings

**No compile or API-compat gap found in the four changed headers.** All new
declarations exist, compile standalone under C11 and C++17 with both
toolchains at `-Werror`, link from C++17 against the real implementations,
and behave as their header comments document. d2pal's strict-size policy and
classic/modern text-shift offsets, dt1's `declared_block_count`, and both
audio `try_*` tri-states are contract-consistent. `excel_compile.h` is not
referenced by any of the four headers or their closures, so the concurrent
excel work cannot invalidate this green; it was watched and did not drift.

Honest limits (not gaps, scope not exercised here):
- No successful non-empty DT1 parse, so `declared_block_count` clamping
  behaviour is not exercised — that is w47-dt1-recipe / w47-dt1-oracle
  territory; this lane proves field existence/ABI and parse plumbing.
- `try_close` foreign-handle (-1) and pending-cleanup (0) branches need a
  live binding/arena — owner fixtures own those paths.
- `dsound` shutdown after a real init needs a guest arena — owner fixtures.
- C++ level is C++17 here (the older w21/w39 recipe used C++11); all four
  headers are compatible with both.
- The d2pal/dt1 headers are dirty-tree files and may keep changing: green
  applies to the frozen hashes above only. Re-run before quoting.
