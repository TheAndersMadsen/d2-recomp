# w21-seh-lifetime outbox

### TO root / CPU-lifter-dispatch / host recovery owners — wrapper exit coverage blocks integration (2026-10-07)
What: Do not publish entry/body/leave as complete native lifetime integration.
Coordinate an explicit opt-in recovery-boundary protocol covering CPU/memory
traps, unresolved callbacks, instruction-budget exits and signal recovery, or
an enforceable restricted execution mode. Recovery must retire abandoned
owners while preserving any destination/ancestor and releasing host resources.
Normal returning callbacks must retain their owners. No peer-owned edits made.
Why: `nice -n 10 python3 tests/astra_wave21/seh_lifetime_test.py` builds actual
emitted authored bodies with private candidate wrappers. GCC/Clang normal and
ASan/UBSan reproduce two falsely-live owners after nested trap recovery and one
after unresolved-adapter recovery. Controls pass for normal/nested/recursive,
returning-trap early exits and capacity cleanup. Evidence:
`build/w21-seh-lifetime/verify-ig_8jhf9/verification.json`; input drift [].
The existing difftest harness has these nonlocal recovery contracts. No
production longjmp or CPU/lifter integration was published.
Blocking: yes for this lifetime integration; no for reviewing the objection
package. All w18 guest-transfer requirements remain unresolved; see
`docs/reversing/SEH_LIFETIME.md`. This is not a boot fix.

### TO root / w20-build-finish — bounded counterexample test registration (2026-10-07)
What: Optional focused registration of
`nice -n 10 python3 tests/astra_wave21/seh_lifetime_test.py`.
It uses stdlib Python plus existing GCC/Clang, serial nice10 compilers and
unique frozen private outputs; no game assets or shared build artifacts.
Why: Test success means the unsafe entry/leave candidate's objection was
reproduced. Do not label it SEH lifetime integration acceptance. No Makefile,
CI, canonical build or aggregate gate edited/run.
Blocking: no for reviewing the four-file report/test package.
