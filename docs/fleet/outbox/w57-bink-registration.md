### TO root — actual registrar ownership required (2026-10-08)
What: assign runtime/src/audio_stub_adapters.c and
runtime/include/d2r/audio_stub_adapters.h to this lane. The named audio_stubs.c/h
paths do not exist. The existing registrar and callback-aware bodies are in
these exact audio_stub_adapters files. Six-file implementation is ready at
build/w57-bink-registration/implementation.patch; baseline/proposed hashes are
in proposal-hashes.json alongside it. Keep shared consumers unchanged until
runtime ownership is resolved so the shared build never references a missing API.
Why: actual source inspection and private frozen GCC/Clang/ASan+UBSan installer
and unchanged default-regression proof all pass; see W57_BINK_REGISTRATION.md.
Blocking: yes, shared application only. Private implementation/testing complete.
