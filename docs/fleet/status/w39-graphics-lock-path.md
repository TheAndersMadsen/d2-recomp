# w39-graphics-lock-path

STATUS: DONE — bounded native graphics integration audit and existing-boundary
fixture. Production integration remains absent; no playback/Glide claim.

READY TO COMMIT (root only):
- docs/fleet/GRAPHICS_LOCK_INTEGRATION.md
- tests/astra_wave39/graphics_lock_contract_test.c
- docs/fleet/status/w39-graphics-lock-path.md
- docs/fleet/outbox/w39-graphics-lock-path.md

Preserved inherited edits; production read-only. No git writes, nested agents,
install, private bytes, Ghidra, game runs, canonical rebuild or global aggregate.
No applicable AGENTS.md found in ancestor/subtree searches.

Verification actually run:
`python3 build/w39-graphics-lock-path/verify.py`

```
frozen: build/w39-graphics-lock-path/verify-amyw_9_c
gcc:   describe(slot 8) = f_7f801080
graphics boundary: 187/187 checks passed
scope: native indexed publication / cinematic stubs / palette present / stale mapped storage; no Glide lock or playback proof

clang:   describe(slot 8) = f_7f801080
graphics boundary: 187/187 checks passed
scope: native indexed publication / cinematic stubs / palette present / stale mapped storage; no Glide lock or playback proof

input drift: []
```

`python3 tools/repo_guard.py tree`
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Root rerun: those two commands. Portable compiler closure/commands are in the
integration document; exact frozen commands are in verify-amyw_9_c/commands.json.
Only this frozen closure is green. No sanitizer, global runtime or bridge test
was run. Twenty-two read-only evidence files are retained separately in
build/w39-graphics-lock-path/evidence-9a2_wf4l with manifest hashes.

Findings: native default modes 1/5; Glide 4 unchanged; native publication is
indexed base/width/height; cinematic slots 13–18 stub; close/uninstall leave
mapped bytes. Active w39 bridge consumes a host token but supplies no publisher.
Missing production work is a real graphics allocation context and lock-record
publisher, dynamic Glide module/procedure route and ABI confirmation, shared
arena gate adoption, plus format-aware packed presentation. Exact files,
functions and order are documented. Accepted gameplay uses a separately frozen
w22 closure; no adoption inferred from current source.

NEXT: assign the opt-in native allocation/lock-publication slice with actual
owner and bridge, before any game activation. Resolve remaining record fields,
callee ABI and wider Glide context dependencies before claiming Glide support.
