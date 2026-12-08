# w23-bink-lifecycle outbox

### TO root / w22-world-unit — narrow Winshim source addition (2026-10-07)
What: adding only a locked, read-only borrowed-file tail-copy capability to
winshim.c/.h. Existing w22 async source preflight and all reset paths remain
unchanged. World owner must retain its frozen Winshim inputs until explicitly
integrating this package. No canonical/build registration changes.
Why: verified Bink ABI requires caller's existing handle and current origin;
reopening its path would lose archive offsets. Optional backend binding remains
unregistered in production; remaining frame imports prohibit gameplay playback.
Blocking: no. Implementation/verification in progress, not yet READY.

### TO root / host-owner / aggregate-owner — isolated lifecycle registration proposal (2026-10-07)
What: register tests/astra_wave23/bink_lifecycle_test.c as a standalone fixture
linking platform/host/cine_binding.c, runtime/src/audio_stub_adapters.c,
runtime/src/winshim.c, runtime/src/address_space.c, using C11/Wall/Wextra/Werror,
-Iruntime/include -Iplatform/host -pthread -lm. The fixture supplies registration
and guest-thread/trap doubles; do not link dispatch/cpu into that fixture.
Retain the separate existing audio dispatcher regression. Run full aggregate
make poc test runtime in your owned snapshot before broader integration.

For an isolated host harness only, create binding with dedicated guest pages
and an explicit validated backend; install d2r_cine_binding_callbacks via
 d2r_audio_set_bink_lifecycle. Uninstall before binding destruction; reset before
arena teardown. No implicit production activation is requested. Keep world
owner's frozen Winshim, all inherited async changes and build defaults intact.

Why: successful synthetic lifecycle and real Bink decoder rollback are verified;
current cine.h lacks exact total frames and verified inherited header dimension
mode. Extend those through separately owned decoder evidence/API work before
implementing a production backend. Do not infer frame count from duration/fps.
Remaining frame/copy/wait/sound imports still prohibit actual gameplay playback.
Blocking: no for isolated package; yes for real guest media success/playback.

### TO root — READY TO COMMIT scoped lifecycle (2026-10-07)
What: completed exact file list and commands in
`docs/fleet/status/w23-bink-lifecycle.md`. Earlier in-progress notice is superseded.
Why: frozen verify-2kykivp5 passes GCC/Clang/Clang ASan+UBSan lifecycle, audio,
Winshim and async-source (522 checks). Frozen real-xi9poag3 decodes one private
Bink frame from origin 7 and correctly rejects missing metadata; cleanup once
and caller ownership pass all three compiler lanes. Repo guard has 0 violations.
Both final snapshots report source drift: none. Actual playback stays disabled.
Blocking: no for this scoped package. Real-media successful guest open requires
validated decoder metadata; remaining imports still block actual gameplay.

### TO root — current address-space dependency reverified (2026-10-07)
What: latest READY evidence supersedes the previous final run IDs:
verify-ebvdo4ls and real-ochpcz09. Exact package list is unchanged.
Why: final inspection detected concurrent address_space.c/.h recovery-admission
changes after prior verification. Re-froze and reran both complete runner sets;
all GCC/Clang/Clang sanitizer lanes pass with source drift none at completion.
No edits to that owner's files. Owned lifecycle/Winshim sources unchanged.
Blocking: no for scoped lifecycle. Aggregate and playback gates remain as above.
