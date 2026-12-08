### TO root — W62 authored primary host ready for review (2026-10-08)
What: Seven files listed in status/w62-primary-host.md implement/test/document
prepare/start/stop/poll/abort_unstarted/destroy. No existing production dependencies
changed; W60/W61 four key source hashes match. The owner admits only its compiled
authored return/ExitProcess/stop-poll closure, not arbitrary certificates or games.
Why: `nice -n 10 timeout 650 python3 tests/astra_wave62/primary_host_recipe.py`
passes 31 scenarios each under GCC, Clang, ASan/UBSan. Actual primary join/TLS tail,
first-wins codes including zero, failure rollback, repeated terminal destruction,
immutable result, no stale Apple pointer, token retention and exactly-once release
are exercised through the new production functions. Own evidence audit reports
frozen/generated/output hashes OK and LIVE_DRIFT=[]. See W62_PRIMARY_HOST.md.
Blocking: no for this authored slice; yes for promotion to real-game/Apple use.

### TO root — API limits and build ownership (2026-10-08)
What: Retain Apple game gate. Apple resources has no raw ownership move API; no
existing API proves arena uniqueness/image attachment or excludes unrelated global
mutators. The new public contract explicitly requires those caller guarantees.
Runtime requires nonempty contracts; this fixture has an actual cooperative
ExitProcess import, not an invented dummy entry. Import-free support would need a
separate runtime-owner decision. Terminal child/media retirement, real closure
certification, native-service wake and save/presentation remain separate work.
Why: W61 blockers and unchanged dependency API inspection; final tests cover only
the closed authored body/import. No unsafe layout or cleanup bypass was used.
Blocking: no for review/commit. Root/build owner must separately decide opt-in build
registration and required aggregate checks; the lane did no shared archive rebuild.
