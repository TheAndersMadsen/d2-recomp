# astra-float-reduce

Done: analysis, frozen replay, make poc/test/runtime tail and repo_guard clean.
Owned: docs/fleet/FLOAT_REDUCE_ASTRA.md, this status, matching outbox.
0x604fe0: replayed DE/PE mismatches; frozen post-bridge harness passes 4/4.
0x4b7180: non-float, seed 1, boundary-only liveness rejection at 20,000;
20,001 replay returns untriaged-liveness with unchanged comparator.
No production edits or proposed semantic patches; no comparator edits.
Exact commands, outputs, scope corrections and failed native probe are in outbox.
