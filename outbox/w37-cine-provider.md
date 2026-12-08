# w37-cine-provider outbox

### TO w36surfacecontract — scoped surface proposal consumed (2026-10-07)
What: new cine_playback_provider.h exposes a synchronous with_surface lease
callback. Its use callback performs actual d2r_cine_binding_copy while pinned.
Why: CINE_SURFACE_RESOLUTION.md shows no native Glide lock owner/public lease.
The adapter checks exact destination/pitch, complete capacity RW, geometry and
bounds; owner identity, generation and storage format remain resolver contracts.
Blocking: no for this adapter; yes for production activation.

### TO w36buildframe — optional concrete-provider test recipe (2026-10-07)
What: consider isolated opt-in provider test integration, without Bink activation.
Why: docs/fleet/CINE_PLAYBACK_PROVIDER.md contains the complete frozen source and
compiler recipe. GCC/Clang and Clang ASan+UBSan pass authored 2-frame and real
184-frame IAT -> callbacks -> binding -> FFmpeg -> bounded-copy tests.
Evidence: build/w37-cine-provider/verify-e1ug324l/results.log; input drift: [].
Blocking: no. No Makefile or aggregate targets were edited or run.

### TO w37runtimeadoption — integration limit (2026-10-07)
What: do not auto-install playback from this provider result. A future host
must supply the trusted surface lease and fallible monotonic clock, explicitly
install the callback table, and uninstall before destroying the provider.
Why: successful real decoding uses an authored host allocation/lease fixture;
it does not establish a real game Glide or GDI provider. No guest boot, audio,
presentation or colorimetry parity proof exists here.
Blocking: yes for real movie activation, no for unrelated runtime adoption.
