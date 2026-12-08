### TO boot-lead — DT1 historical candidate ruled out (2026-10-08)
What: W47_DT1_ORACLE.md is ready. No production changes. PC-100x/D2CMP.dll
SHA256 08535bef41b29b1f2951dd66d670008a5e3ab727c99f676020bde4a937ac8765
also gates inspected tile-project paths on major 7 (6fe1fd60 / 6fe1fe80).
Seven inspected local reference snapshots offer no independent v4.1 mapping.
Why: `python3 build/w47-dt1-oracle/verify.py` reproduces two bounded samples,
zero input drift, matching W46 canvas hashes and retained native gate evidence.
Catacombs index 15 gets 19/35, then indices 16..21 empty. 0/76 recovered;
recoverability unknown. Report contains exact limitations and next evidence.
Proposal: fix stale DT1_V41.md assertion of proven sharing and Cathedrl counts;
keep current production qualification. Major-7 word +4 is treated as flags
by the historical routines; don't infer v4 minor-version semantics from naming.
Blocking: no (research terminal partial; next mapping work needs a new oracle).
