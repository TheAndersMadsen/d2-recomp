# W64 accepted focused-test index (anchor: commit 863156c)

Source-grounded index of the three accepted, opt-in Make targets registered by
`863156c` ("Register focused primary adapter and cinematic installer tests",
Makefile lines 1207–1220). This is a documentation index only: it re-verifies
wiring, hashes, and scope by text — it does **not** re-run compilers, fixtures,
or fault injection. The acceptance execution evidence itself lives in
`docs/fleet/W61_BUILD_REGISTRATION.md` and
`docs/fleet/W60_PRIMARY_TERMINAL_REVIEW.md`. W56 records the earlier rejected
candidate; it is not acceptance evidence for the repaired adapter.

## The three targets

| Target | Exact command | Prerequisites (Makefile) | Effective recipe | Acceptance anchor |
|---|---|---|---|---|
| `test-primary-adapter` | `make test-primary-adapter` | `tests/astra_wave55/primary_adapter_test.c` `tests/astra_wave55/recipe.py` | `python3 tests/astra_wave55/recipe.py` | `1bca787` |
| `test-cine-install` | `make test-cine-install` | `tests/astra_wave50/cine_install_test.c` `tests/astra_wave50/cine_install_recipe.py` | `python3 tests/astra_wave50/cine_install_recipe.py` | `20ffe9a` |
| `test-build-registration` | `make test-build-registration` | `tests/astra_wave61/registration_test.py` | `python3 -B tests/astra_wave61/registration_test.py` | `863156c` (this target *is* the registration) |

`PYTHON ?= python3` (`Makefile` line 6). Per the Makefile comment: the recipes
own their unique output directories and compiler matrix; `CC`, `CFLAGS`, and
`BUILD_DIR` overrides are not consumed. Ordinary `test` / `runtime` / default
targets are unchanged and do not invoke these recipes.

### test-primary-adapter — primary guest adapter regression

- Fixture: `tests/astra_wave55/primary_adapter_test.c` — authored certified
  closure "primary → imported Spawn → callback → CreateThread primitive; child
  polls shared stop. No lifted/game execution."
- Compiled closure: 36 authored sources (`platform/host/game_primary.c`,
  `platform/apple/apple_{session,audio,lifecycle,user32_input,controls}.c`,
  host SDL/session/input, and the runtime adapter set including
  `dsound_adapters`, `mixer`, `winshim`, `dispatch`, `cpu`, `pe_image`,
  `address_space`, kernel32/advapi/user32/gdi32/misc adapter groups) plus every
  header under `runtime/include`, `platform/host`, `platform/apple`, frozen
  into `build/w57-primary-terminal-repair/verify-*/source` with SHA256
  `inputs.json` / `outputs.json` manifests and a `LIVE_DRIFT=[]` gate.
- Matrix (serial, `nice -n 10`, per-lane compile 180 s / run 25 s timeouts):
  `gcc`, `clang`, and `clang -fsanitize=address,undefined
  -fno-sanitize-recover=all -fno-omit-frame-pointer`, all `-std=c11 -O1 -g
  -Wall -Wextra -Werror -fno-strict-aliasing -pthread -lm`, with
  `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`,
  `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`, and
  `-Wl,--wrap=` for `calloc`, `pthread_create`, `pthread_join`, `munmap`,
  `mprotect`, `d2r_mem_map`, `d2r_mem_host_ptr`, `d2r_mem_unmap`,
  `d2r_guest_session_destroy`, `d2r_dispatch_add_image` (injected failure
  counters in the fixture).
- Prerequisites beyond the repo: `pkg-config sdl3` (cflags/libs injected into
  all three lanes; the recipe fails if SDL3 is not discoverable).
- Recipe `tests/astra_wave55/recipe.py` SHA256
  `89de8898124bfafd60a6e4222043d0c8de0e6ffec9627ef17ac5f8f4804f5cca`
  (byte-identical to acceptance commit `1bca787`).

### test-cine-install — cinematic installer + legacy default regression

- Fixture: `tests/astra_wave50/cine_install_test.c` — authored source-only
  integration fixture. Its decoder is a tiny authored `RAW2` seam (two 3×2
  RGBA frames with non-opaque alpha); the file states this is **NOT Bink/FFmpeg
  codec evidence**. Expected RGB values are independent literals, not a second
  decoder invocation. Exercises the `-DD2R_CINE_BINDING_PLAYBACK` Bink-import
  installation route limited by `20ffe9a`.
- Compiled closure: the test + 9 authored `platform/host` cine sources
  (`game_cine_session`, `cine_graphics_lock`, `cine_surface_owner`,
  `cine_surface_provider_bridge`, `cine_playback_provider`, `cine_binding`,
  `cine_decoder_bridge`, `cine_frame_session`, `cine_frame_copy`) + 7 runtime
  sources (`audio_stub_adapters`, `bink_smack_register`, `dispatch`, `cpu`,
  `pe_image`, `address_space`, `winshim`) + all `runtime/include` and
  `platform/host` headers + `tests/claude_wave4/audio_stub_test.c`, frozen
  under `build/w58-bink-apply/run-*/src` with SHA256 manifest and `DRIFT []`
  gate.
- Matrix (serial, `nice -n 10`): `gcc`, `clang`, `clang` ASan+UBSan (same
  sanitize flags as primary; `ASAN_OPTIONS=detect_leaks=1`), `-std=c11 -O1 -g
  -Wall -Wextra -Werror`, `-ffunction-sections -fdata-sections
  -Wl,--gc-sections`, `-DD2R_CINE_BINDING_PLAYBACK`, `-Wl,--wrap=` for
  `d2r_mem_unmap`, `d2r_audio_set_bink_playback`, `d2r_register_shim`. Each
  lane **also** compiles and runs the legacy default (no `-D…`) audio-stub
  regression as a second binary.
- Prerequisites beyond the repo: none (no SDL, no pkg-config, no assets).
- Recipe `tests/astra_wave50/cine_install_recipe.py` SHA256
  `251a640be758307c1a589431e11eeb1b49f52e95767a81cc1e089996cc97e7b8`
  (byte-identical to acceptance commit `20ffe9a`).

### test-build-registration — Make wiring gate

- Default mode performs **no compilation**: it snapshots the wiring inputs
  (`Makefile`, `platform/host/host.mk`, `tools/check_test_registration.py`,
  `.github/workflows/ci.yml`, itself, and both lanes' recipe+fixture) into
  `build/w61-build-registration/verify-*/source`, then: invokes each target
  with `PYTHON` pointed at a harmless probe (asserts the exact recipe path is
  the only argument), a `PROBE_EXIT=23` negative control (asserts make exit 2),
  the read-only census (`status == REGISTERED`, exactly one attributed target
  per fixture), and an ordinary-`test` `-n` wiring probe (asserts the focused
  recipes are not pulled into ordinary defaults). `LIVE_DRIFT` gate on all
  inputs.
- `--execute` additionally runs both real matrices serially (1200 s timeout
  each). The committed W61 evidence used `--execute`; plain
  `make test-build-registration` does not compile.
- Sanitizer scope: none of its own — sanitizer coverage comes only via the
  `--execute` rerun of the two recipes above.
- `tests/astra_wave61/registration_test.py` SHA256
  `29dd4d963f15cb2a049ad37f79703b0b6a789b99fdd6152684c25b5d1c1baff8`
  (byte-identical to `863156c`).

## Authored vs real input limitations

- All three targets consume **authored fixtures only**: no game binaries or
  assets, no MPQ/D2S input, no guest boot, no aggregate build
  (`tools/repo_guard.py tree` stays clean). They are evidence about authored
  adapter/installer logic, not about lifted Blizzard code paths.
- Primary: OS/session seams are `-Wl,--wrap`-ed and failure-injected by the
  fixture (allocation, pthread, map/unmap, session destroy, add-image);
  SDL3 is linked for real, but nothing outside the authored closure runs.
- Cine: the decoder is an authored test seam, explicitly not codec evidence;
  downstream modules are real authored code. The legacy-default lane is a
  regression guard, not cinematic playback.
- Sanitizer coverage is ASan+UBSan halt-on-error in both recipe matrices; the
  registration gate adds none.
- CI coverage: **none** for either C fixture (census `ci_covered: false`); all
  three targets are manual opt-ins.
- No claim is made here of game activation, boots, aggregate `make test` /
  `make runtime` passes, or broad test health. The matrix passes cited in
  `docs/fleet/W61_BUILD_REGISTRATION.md` were produced at `863156c` bytes;
  this index only re-establishes that the wiring and input bytes still match.

## Committed acceptance vs pending W62/W63 work

Committed acceptance anchor is `863156c`: the Makefile block above plus
`tests/astra_wave61/registration_test.py`; the working-tree `Makefile` is
byte-identical to it (SHA256
`6390187fadcec32c8dd45316dcf8caa97a1b5d12807c5a84bd0df6393d6f1fac`), and both
recipes match their acceptance-commit hashes. Not covered by these three
targets, and carrying **no** acceptance evidence from them:

- `platform/apple/apple_resources.{c,h}` — W62 arena ownership transfer,
  committed *after* the anchor as `119e6cc` ("Add checked Apple arena ownership
  transfer"); verified separately by `tests/astra_wave62/resource_transfer_*`
  and reviewed in `docs/fleet/W63_RESOURCE_TRANSFER_REVIEW.md`.
- `runtime/src/kernel32_rsrc_adapters.c` + `runtime/include/d2r/
  kernel32_rsrc_adapters.h` — inherited worktree-pending edits (uncommitted;
  their presence does not establish which wave authored them).
- `tests/astra_wave62/primary_host_{test.c,recipe.py}` — untracked, pending.

None of these paths appear in either recipe's compiled closure, and no closure
source includes either pending-modified header (their only includers are the
uncompiled `.c` files themselves), so the accepted scope above is unaffected —
but do not read the W61 matrix passes as covering them.

## Verification (this index; stdlib-only text checks)

Exact command:

```sh
nice -n 10 timeout 180 python3 -B build/w64-accepted-test-index/verify.py
```

Output (`run-20261008T093927Z`, HEAD `119e6cc7a559`):

```text
PASS 863156c is an ancestor of live HEAD (anchor is the commit, not HEAD) | HEAD 119e6cc7a559
PASS Makefile byte-identical to 863156c | sha256 6390187fadcec32c8dd45316dcf8caa97a1b5d12807c5a84bd0df6393d6f1fac
PASS all three targets are .PHONY | test-primary-adapter test-cine-install test-build-registration
PASS PYTHON default is python3 | python3
PASS test-primary-adapter prerequisites | tests/astra_wave55/primary_adapter_test.c tests/astra_wave55/recipe.py
PASS test-primary-adapter recipe line | $(PYTHON) tests/astra_wave55/recipe.py
PASS test-cine-install prerequisites | tests/astra_wave50/cine_install_test.c tests/astra_wave50/cine_install_recipe.py
PASS test-cine-install recipe line | $(PYTHON) tests/astra_wave50/cine_install_recipe.py
PASS test-build-registration prerequisites | tests/astra_wave61/registration_test.py
PASS test-build-registration recipe line | $(PYTHON) -B tests/astra_wave61/registration_test.py
PASS tests/astra_wave55/recipe.py matches accepted SHA256 (and 863156c) | 89de8898124bfafd60a6e4222043d0c8de0e6ffec9627ef17ac5f8f4804f5cca
PASS tests/astra_wave50/cine_install_recipe.py matches accepted SHA256 (and 863156c) | 251a640be758307c1a589431e11eeb1b49f52e95767a81cc1e089996cc97e7b8
PASS tests/astra_wave61/registration_test.py byte-identical to 863156c | 29dd4d963f15cb2a049ad37f79703b0b6a789b99fdd6152684c25b5d1c1baff8
PASS primary closure parsed (36 authored sources) | 36
PASS cine closure parsed (1 test + 9 host + 7 runtime) | 9 host + 7 runtime
PASS no pending W62/W63 file inside either compiled closure | closure size 47
PASS no compiled closure source includes a pending-modified header | clean
PASS Makefile not locally modified
PASS platform/apple/apple_resources.c differs from its 863156c bytes (W62/W63-era change) | committed on top of anchor (119e6cc Add checked Apple arena ownership transfer)
PASS platform/apple/apple_resources.h differs from its 863156c bytes (W62/W63-era change) | committed on top of anchor (119e6cc Add checked Apple arena ownership transfer)
PASS runtime/src/kernel32_rsrc_adapters.c differs from its 863156c bytes (W62/W63-era change) | worktree-pending on top of anchor
PASS runtime/include/d2r/kernel32_rsrc_adapters.h differs from its 863156c bytes (W62/W63-era change) | worktree-pending on top of anchor
PASS tests/astra_wave62/resource_transfer_recipe.py absent from 863156c acceptance state | committed since 863156c
PASS tests/astra_wave62/primary_host_test.c absent from 863156c acceptance state | untracked (pending)
PASS census: primary fixture REGISTERED to exactly test-primary-adapter
PASS census: cine fixture REGISTERED to exactly test-cine-install
PASS census: neither C fixture is CI-covered | {"tests/astra_wave55/primary_adapter_test.c": false, "tests/astra_wave50/cine_install_test.c": false}
RESULT_SHA256=e530514a995e1106066f4eaa3cb462d4d2069c3b776ad53ecd67bee8f7a71427
PASS W64 text verification
```

The script (`build/w64-accepted-test-index/verify.py`) is Python stdlib only:
it parses the Makefile and recipes with `ast` (no module execution), compares
bytes against `863156c` via `git show`, and runs the read-only census. No
compiler, fixture, or fault injection was executed for this index. Honest
earlier harness runs are retained: `run-20261008T093741Z` failed because HEAD
moved to `119e6cc` mid-run and the W62 files were still worktree-pending;
`run-20261008T093845Z` failed on a mischaracterized "not in anchor tree"
assertion (the files exist at `863156c` — only their bytes changed). Both are
superseded by the run above.
