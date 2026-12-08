# w47-tbl-hash — DONE / READY TO COMMIT

Research deliverable complete; production tbl.c/h unchanged. True signed-byte
ELF-style hash and lookup ABI recovered in installed 1.14b and 1.14d.
Original-engine probes: 120 hash vectors, 30 helper cases, 8 wrapper cases,
58 selected real-record lookups plus 58 hash calls. Authored model finds
24,238/24,238 named records in six W45 hash-identical tables. Original
engines resolve all five patch stored-hash mismatches, including index 959.
No callee stubs; no boot, compiler, CRC work or shared build outputs.

READY TO COMMIT exact files:
- docs/fleet/W47_TBL_HASH.md
- docs/fleet/status/w47-tbl-hash.md
- docs/fleet/outbox/w47-tbl-hash.md

Private evidence only: build/w47-tbl-hash/ (never commit).

Re-run:
```
nice -n 10 build/venv/bin/python build/w47-tbl-hash/verify.py
python3 tools/repo_guard.py tree
```
Last actual verification: FROZEN 16 hashes, input drift none; all probe groups
PASS; real named model 24238/24238; repo_guard clean (0 violations).
Full exact output is in W47_TBL_HASH.md. No aggregate acceptance claimed.

Next: assign production hash/probe repair and independent regression update.
