# w43-chain-portable — READY TO COMMIT

STATUS: done. Published the standalone source-only recipe for the completed
`tests/astra_wave42/cine_full_chain_test.c` and its regression test. The
recipe needs no ignored `build/w42-cine-full-chain/verify.py`: one bounded
nice-10 GCC compile+run per invocation, inputs hash-sealed before the
compile into a unique `build/w43-chain-portable/run-*` dir. SDL3 is a
required dependency with an explicit DEPENDENCY_MISSING policy;
`-DD2R_CINE_BINDING_PLAYBACK` rides the single whole-closure compile command
(`cine_playback_provider.c` `#error`s without it, `cine_binding.c` gates its
playback surface on it). No make/aggregate, no installs, no git writes, no
boot. Scope stays honest: authored 56-byte RAW2 decoder seam — not Bink/FFmpeg
codec evidence; SDL dummy/software PPM readback — no hardware/display-parity
or real-game activation claim. The accepted frozen early-Linux-gameplay
closure is untouched; real game stays with the sole boot owner.

Distinct from `w42-packed-recipe` (packed presenter alone, optional SDL) and
`w33-cine-portable-recipe` (copy/session/rate lanes): this covers the actual
authored PE/IAT import chain (BinkOpen/Wait/DoFrame/CopyToBuffer/NextFrame
through real dispatch), explicit opt-in binding, playback provider, decoder
bridge, frame session/copy, graphics lock, surface owner/bridge, packed
presenter and SDL3 readback in one process.

FILES (complete and green):
- `docs/fleet/CINE_CHAIN_RECIPE.md`
- `tests/astra_wave43/test_cine_chain_recipe.py`
- `docs/fleet/status/w43-chain-portable.md`
- `docs/fleet/outbox/w43-chain-portable.md`

VERIFY (run from repo root):

```sh
python3 tests/astra_wave43/test_cine_chain_recipe.py
# RESULT 0 group(s) failed  (64 static checks; no compiler needed)

D2R_CINE_CHAIN_RECIPE_LIVE=1 python3 tests/astra_wave43/test_cine_chain_recipe.py
# one bounded gcc run; this verification's run dir:
#   build/w43-chain-portable/run-2jqwa8_d
# gcc compile 2.2s exit 0 (empty compiler log); run exit 0 with:
#   d2r_host: render backend 'software' (video driver 'dummy')
#   PASS authored full chain: IAT/binding/provider/decoder-bridge/session/copy/graphics/owner/packed/SDL
#   PASS exact 3x2 RGB: 2 frames x 2 orders; opaque upload; 4096-byte guards; rational wait; decode cache
#   PASS unlock/stale-token/reallocation/closed refusal; 6 uploads/presents; decoder/surface/arena cleanup
# movie.raw2 == authored 56 bytes; 4 PPMs byte-exact vs independent literals.
# Honest drift label WORKTREE-DRIFTED on exactly runtime/src/winshim.c +
# runtime/include/d2r/winshim.h (known: w43-worker-rollback active repair);
# header set unchanged. inputs.txt seals 83 entries pre-compile.

python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Retained frozen evidence cross-checked read-only (skips when `build/` wiped):
root rerun `build/w42-cine-full-chain/run-p5_zsj0q/` — GCC/Clang/Clang-ASan+
UBSan all exit 0, `manifest.json` == embedded 83-entry seal, GCC argv ==
documented closure order, `drift.json == []` at freeze, GCC log = banner +
3 PASS lines. A current green run never extends that frozen evidence.

PROPOSALS: none required. Optional, non-blocking: Makefile/CI owners may
register `tests/astra_wave43/test_cine_chain_recipe.py` (static mode is
compiler-free) and the opt-in live lane; requested via outbox, no edits made
here.

NEXT: root commits the four files. If `w43-worker-rollback` lands winshim,
one fresh live run will seal WORKTREE (no drift) — rerun
`D2R_CINE_CHAIN_RECIPE_LIVE=1 python3 tests/astra_wave43/test_cine_chain_recipe.py`.
