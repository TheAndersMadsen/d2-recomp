# w64-accepted-test-index

STATUS: done — READY TO COMMIT (root alone commits).

Task: documentation maintenance only. Indexed the three accepted focused Make
targets (`test-primary-adapter`, `test-cine-install`,
`test-build-registration`) anchored to committed `863156c`, from source
reading + text checks. No compiler, fixture execution, or fault injection was
run by this lane; no game-activation or broad-pass claim is made.

Exact completed file list:
- docs/fleet/W64_ACCEPTED_TEST_INDEX.md
- docs/fleet/status/w64-accepted-test-index.md
- docs/fleet/outbox/w64-accepted-test-index.md

Private evidence (gitignored, not in ready list):
- build/w64-accepted-test-index/verify.py
- build/w64-accepted-test-index/run-20261008T093927Z/ (final, 27/27 PASS)
- run-20261008T093741Z and run-20261008T093845Z retained honestly: superseded
  failed harness runs (HEAD moved to 119e6cc mid-run; a mischaracterized
  anchor-tree assertion).

Root verification commands:
```sh
nice -n 10 timeout 180 python3 -B build/w64-accepted-test-index/verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

Last verified: verify.py exit 0, `PASS W64 text verification` (27 PASS,
RESULT_SHA256=e530514a995e1106066f4eaa3cb462d4d2069c3b776ad53ecd67bee8f7a71427,
run-20261008T093927Z). repo_guard: clean — 0 violations.

Key indexed facts (all source-grounded):
- Anchor 863156c: Makefile block lines 1207-1220 byte-identical in worktree
  (SHA256 6390187f…); recipes byte-identical to acceptance commits
  (primary 89de8898… @1bca787, cine 251a640b… @20ffe9a,
  registration gate 29dd4d96… @863156c).
- Coverage: gcc+clang+clang ASan/UBSan halt-on-error matrices in both recipes;
  registration gate default mode compiles nothing (--execute re-runs both).
- Limits: authored fixtures only, no assets/boot/activation; cine decoder is a
  test seam, not codec evidence; neither C fixture is CI-covered.
- Pending vs committed: W62 apple_resources committed as 119e6cc on top of the
  anchor; kernel32_rsrc_adapters.{c,h} still worktree-pending;
  tests/astra_wave62/primary_host_* untracked. None are in either compiled
  closure or included by closure sources; none carry acceptance evidence from
  these targets.

No production edits, git writes, nested agents, schedules, external
communication, or boots. No cross-owner change needed.
