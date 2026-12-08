# w45-runtime_review — READY TO COMMIT

FILES:
- tests/astra_wave45/runtime_integration_test.c
- docs/fleet/W45_RUNTIME_REVIEW.md
- docs/fleet/status/w45-runtime_review.md
- docs/fleet/outbox/w45-runtime_review.md

VERIFY:
`python3 build/w45-runtime_review/verify.py` exited 0, frozen run
`build/w45-runtime_review/freeze-lyrzm2p2/`. Portable complete command is in
W45_RUNTIME_REVIEW.md; rerun that block if the ignored helper is absent.
GCC, Clang and ASan/UBSan each printed:

```text
PASS rollback integration: INCOMPLETE twice retains runtime/config/dispatch/audio/arena; no release hooks
GAP audio: close cleared owner with mapped page; retry unmaps=0; same-arena init refused
PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup
PASS resource PENDING: owner retained; explicit whole-arena fallback completes once
```

`LIVE_DRIFT=[]`; manifest HEAD differences are new owned test and inherited
resource header only. Input/output manifests and exact hashes in review doc.
`python3 tools/repo_guard.py tree`: repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
`git diff --check`: exit 0, no output.

STATUS: done (review/reproduction). Production read-only, inherited edits
preserved. No boots or global aggregate; those remain designated owners' work.

PROPOSALS: checked DirectSound retirement and checked binding close retaining
pending ownership; concrete files, behavior and acceptance in review doc.
Current composed lifecycle correctly retains resources on reported incomplete
worker/media/resource stages. No runtime-stop or whole-project completion claim.

NEXT: root assign audio retry ownership fix, then invert GAP assertions to
successful same-arena recovery and add object/PCM release fault cases.
