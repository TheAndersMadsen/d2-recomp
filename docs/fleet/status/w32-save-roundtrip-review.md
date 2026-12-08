# w32-save-roundtrip-review

STATUS: done. Independent strict full-save field preservation, input ownership,
controlled edit and checksum-ownership review passed on both sealed saves.
No concrete runtime defect; D2S.md item-flag offset correction proposed in outbox.
No global aggregate or game execution. Original/live/frozen drift: 0.

READY TO COMMIT:
- tests/astra_wave32/save_roundtrip_review.py
- docs/fleet/SAVE_ROUNDTRIP_REVIEW.md
- docs/fleet/status/w32-save-roundtrip-review.md
- docs/fleet/outbox/w32-save-roundtrip-review.md

VERIFY (repository root):
```sh
python3 tests/astra_wave32/save_roundtrip_review.py
python3 tools/repo_guard.py tree
git diff --check -- tests/astra_wave32/save_roundtrip_review.py docs/fleet/SAVE_ROUNDTRIP_REVIEW.md docs/fleet/status/w32-save-roundtrip-review.md docs/fleet/outbox/w32-save-roundtrip-review.md
```
Actual focused output:
```
PASS target, five tables, two sealed saves and exact cross-save differences
PASS gcc: 2/2 field/ownership/roundtrip cases; 2/2 independent edited-byte and checksum oracles
PASS clang: 2/2 field/ownership/roundtrip cases; 2/2 independent edited-byte and checksum oracles
PASS original/live/frozen drift: 0
```
Evidence: build/w32-save-roundtrip-review/run-322mv6c3/.
Compilers: sequential nice10 GCC/Clang C11/O1/g/Wall/Wextra/Werror; no diagnostics.
Private artifacts required; no broader save or gameplay acceptance claim.
NEXT: owner corrects documentary offsets; any town-save/reload acceptance stays
with w31-town-exit, aggregate with w29-build-register.

Repository checks: `python3 tools/repo_guard.py tree` returned
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
The scoped `git diff --check` above exited 0 with no output.
