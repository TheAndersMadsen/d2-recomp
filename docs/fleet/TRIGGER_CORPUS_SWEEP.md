# TRIGGER_CORPUS_SWEEP — AnimData trigger tables, monster A1/A2 corpus (wave 44, glm2-trigger-corpus-sweep)

Status: DONE 2026-10-08. Suite: `tests/glm_wave2/trigger_corpus_sweep_test.py`
(11 stdlib unittests). Extends the attack-mode lane's single-token proof to
corpus scale via the landed parsers (animdata.c + cof.c READ-ONLY;
zero-init call sites kept as good practice — cof.c's validity tag suffices).

## Corpus (real bytes, staged fresh per run from d2data.mpq via tools/mpq.py)

Every monster COF named token(2)+mode(A1|A2)+wclass(3), all weapon classes:
133 archive entries → **132 unique files** (98 A1 + 34 A2), **123
(token,mode) pairs, 90 tokens** (HTH 118 / 1HS 6 / BOW 2 / 2HS 2 / 2HT 1 /
1HT 1 / FGT 1 / MGK 1). SQ monster COFs: **zero exist** (documented
negative). AnimData.d2 → 2,563 records, sha256 `61aa9cd0…d658` (cof-anim
pin); reflinked attack-lane staging as second provenance, byte-identical
(asserted). Oddity: `vm\cof\vm\VMA1HTH.COF` is a second copy of
VMA1HTH.COF — same 480 B, different bytes (`3b18948b…` vs `1f6e1164…`).

## Method — fleet independent-cross-check rule

Embedded C harness (gcc AND clang, `-std=c11 -O2 -Wall -Wextra -Werror`)
parses AnimData + every COF with the SHIPPED parsers → facts JSON; an
independent Python reader (from the d2r/*.h docs) re-parses the same
bytes. VERIFIED = agreement on EVERY field: header (10) + layers (6/layer)
+ keyframes (F) + AnimData join (count, hash, ALL records per name:
frames/speed/block/index + 144 event bytes) + corpus-wide bucket audit
([block, d2r_animdata_hash(name)] × 2,563); the trigger TABLE is built
from BOTH sides and must be JSON-identical before anything is claimed.

## Results (build/glm2-trigger-corpus-sweep/run-*/; rerun stable ×2 + compilers)

| check | result |
| --- | --- |
| C-vs-Python field agreement | 132/132 files, 25,510 fields, 0 mismatches |
| trigger table C == Python | identical, sha256 `c590e96f…` |
| events[144] beyond frames_per_dir zero | 132/132 rows |
| COF keyframes == events; COF frames == AnimData frames | 132/132 both |
| bucket == name hash (all records, both sides) | 2,563/2,563 |
| record pad u16 / COF header pad u16 zero | 2,563 + 132, none nonzero |
| gcc == clang == fresh-run facts sha256 | `7e347c78…` (×3 identical) |
| truth tier | classifiers proven both directions: clean→[], tail→[tail_nonzero_nth0], kf-mismatch+wrong-bucket→[kf_ne_events_nth0, bucket_ne_hash] |

## The corpus trigger table (facts only)

Codes: 0x01 ×89 trigger frames, 0x02 ×29, 0x03 ×3; **14/132 rows have NO
trigger**; ≤2 trigger frames per row. 0x03 rows: 10A1HTH {14:3, 17:1},
10A2HTH {16:3, 18:1}, 13A1HTH {14:3, 17:1}. Cross-lane pins vs
ATTACK_MODE_TRIGGERS.md re-asserted: MPA1HTH (`f179e1cc…`, 18f @192,
frame 6→0x01); MPA2HTH (`cca7ee97…`, 17f @184, frame 7→0x02). Ranges:
speed 120–260 (fps 11–25), frames 2–38, cycle 2,000–38,000 ms.

## The one classified violation (VMA1HTH, vampire)

Strict nth0 rule flags exactly ONE row: `VMA1HTH rate_ne_speed_nth0` (COF
rate 232 vs nth0 speed 256). Root cause: archive AND AnimData both carry
duplicates — two COF copies (standard 232 `3b18948b…`; nested 256
`1f6e1164…`, box/unknown1 zeroed) and two AnimData records (block 249,
speeds 256/232, frames 17==17, events IDENTICAL). Pairing: standard COF
== nth1 (232), nested COF == nth0 (256); keyframes equal the same events
under both → the trigger row (frame 8→0x01) is record- AND copy-
independent; game-side nth selection out of scope. Five more VM names
(DD/DT/GH/NU/S1/WL) also carry duplicate records, with divergent speeds.

## Honesty notes

Trigger-code SEMANTICS stay out of scope (attack-lane proposal 3 open);
rate facts derived (speed·25/256; 256000/speed ms), not measured — no
clock; priority tables not re-cross-checked here (cof-anim's lane);
animation out of scope (ATTACK_MODE_TRIGGERS.md). Run: `python3
tests/glm_wave2/trigger_corpus_sweep_test.py -v` (SKIPs when absent).
