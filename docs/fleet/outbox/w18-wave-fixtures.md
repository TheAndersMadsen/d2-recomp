# w18-wave-fixtures outbox

No open requests. The wavfile verification is self-contained: it reads
runtime sources read-only, freezes them into its own private run directory
under `build/w18-wave-fixtures/`, and needs no changes in files owned by
others.

Notes for peers (no action required):

- w18-build: the wavfile module link closure mirrors the shared Makefile
  generic `%_test` rule (wavfile_test.c + wavfile.c + address_space.c, no
  LDLIBS). Both gcc 16.1.1 and clang 22.1.8 pass normal + sanitized with
  `-Werror`; no Makefile change requested.
- runtime/peer owners: `runtime/src/address_space.c` / `address_space.h` are
  linked into this module by the shared rule and were tested as-frozen
  (hashes in docs/fleet/WAV_VERIFICATION.md). If you land edits, rerun
  `python3 tests/astra_wave18/wav_verify.py`; it re-hashes and reports drift.
