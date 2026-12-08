# TRIGGER_MODE_WIDEN — the complete monster trigger map, S1–S4 (wave 44)
Status: DONE 2026-10-08. Suite: `tests/glm_wave2/trigger_mode_widen_test.py`
(11 unittests). Bench #27: the sweep lane's harness unchanged, widened by
the mode filter only — S1–S4 plus A3–A5 (proven absent). Parsers
READ-ONLY (runtime/src/animdata.c + cof.c; zero-init call sites).

## Corpus (real bytes, staged fresh per run from d2data.mpq via tools/mpq.py)
Monster COFs named token(2)+mode+wclass(3), modes S1/S2/S3/S4: 95 archive
entries → **94 unique files** (S1 67 / S2 16 / S3 8 / S4 3), **88
(token,mode) pairs, 70 tokens**, HTH-dominant (87 of 94). **A3/A4/A5/SQ
monster COFs: ZERO exist** — documented negative over all 911 monster COF
entries (full census incl. duplicates: A1 99 / A2 34 / BL 9 / DD 123 /
DT 131 / GH 87 / NU 163 / RN 10 / S1 68 / S2 16 / S3 8 / S4 3 / SC 13 /
TN 16 / TW 2 / WL 128 / XX 1). Evidence bar met by full coverage:
94/94 unique, 95/95 entries (denominators above). AnimData.d2 → 2,563
records, sha256 `61aa9cd0…d658` (cof-anim pin); sweep-lane staging
reflinked as second provenance, byte-identical. Oddity (A1 precedent
repeated): `vm\cof\vm\VMS1HTH.COF` is a second copy of VMS1HTH.COF.

## Method — fleet independent-cross-check rule (same as the sweep lane)
Embedded C harness (gcc AND clang, `-std=c11 -O2 -Wall -Wextra -Werror`)
parses AnimData + every COF with the SHIPPED parsers → facts JSON; an
independent Python reader (d2r/*.h doc-derived) re-parses the same bytes.
VERIFIED = agreement on EVERY field (18,946 per pipeline): header
(10) + layers (6/layer) + keyframes (F) + AnimData join (count, hash,
ALL records per name incl. 144 event bytes) + corpus-wide bucket audit
(2,563 × [block, d2r_animdata_hash(name)], both sides); the trigger
TABLE is built from BOTH sides, JSON-identical; the nested VMS1HTH copy
is C-parsed too (own facts doc) and cross-checked.

## Results (build/glm2-trigger-mode-widen/run-*/; rerun stable ×2 + compilers)
| check | result |
| --- | --- |
| C-vs-Python field agreement | 94/94 files +nested, 18,946 fields, 0 mismatches |
| trigger table C == Python | identical, sha256 `27e5b789…24ee` |
| events[144] tail zero / kf == events / frames == AD frames | 94/94 each |
| bucket == name hash (all records, both sides) | 2,563/2,563 |
| record pad u16 / COF header pad u16 zero | 2,563 + 94, none nonzero |
| gcc == clang == fresh-run facts sha256 | `9e429398…74c3d` (×3 identical) |
| truth tier | classifiers proven both directions (clean/tail/kf+bucket fixtures) |

## Trigger distribution in the new modes (nth0 facts)
Codes: 0x01 ×3 trigger frames, 0x02 ×14, 0x03 ×1; **76/94 rows have NO
trigger**; ≤1 trigger frame per row (A1/A2 allowed 2 — shape contrast).
Per mode: S1 {0x01:2, 0x02:10, 0x03:1}, S2 {0x01:1, 0x02:3}, S3
{0x02:1}, S4 none; single 0x03 row = TES1HTH {3:3}; all 18 triggered
rows pinned exact in the suite. Ranges: speed 40–256, frames 1–130
(BSS1HTH/BTS4HTH = 1, JAS2HTH = 130).

## The one classified violation (VMS1HTH, vampire — A1 mirror)
Strict nth0 rule flags exactly ONE row: `VMS1HTH rate_ne_speed_nth0`
(COF rate 160 vs nth0 speed 200). Same shape as the sweep lane's
VMA1HTH: two COF copies (standard 160 `1cbbb57d…`; nested 200
`9c2778e2…`, unknown1/box garbage — not zeroed like VMA1HTH's) and two
AnimData records (speeds 200/160, frames 17==17, events IDENTICAL).
Pairing: standard COF == nth1 (160), nested COF == nth0 (200); keyframes
equal the same events under both → the trigger row (frame 10→0x02) is
record- AND copy-independent; game-side nth selection stays out of
scope (bench #28).

## Merged map + honesty
A1/A2 (sweep lane): 132 files / 123 pairs / 90 tokens; S1–S4 (this lane):
94 / 88 / 70; ZERO name overlap — **complete monster A/S trigger map:
226 unique files, 211 (token,mode) pairs, 120 tokens.** Trigger-code
SEMANTICS stay out of scope; rate facts derived (speed·25/256), not
measured; priority tables and animation out of scope; the listing-
derived A1/A2 census re-asserts the sweep lane's 132/123/90 pins without
re-parsing their bytes; object COFs (1,106 entries) are not monsters.
Run: `python3 tests/glm_wave2/trigger_mode_widen_test.py -v` (SKIPs when
absent).
