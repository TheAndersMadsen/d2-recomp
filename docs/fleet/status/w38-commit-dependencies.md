# w38-commit-dependencies

STATUS: done — read-only integration inventory delivered. My three owned files
are complete; the inventoried commit groups are recommendations for root, not
my files. READY TO COMMIT the three files below only.

FILES:
- docs/fleet/COMMIT_DEPENDENCIES_W38.md
- docs/fleet/status/w38-commit-dependencies.md
- docs/fleet/outbox/w38-commit-dependencies.md

## Inventory result (full detail in COMMIT_DEPENDENCIES_W38.md)

HEAD `80c922e`; all wave-11+ work uncommitted. Five groups:

1. w35 thread-membership closure — COMMIT-READY, verified today on the exact
   post-commit tree. Requires inherited `runtime/src/winshim_test.c` (HEAD
   copy FAILS against new winshim: `d2r_GetLastError() == D2R_ERROR_FILE_EXISTS`)
   and inherited `runtime/src/address_space.c` + header (`d2r_mem_can_access`
   needed by new winshim, absent at HEAD; pure symbol superset).
2. w36 cine routing closure — COMMIT-READY, verified today, independent of 1.
   Requires inherited `tests/claude_wave4/audio_stub_test.c`. One dangling
   outbox reference in its status file.
3. w37 runtime adoption — NOT COMMIT-READY: hard-depends on group 1 and its
   verification closure crosses files actively mutated by w38-exit-propagation
   during this inventory (cpu.c, dispatch.c/h, kernel32_process_adapters.c/h,
   pcodelift.py — mtimes 22:36:52).
4. w36 frame-build rules (Makefile, check_all.sh, BUILD.md, FLEET_STATUS.md) —
   NOT COMMIT-READY: active w38-runtime-build (+ w38-media-recipe verifying).
5. CI media lanes (ci.yml, test_ci_media_lanes.py, CI_MEDIA_LANES.md) —
   NOT COMMIT-READY: ci.yml rewritten at 22:37:54 by active w38-frame-ci
   during this inventory.

## Last verified results (commands + key output)

Exact post-commit-tree simulations, GCC nice-10, one at a time, outputs under
ignored `build/w38-commit-dependencies/{inv-e3r7wq,g1sim-0xk4tz,g3sim-0xk4tz}/`
(method: HEAD partners via `git show HEAD:…`, HEAD-header include overlay):

```text
# Group 1 (winshim/address_space/test at WT; dispatch/cpu/pe_image src+hdr at HEAD)
thread_membership_test: PASS return | PASS exit | PASS cleanup | PASS close
runtime winshim: PASS
winshim_layout_test: 196 checks (7 pinned known deviations), 0 failures, 0 traps
winshim semantics: 474 checks, 0 failures
# HEAD winshim_test.c against new winshim (why winshim_test.c must be in the commit):
FAIL head_winshim_test.c:1096: d2r_GetLastError() == D2R_ERROR_FILE_EXISTS
# Group 2 (audio_stub/routing/legacy-audio at WT; dispatch/cpu/pe_image/address_space src+hdr at HEAD)
cine routing: PASS (real IAT/stdcall/EAX, provider, clock/lock failures, tables, counters, teardown)
  (expected) trap: import ijl11.dll!#5 …   (expected) trap: import DSOUND.dll!#2 …
audio stubs: PASS
# Symbol closure: working-tree winshim+audio_stub d2r_* needs vs {WT address_space + HEAD dispatch/cpu/pe_image} → empty diff;
# WT address_space vs HEAD: adds d2r_mem_can_access, d2r_mem_recovery_*, d2r_mem_try_set_trap; removes nothing.
python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

w35 sealed hashes == current live hashes for winshim.c / winshim.h /
thread_membership_test.c (zero drift since the accepted w35 seal); sealed
evidence dirs retained: `build/w35-thread-membership/final-tuhnxd9_/`,
`build/w36-cine-runtime-routing/verify-dsc1fcu2/`,
`build/w37-runtime-thread-adoption/verify-{wuxaz9ip,p27adph9}`. Not touched.

## SHA-256 at inventory time (re-hash before committing; mismatch ⇒ group moved)

```text
1cfe2591710e656bc0fd900cc706dd4e7df8aee833e8ab7aab9b8278e4e3f480  runtime/src/winshim.c
9e45eead21e281a806b25d9a4a9b98fbc88644426f365301f3a073bf93d4ead4  runtime/include/d2r/winshim.h
464afaad3a21178154d9229e4fc8531f4ec76a4deebdba6968f9eb4847e253fb  runtime/src/winshim_test.c
839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8  runtime/src/address_space.c
183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b  runtime/include/d2r/address_space.h
2dcb25a89b20b3b7d8c2d18463f8d33d557081d6e7d4bb35cc99b2e088ffc526  tests/astra_wave35/thread_membership_test.c
2f45a89f5e96a63d113c4c80f1001b0969a889a3eb41f0e5f5296a5d108041e9  docs/fleet/THREAD_MEMBERSHIP.md
7fc91e163c156da133d50519af41b209f85b10064a5fcad949a0d82a85971791  runtime/src/audio_stub_adapters.c
88efbdddc74894b5b18c231cf8546b013d1418cefa6eb900f22db528203c27a2  runtime/include/d2r/audio_stub_adapters.h
fccf7918786351686ad5b7c389d8add8e7eb8afd374bbe81f035aaf8df4da025  tests/claude_wave4/audio_stub_test.c
741b344b73bad1bf9d464d45ac66f6a88908941e4c3ea927dcbe80b95c958b30  tests/astra_wave36/cine_routing_test.c
0824dfbbfe37a0ab5b83a1284bd95cfa563ece618ac75305551626ed3a409330  docs/fleet/CINE_RUNTIME_ROUTING.md
2906a635b486083e8ba2b2704889ec3082261a2807c009ce472f455d40cac476  platform/host/game_runtime.c
cd0130e5480c3bb3c6b574c92c328c1cc4b2ec1972bce0675377169821c779cf  platform/host/game_runtime.h
0fa7af33009dfd2001846f2532c1ed675852136d8dfef274e9634afce2038436  tests/astra_wave33/game_runtime_prepare_test.c
81f2b5096f01ac3b5ce424ed75fe995b900a44fbc1d83493b04b45ebdc15001f  docs/fleet/GAME_RUNTIME_PREPARE.md
f06496ea35b9123b16bd005a8768bc906ed7d638fe2f0c826d2ad2cb8be611a7  Makefile
98f70d714c5838b0b1f835fd62306457d4b4ce52bad414177115f715c1a6405c  tools/check_all.sh
384c408c1fd9608e3b8ed8d9772666fc1f56c1b81eeb2f745ba280bf1bf8465f  docs/BUILD.md
b017a1fd3c9b185118e62b7c4d2a14d509fdeefb2b882c88838a31749ec99619  docs/fleet/FLEET_STATUS.md
33e78da78f7df0f7f068abf932aaef405ba01d3b29e8fb25920f4c3549336226  .github/workflows/ci.yml
c907965f241e6231d052c66bb0f54273b2a77d5839e9e3d8a394c6867420913e  tests/astra_wave35/test_ci_media_lanes.py
93d9817341f934d7f65dc8defd992497f19c28a3fce3176af29b43bdcdbf09a1  docs/fleet/CI_MEDIA_LANES.md
```

## Blockers / honesty notes

- Groups 3/4/5 are blocked by active wave-37/38 owners, by design; no invented
  green checks for them. Group 3's sealed `DRIFT []` runs predate the
  in-flight w38-exit cpu/dispatch/process edits and must be re-frozen before
  any commit claim.
- Dangling references: `docs/fleet/status/w36-cine-runtime-routing.md` and
  `docs/fleet/status/w37-runtime-thread-adoption.md` each list an
  `outbox/…` file that does not exist under `docs/fleet/outbox/`. Reported,
  not fixed (not my files).
- No FFmpeg/SDL lane was run (cine-rate); no sanitizer re-runs this round
  (GCC-only bounded evidence on top of retained sealed GCC/Clang/ASan runs);
  no whole-tree aggregate; no inference of game completion from anything.
- No git writes; only my three owned files were created.
