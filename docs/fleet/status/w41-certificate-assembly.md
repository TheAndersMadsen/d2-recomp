# w41-certificate-assembly

STATUS: done for owned build-time assembly; no launch activation or gameplay claim.
READY TO COMMIT (root only):

- tools/recomp/build_game.py
- tests/astra_wave41/test_cooperative_certificates.py
- docs/fleet/COOPERATIVE_CERTIFICATES.md
- docs/fleet/status/w41-certificate-assembly.md
- docs/fleet/outbox/w41-certificate-assembly.md

Inherited dirty build_game.py supplement-manifest implementation preserved;
pre-edit copy retained at build/w41-certificate-assembly/inherited-build_game.py.
No git writes, installs, other-owner edits, aggregate builds, real game access,
export/retranslation, or nested agents. No applicable AGENTS.md found in owned
ancestors/subtrees. All generated artifacts are authored/frozen copies under
the owned ignored build/w41-certificate-assembly tree.

Implementation: explicit cooperative CLI option; real emit_tu issuance; complete
function/alternate/thunk target coverage; strict old/missing/duplicate/mismatch
rejection; explicit exact-body hash-pinned native thunk audit declarations;
generated linked catalogue validation and real guest-session constructor.
Legacy default remains; cooperative retries require fresh output. CRT predicates,
CALLOTHER/LOCK and diagnostic-hook paths remain rejected. Arbitrary external
link-time native replacements are unsupported, not implicitly certified.

VERIFY (exact commands and actual output excerpts, 2026-10-07):

```
CC=gcc nice -n 10 python3 tests/astra_wave41/test_cooperative_certificates.py
FROZEN_RUN .../build/w41-certificate-assembly/run-gc5pe174
Ran 5 tests in 1.225s
OK
AUTHORED_CLI_ARCHIVE_PASS
REAL_SESSION_PASS entries=3 stop_guard=1
LINKED_OLD_ABI_REJECTED
LINKED_WRONG_FUNCTION_REJECTED
LIVE_DRIFT []

CC=clang nice -n 10 python3 tests/astra_wave41/test_cooperative_certificates.py
FROZEN_RUN .../build/w41-certificate-assembly/run-gqx76uq4
Ran 5 tests in 1.104s
OK
AUTHORED_CLI_ARCHIVE_PASS
REAL_SESSION_PASS entries=3 stop_guard=1
LINKED_OLD_ABI_REJECTED
LINKED_WRONG_FUNCTION_REJECTED
LIVE_DRIFT []

nice -n 10 python3 build/w41-certificate-assembly/run-gc5pe174/tools/recomp/test_build_game.py
Ran 26 tests in 2.554s
OK

python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

git diff --check -- tools/recomp/build_game.py
(no output; exit 0)
```

The two compiler runs were sequential, jobs=1, from frozen Python/C/header
closures; relevant generated/native C uses -Wall -Wextra -Werror. The final
post-test manifest comparisons also reported LIVE_DRIFT [] for both snapshots.
Full logs: build/w41-certificate-assembly/verify-gcc.log,
verify-clang.log, legacy-regressions.log. Frozen directories retain manifest.json,
generated sources, compiler dependency/object manifests, archives and harnesses.
The inherited build regression suite ran from the final GCC frozen tree, so
its writes also remained inside the owned ignored tree.

Not run: make poc test runtime, explicitly excluded by the worker's no-shared-
aggregate instruction. Root owns that integration verification.

NEXT: launch owner reviews exact input/output API and outstanding obligations in
COOPERATIVE_CERTIFICATES.md. No certificate is supplied for accepted legacy
canonical objects, production native overrides, global USER32/CRT or worker
capability. Obtain actual audits and complete cooperative translation coverage
before considering an independently authorized launch.
