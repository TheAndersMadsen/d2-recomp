# w47-dt1-oracle — terminal partial

Bounded research complete. 0/76 recovered; independent v4.1 mapping remains
unestablished. Local PC-100x/D2CMP.dll has two inspected major-7-only project
entry points (6fe1fd60 / 6fe1fe80); seven local reference snapshots yield no
v4.1 mapping. Two real samples reproduce Catacombs 15 populated/1 partial/6
empty and gargtrap 1 populated; no production edits or guessed pixels.

READY TO COMMIT:
- docs/fleet/W47_DT1_ORACLE.md
- docs/fleet/status/w47-dt1-oracle.md
- docs/fleet/outbox/w47-dt1-oracle.md

VERIFY from repository root:
`python3 build/w47-dt1-oracle/verify.py`
Output: frozen input drift=0; bounded real samples=2; recovered tiles=0;
pixel oracle=NOT ESTABLISHED. Historical DLL indexed/analyzed; Ghidra SHA256
matches frozen file; both major-7 gates confirmed. One serial nice-10 GCC
build, existing authored W46 cases PASS. Canvas FNVs 427e73f5 / 3ad14a52 match W46.
`python3 tools/repo_guard.py tree`
Output: repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

Private evidence: build/w47-dt1-oracle/. No broad acceptance claim.
NEXT: independently attributable major-4-capable exporter/loader or original
render with tile identity. Do not reuse the inspected DLL as a v4.1 oracle.
