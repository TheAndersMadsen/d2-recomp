# Cine Bink metadata caller census (12 -> 20 bytes)

Bounded source census for the enlarged authored result struct
`d2r_cine_bink_metadata`. The rate work appended `uint32_t rate_num,
rate_den` ([CINE_RATE](CINE_RATE.md)), growing the native result from 12 to
20 bytes. Header comment says it directly (`platform/host/cine.h:128`):
"Rebuild consumers: this native result struct grew."

## Source recompilation versus binary ABI

- **Blizzard ABI is unchanged.** The vendor-facing facts are the 44-byte
  Bink header layout in
  [CINE_METADATA_ABI](../reversing/CINE_METADATA_ABI.md) and the recorded
  ranges in `metadata/abi/cine_metadata_verified.json`. None of them
  describe or depend on the authored host struct; the checker below fails
  if the native symbol names ever leak into `metadata/abi/*.json`.
- **This struct is a host-side source contract, not a stable ABI.** No
  persisted layout, no cross-frozen-binary linkage. The getter symbol name
  is unchanged, but it now writes 20 bytes into the caller's object: a
  caller compiled against the 12-byte header would have its object (and 8
  adjacent stack bytes) overwritten. All translation units naming the type
  or getter must therefore be recompiled from the same header — a
  recompile-correctness rule, not a link-time change.
- **No frozen archive is affected.** `build/game/libgame114b.a` exposes
  13,704 defined symbols, zero matching `cine` (checked with `nm`): the
  cine subsystem is host-side and rebuilt fresh; no runtime/guest object
  references the struct (`grep` over `runtime/` is empty).
- **Mixed-object hazard is build-freshness only.** `platform/host/host.mk`
  makes `$(BUILD_DIR)/d2r_cine` and `d2r_cine_test` depend on
  `$(CINE_HDRS)` (host.mk:121,127,135), and the white-box fixtures below
  `#include "cine_ffmpeg.c"` directly, so stale 12-byte objects cannot
  survive a normal rebuild.

## Census (verified by the checker, not maintained by hand)

`tools/check_cine_metadata_callers.py` scans bounded code roots
(`platform/`, `runtime/`, `tests/`, `tools/`; suffixes `.c .h .py`) for the
struct tokens and compares reality against the `CENSUS` manifest embedded
in the tool. Docs, `build/` and `priv/` are never scanned — this is a
manifest gate, not a global grep gate. A new consumer must be registered
in the tool's `CENSUS` and in this table or the checker fails.

| File | Role | Sites |
| --- | --- | --- |
| `platform/host/cine.h` | definition | typedef :112-117 (5 fields, 20 B), validity bits :107-111 (1/2/4), getter :129-130, rebuild note :128 |
| `platform/host/cine_ffmpeg.c` | implementation | embeds by value in `struct d2r_cine` :120 (only by-value embedding repo-wide); parser :132-171; cache :174-202 (rate gates :188-199); getter :204-212; contract resets :133,175,207 (designated, mode `UINT32_MAX`); cache on open :364 |
| `platform/host/cine_decoder_bridge.c` | production consumer | `{0}` placeholder :41 (overwritten by getter at :44 before reads); both-bits mask :45-48; mode/count checks :49; does **not** read `rate_num/rate_den` — rate enters via `d2r_cine_decoder_bridge_open` parameters :27,33 and session metadata :55-58 |
| `tests/astra_wave28/cine_metadata_query_test.c` | test (white-box, includes `cine_ffmpeg.c` :8) | unknown() :25; parser/getter use :80-91,119,132,144; maps query result into guest-facing `d2r_cine_binding_info` **positionally** :124-125 (width, height, total_frames, header_dimension_mode) |
| `tests/astra_wave31/cine_rate_test.c` | test (white-box) | unknown() :23; rate field assertions :124,155,167,171,185-204; `memset(..., sizeof c.bink_metadata)` :164 — the model pattern |
| `tests/astra_wave31/cine_decoder_bridge_test.c` | stub (includes `cine.h`, defines local getter substitute :39-48) | `{0}` placeholder :41 (bridge requires mode==0, intentional); `EXACT_RATE` fault injection :48; real lane rate use :158-170,181,200,226 |
| `tests/astra_wave32/cine_rate_review_test.c` | review-fixture (decoderreview owner) | `_Static_assert` size 20 / offsets 12,16 :6-8; guarded wash-and-check reads |
| `tests/astra_wave21/public_header_verify.py` | header/link test | Real C/C++ metadata getter and no-input contract probes |
| `tests/astra_wave34/cine_playback_binding_test.c` | decoder stub and real fixture | Explicit known mode-zero metadata; exact rate and frame count |
| `tests/astra_wave37/cine_playback_provider_test.c` | decoder stub and real fixture | Explicit known mode-zero metadata; routed provider frame/rate checks |
| `tests/astra_wave39/cine_surface_provider_bridge_test.c` | decoder stub and real fixture (w39-surface-compose) | Authored getter substitute :31-35 with explicit designated known mode-zero metadata (`.header_dimension_mode = 0`), full field set set explicitly; real decoder query and rate-paced frame timing in the opt-in FFmpeg lane :152,164 |
| `tests/astra_wave40/cine_graphics_lock_test.c` | authored decoder stub (w40-graphics-publish) | Getter supplies all five fields: flags 7, one frame, known dimension mode 0, rate 30/1. This is synthetic lock/publication evidence, not metadata from a real movie. |
| `tests/astra_wave42/cine_full_chain_test.c` | authored decoder stub (w42-cine-full-chain, in progress) | Explicit metadata supplies two frames, known mode 0, and exact rate 25/1. Registration identifies the caller only; it does not establish completed integration or codec validation. |
| `tests/astra_wave50/cine_install_test.c` | authored decoder stub (w50 cine install) | Getter substitute :52-61 with a designated initializer: flags 7, two frames, known dimension mode 0, exact rate 25/1. Registered on 2026-12-08, after the first CI run on GitHub showed the census had missed it since wave 50. Registration identifies the caller only; it makes no codec claim. |
| `tools/check_cine_metadata_callers.py` | checker (this file's tool) | header model, manifest, policies, optional probe |
| `tests/astra_wave32/test_cine_metadata_callers.py` | test | checker contract + negative cases + layout probe |

Header-adjacent recompile set (include `cine.h`, no struct use; listed by
the checker output, not gated): `platform/host/cine_test.c`,
`tests/portability/cine_alignment_test.c` (uses `d2r_cine_blit` only), the
`d2r_cine` CLI binary (`host.mk` `CINE_HOST_SRCS`). Non-consumers,
verified: `cine_binding.{c,h}` (guest-facing `d2r_cine_binding_info` is its
own struct, populated from query *values* only in the wave-28 private
lane), `cine_frame_session.{c,h}` (own `rate_num/rate_den` in
`d2r_cine_session_metadata`), `cine_frame_copy`, Apple CMake (no cine
references), all of `runtime/`, and `tests/astra_wave18/cine_verify.py`
(hashes `cine.h` for drift, parses nothing).

## Initializer, sizeof and allocation findings

- Contract resets (`{.header_dimension_mode = UINT32_MAX}`, rate implied
  zero) at `cine_ffmpeg.c:133,175,207` are designated — safe under field
  appends. The checker requires this shape for resets outside the two
  allowlisted placeholder files.
- Exactly two positional `{0}` initializers exist
  (`cine_decoder_bridge.c:41`, `cine_decoder_bridge_test.c:41`), both
  placeholders fully overwritten before any field is read. They warn
  because `{0}` yields mode 0 — a *known* mode — not the contract unknown
  `UINT32_MAX`.
- No partial positional initializer of this struct exists today; the
  checker makes them an error (silent zero-fill of appended fields is how
  this struct would rot).
- The only struct `memset` uses `sizeof` (`cine_rate_test.c:164`); the
  checker rejects hardcoded byte counts. The only heap allocation tied to
  this struct's size is `calloc(1, sizeof *c)` inside the decoder — no
  external `sizeof`/allocation assumption exists; `wave32` review asserts
  size/offsets at compile time.
- Docs drift is deliberate, not flagged: `CINE_METADATA_QUERY.md`
  ("three uint32_t fields") and the `CINE_METADATA_ABI.md` "proposed
  shape" block are superseded by [CINE_RATE](CINE_RATE.md), which says so.
  The checker scans code, never docs.

## Checker contract

`python3 tools/check_cine_metadata_callers.py [--compile] [--quiet]`
fails (exit 1) on: header field-model drift (order and types), missing
validity bits or getter prototype, unregistered or stale census entries,
partial positional initializers, stale designated field names, `{0}`
outside the allowlist, hardcoded memset sizes, stale `sizeof == N`
assertions, native symbols inside `metadata/abi/*.json`. Warnings (do not
fail): the two allowlisted `{0}` placeholders; missing compiler lanes.
`--compile` builds and runs a probe per compiler under a unique
`build/w32-cine-callers/probe-<run>/` and checks the real layout against
the parsed model.

## CI registration (w39-caller-ci)

`tests/astra_wave32/test_cine_metadata_callers.py` is wired into
`.github/workflows/ci.yml`'s `synthetic` job, "Synthetic Python suites"
step, as a direct `python3` invocation after the aggregate make suites
(log: `build/ci/cine-metadata-callers.log`). It is stdlib-only synthetic
(no game assets, no make lane — the Makefile is owned by the active
w38-runtime-build), so the direct invocation is the registration: the
census tool (`tools/check_test_registration.py`) classifies a ci.yml-
invoked test path REGISTERED with the synthetic `ci-direct` target and
`ci=yes`, and the curated manual fallback command is withheld while
registered. The wave-37 census regression
(`tests/astra_wave37/test_registration_census.py`) pins exactly this and
keeps the other three wave-37 curated suites honest MANUAL_ONLY gaps —
no coverage is claimed for them. This closed one of the four manual-only
census gaps; media/frame lanes, the run-16/28 CI contracts and the
wave-27 census semantics are untouched.

## Executed verification

From repository root (2026-10-07, w39-caller-ci re-run):

```sh
python3 tools/check_cine_metadata_callers.py --compile
nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py
python3 tools/check_test_registration.py tests/astra_wave32/test_cine_metadata_callers.py
python3 tools/check_test_registration.py
nice -n 10 python3 tests/astra_wave37/test_registration_census.py
python3 tools/repo_guard.py tree
```

Observed:

```text
info  compile-probe: gcc: sizeof=20 alignof=4 offsets=[0, 4, 8, 12, 16]
info  compile-probe: clang: sizeof=20 alignof=4 offsets=[0, 4, 8, 12, 16]
warn  platform/host/cine_decoder_bridge.c:41: positional {0} placeholder ...
warn  tests/astra_wave31/cine_decoder_bridge_test.c:41: positional {0} placeholder ...
cine metadata callers: 132 findings, 2 warnings, 0 errors — PASS
Ran 11 tests in 0.380s OK
REGISTERED     tests/astra_wave32/test_cine_metadata_callers.py  [targets: ci-direct]  ci=yes
RESULT 1 candidate(s), 0 gap(s)
RESULT 16 candidate(s), 3 gap(s)        # the three remaining wave-37 curated suites: MANUAL_ONLY ci=no, tool exit 2
Ran 8 tests in 0.362s OK                # wave-37 census regression incl. the w39 registered expectation
clean — no Blizzard binaries/assets tracked (0 violations)
```

The 11 tests include seven synthesized drift cases (shrunken header,
partial positional initializer, unregistered consumer, stale size assert,
hardcoded memset, vendor-JSON pollution, stale census entry) proving the
gate gates, plus the real gcc/clang probe. Probe objects stay under
gitignored `build/w32-cine-callers/` in unique per-run directories.

Aggregate make-lane registration, boot/canonical work and remote CI
behavior remain with their owners: this file documents the local wiring
and its local verification only.
