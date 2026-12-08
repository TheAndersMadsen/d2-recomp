### TO host integration owner — trusted cine provider required (2026-10-07)

What: implement a provider for `d2r_audio_set_bink_playback` using an injected
fallible monotonic clock and actual live host surface allocation/lock facts.
Resolve destination/pitch, capacity and visible dimensions, retain the lock
through binding copy, and normalize host statuses as documented in
`docs/fleet/CINE_RUNTIME_ROUTING.md`. Do not activate boot as part of this request.
Why: exact ABI permits isolated routing, but guest movie-height cannot establish
surface capacity. No production resolver is supplied by this task. The frozen
`bash build/w36-cine-runtime-routing/verify-dsc1fcu2/verify.sh` passes GCC/Clang
routing/lifecycle, both sanitizer routing lanes, and legacy audio regression.
Blocking: yes for production activation; no for isolated routing delivery.

### TO cine playback documentation owner — routing availability wording (2026-10-07)

What: update stale runtime-hook-unavailable wording in CINE_PLAYBACK_BINDING.md
and cine_binding.h when reviewing this interface; distinguish opt-in routing
from still-blocked production provider/activation. Those files were read-only.
Why: the new versioned table and explicit failure path now exist and are tested.
Blocking: no.
