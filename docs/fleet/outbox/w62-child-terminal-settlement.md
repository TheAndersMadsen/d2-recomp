### TO root — W61 child terminal blocker reproduced; narrow settlement proposal (2026-10-08)

What: Review `docs/fleet/W62_CHILD_TERMINAL_SETTLEMENT.md`. Proposed host-only
`d2r_thread_group_settle_terminal(owner, arena)` attaches copied allocation
obligations to arena metadata only after all actual child joins; keeps the
existing barrier responsible for group/member reference discharge. A separate
opt-in bridge inside runtime quiesce is needed before the blocked composition
fence. Keep primary whole-arena authority transfer gated on RETIRED.

Why: `nice -n 10 timeout 480 python3 build/w62-child-terminal-settlement/recipe.py`
ran serial GCC/Clang/ASan+UBSan, six builds and twelve cases, all exit 0. Evidence
`build/w62-child-terminal-settlement/verify-7wxkkxmz/` includes the exact private
experimental diff and manifests. Real baseline output:

```text
REPRO terminal: join_attempts=2 actual_joins=1 stack_span=65536 TEB=retained barrier=INCOMPLETE retries=3 end=BUSY
PASS private settlement: refusals + allocation retry; group refs drained; surviving handle reset; destroy failure retained receipt; success released once
LIVE_DRIFT=[]
FAILED=[]
```

Blocking: yes for whole-graph terminal child cleanup acceptance; no for the W61
explicitly child-free authored primary-host slice. No production files changed.
Prototype is not integrated and does not waive producer/media fences. Required
production tests and retry/refusal semantics are enumerated in the report.
Root alone commits the three completed documentation files in status; private
sources/evidence stay under the owned build lane.
