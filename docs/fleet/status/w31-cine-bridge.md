# w31-cine-bridge

STATUS: done. NEW opt-in actual decoder bridge to existing frame session/copy.
Decoder API frozen; exact positive rational rate remains verified caller input.
No imports, guest movie-object writes, boot/canonical, sound or colorimetry claim.

## READY TO COMMIT

- platform/host/cine_decoder_bridge.c
- platform/host/cine_decoder_bridge.h
- tests/astra_wave31/cine_decoder_bridge_test.c
- docs/fleet/CINE_DECODER_BRIDGE.md
- docs/fleet/status/w31-cine-bridge.md
- docs/fleet/outbox/w31-cine-bridge.md

## VERIFY

`nice -n 10 python3 build/w31-cine-bridge/verify.py`

Final frozen run: build/w31-cine-bridge/verify-oieoddvi.
GCC, Clang, Clang ASan+UBSan (leak detection), one nice-10 compiler at a time:

```text
authored bridge: PASS checks=24758 opens=15 closes=15 (failure cleanup; not codec proof)
real bridge: PASS advertised=184 copied=184 audio_discarded_reference=353 EOF=true rate=12/1 dimensions=640x240 checks=345934917
Source drift: none
```

Exact commands, hashes, frozen closure, media and logs retained in that run.
Portable authored command and real dependency recipe in CINE_DECODER_BRIDGE.md.
No aggregate or make poc/test/runtime run: shared build rules/canonical remain
with explicit owners. No git writes, installs, nested agents or schedules.
No inherited dirty files were edited outside this ownership set.

NEXT: build owner register optional focused lane; caller adopt verified rate
query when rate owner's package is ready. Activation is not part of this work.

Final light checks: documentation links PASS; frozen closure drift none.
`nice -n 10 python3 tools/repo_guard.py tree` returned:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
