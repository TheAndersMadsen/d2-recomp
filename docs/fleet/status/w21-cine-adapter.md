# w21-cine-adapter status (2026-10-07)

STATUS: blocked for runtime bridge: the existing catalogue verifies decorated
stack bytes only; semantic parameters/returns and guest layouts are unresolved.
Evidence review and existing failure-path verification are complete. No runtime
or public header changes; no new lifecycle test; no fabricated backend API.

## READY TO COMMIT — evidence/documentation only

Exact completed file list:
- docs/reversing/CINE_ADAPTER.md
- docs/fleet/status/w21-cine-adapter.md
- docs/fleet/outbox/w21-cine-adapter.md

Not READY: runtime callback bridge, synthetic backend lifecycle tests, host
binding, successful guest open, actual playback. These were deliberately not
published because the task's ABI prerequisite is unsatisfied.

Ignored local evidence only:
- build/w21-cine-adapter/verify.py
- build/w21-cine-adapter/audit-ceh77jko/ (frozen inputs, hashes, command JSON,
  compile/test logs, registration dump, source-drift record)

## VERIFY

Exact command (sequential nice-10 compilers, frozen unique dependencies):

```
nice -n 10 python3 build/w21-cine-adapter/verify.py
```

Actual output:

```
RUN build/w21-cine-adapter/audit-ceh77jko
ABI _BinkClose@4: stdcall 4 bytes; partial; argument_count/parameters/return=null
ABI _BinkOpen@8: stdcall 8 bytes; partial; argument_count/parameters/return=null
ABI _SmackClose@4: stdcall 4 bytes; partial; argument_count/parameters/return=null
ABI _SmackOpen@12: stdcall 12 bytes; partial; argument_count/parameters/return=null
ABI gate: BLOCKED (15/15 vendor imports have unverified semantic types)
gcc: warning-clean; (expected) trap: import ijl11.dll!#5 (thunk 0xfff00150) has no registered shim; called from f_00401000
  (expected) trap: import DSOUND.dll!#2 (thunk 0xfff00030) contract is stdcall/8 bytes but the shim is registered stdcall/3 dwords; called from f_00401000
audio stubs: PASS
Registered vendor import identities/stack bytes match catalogue: 15/15
clang: warning-clean; (expected) trap: import ijl11.dll!#5 (thunk 0xfff00150) has no registered shim; called from f_00401000
  (expected) trap: import DSOUND.dll!#2 (thunk 0xfff00030) contract is stdcall/8 bytes but the shim is registered stdcall/3 dwords; called from f_00401000
audio stubs: PASS
clang-san: warning-clean; (expected) trap: import ijl11.dll!#5 (thunk 0xfff00150) has no registered shim; called from f_00401000
  (expected) trap: import DSOUND.dll!#2 (thunk 0xfff00030) contract is stdcall/8 bytes but the shim is registered stdcall/3 dwords; called from f_00401000
audio stubs: PASS
Source drift: none
Existing unsupported-import regression: PASS; callback lifecycle/guest layout: NOT IMPLEMENTED
```

Exact guard command and output:

```
nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Orchestrator reruns: the two commands above. The private runner is available
in this shared workspace but intentionally excluded from the commit package.
It asserts all 15 partial ABI records and their null semantic fields, checks
compiled registrations against the catalogue, and exercises the existing
`tests/claude_wave4/audio_stub_test.c` under GCC/Clang and Clang ASan+UBSan.
Compiler command JSON and source hashes are retained in the run directory.

No broad/shared build run: docs-only package, build owner retains authority.
No boot, world-frame, Apple launch, multiplayer, game playback, installation,
git writes, delegation, or schedules. Inherited dirt preserved. Prior w12/w18
decoder results are cited, not represented as rerun here. The supplied current
boot state supersedes the old w18 D2.LNG blocker.

## PROPOSALS

See own outbox: root needs ABI evidence ownership first; then host binding
with retained borrowed bytes and exactly-once cleanup, and build-owner opt-in
registration. Full acceptance cases are recorded in CINE_ADAPTER.md.

## NEXT

Verify the exact-version Bink open/close semantic ABI and guest field reads,
then implement and test the bounded optional bridge without inventing a
playable guest handle. Stack-byte matching alone is insufficient.
