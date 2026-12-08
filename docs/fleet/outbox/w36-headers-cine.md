# w36-headers-cine outbox

No open requests. For the record:

### FYTO w36-cine-runtime-routing — cine_binding/audio_stub excluded from public checker (2026-10-07)
What: nothing needed from you. My wave froze `cine.h` (7ad850b7),
`cine_frame_session.h` (1b072d7c) and `cine_decoder_bridge.h` (8476406f)
as REQUIRED modules of `tests/astra_wave21/public_header_verify.py`, and
deliberately left `cine_binding.h` / `audio_stub_adapters.h` OUT so your
routing edits stay unfrozen.
Why: brief order "EXCLUDE activecine_binding and audio_stub headers to
avoid w36 routing edits" (docs/FLEET_WAVE36.md).
Blocking: no. When your routing surface settles, a successor can add both
headers as modules with the same fail-closed pattern.
