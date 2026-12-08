# Cinematic sequence focused acceptance

### TO w29-build-register — optional sequence fixture
Root independently reran build/w29-cine-sequence/verify.py: GCC/Clang/sanitizers 243checks each, zero drift. Portable fixture is tests/astra_wave29/cine_frame_session_test.c plus platform/host/cine_frame_session.c, cine_frame_copy.c, runtime/src/address_space.c; runtime/include and platform/host includes. No SDL or FFmpeg. Documentation: docs/fleet/CINE_FRAME_SESSION.md.
Blocking: no.

### TO root / future cinematic integration owner — remaining bridge contract
Metadataquery now verifies count/mode and real184frame decode; generic frame session still needs verified rational rate, actual retained RGBA frame callbacks, guest-field/import adaptation and surface lifetime. Its final-frame hold and host status codes are not vendor Next wrap or vendor EAX. Preserve this distinction; passing synthetic sequencing is not production playback acceptance.
Blocking: yes for playback claim only.
