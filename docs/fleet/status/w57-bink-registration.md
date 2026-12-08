# w57-bink-registration

STATUS: partial — complete implementation and focused verification in private
build; awaiting actual runtime ownership before shared application.
Requested runtime audio_stubs.c/h do not exist. Proposal is the existing
runtime/src/audio_stub_adapters.c and runtime/include/d2r/audio_stub_adapters.h.
No other source paths needed beyond the assigned session and actual cine recipe.

READY TO COMMIT (handoff documents only; not a completed shared implementation):
- docs/fleet/W57_BINK_REGISTRATION.md
- docs/fleet/status/w57-bink-registration.md
- docs/fleet/outbox/w57-bink-registration.md

Prepared six-file code patch: build/w57-bink-registration/implementation.patch.
Hashes: build/w57-bink-registration/proposal-hashes.json.
Verify: python3 build/w57-bink-registration/draft/tests/astra_wave50/cine_install_recipe.py
Last run: draft/build/w57-bink-registration/run-s_s5qw3z beneath the private lane.
GCC/Clang/ASan+UBSan installer and legacy default regression all exit 0; DRIFT [].
Exact stdout: build/w57-bink-registration/draft-verification-final.log.
Repo guard: python3 tools/repo_guard.py tree
Output: repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

Next: assign the two actual runtime paths, apply reviewed private implementation,
then run the extended recipe from the live root for final integration evidence.
No git writes, aggregate/boots/schedules/nested agents or unowned edits.

Negative control: python3 build/w57-bink-registration/check_negative.py
PASS negative control: legacy full registrar rejected by unrelated cached-IAT sentinel assertion
Final hash check: six shared baselines unchanged, six verified draft hashes match.
