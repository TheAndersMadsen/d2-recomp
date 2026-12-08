# w32-cine-rate-review

STATUS: done. Independent rate/timebase, output reset and caller-layout review
found no material correctness issue. Production stayed read-only.

READY TO COMMIT:
- `tests/astra_wave32/cine_rate_review_test.c`
- `docs/fleet/CINE_RATE_REVIEW.md`
- `docs/fleet/status/w32-cine-rate-review.md`
- `docs/fleet/outbox/w32-cine-rate-review.md`

VERIFY:
`nice -n 10 python3 build/w32-cine-rate-review/verify.py`

```text
gcc compile exit 0
cine_rate_review: PASS (5 boundary clocks, early cache reset, 20-byte caller guards)
clang compile exit 0
cine_rate_review: PASS (5 boundary clocks, early cache reset, 20-byte caller guards)
Source drift: []
```

Frozen run: `build/w32-cine-rate-review/verify-0g3vr_hx`; per-compiler exact
command JSON, logs and three-file hashes retained there. Both lanes use UBSan
and strict warnings, sequential nice-10 compilation. Orchestrator can rerun
the command above locally or use the portable commands in the review document.

`nice -n 10 python3 tools/repo_guard.py tree`:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

PROPOSALS: none required. Consumers must rebuild for the documented native
12-to-20-byte layout change; external precompiled callers were not inspected.
NEXT: root can accept this focused review with existing broad/real evidence.
No aggregate/canonical rebuild, bridge edits or repeat private decode.
