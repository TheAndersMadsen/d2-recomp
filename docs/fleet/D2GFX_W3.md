# D2GFX_W3 — the D2Gfx.dll w3 round: the 11 over-200 census bodies

**Lane:** glm2-d2gfx-w3 (root direct landing; the launched lane stalled
pre-write — the same r1 signature — so root ran the corpus from the w2
evidence tree in place).

**Provenance:** whole-binary p-code export from the persistent project
`d2gfx114b-b44` (6s reuse), the 11 over-200 census bodies (222..595
insns) extracted to `w3/d2gfx_w3_pcode.jsonl`, prepared corpus +
sandbox/pe reused from the w2 tree. Lifter `7610c85fe06bfbf1…` (the
shr-record-repair succession).

## Result (w3-run1..3, prefix 20001, seeds 4, x3 verdict-identical)

| category | rows |
|---|
| VERIFIED-IDENTICAL | 8 |
| CLASSIFIED DIVERGED | 1 |
| UNTRIAGED-LIVENESS | 2 |
| **total** | **11** |

The verified-deadflag wrapper re-run (`w3-ver-20001`/`-ver2-20001`, x2
identical): **both UL rows verify pass-deadflag** — the family's
non-CJ census closes at **277/278 with the one row classified
DIVERGED** (the SHL-record emit defect class).

## The classified DIVERGED: 0x6faa1970 (seed 3, SHL-record @ 0x6faa198b)

`shl eax, 5` — Ghidra's SHL flag-record computes SF via the
`count==1 → old<0` special case (same approximation family as the
storm SHR row; count=5 here). The oracle is result-based (SF/ZF/PF
from the shifted value) — matching the shr-record repair's semantics.
The SHL twin of `find_shr_of_fixes` is the named next lifter
succession; until it lands, the row is a classified DIVERGED.

## Canonical fold

refresh-13 (root): D2GFX_W3 folds — canonical
5,376 → **5,387 rows / 51 families / 22 PEs** (VD 73, UL 146, RA 45).
D2Gfx family census: **277/278 non-CJ** (the CJ body permanently
gapped).

## refresh-16 resolution (root, 2026-10-10): the 0x6faa1970 fail was
prefix-budget, not the SHL record

The docstring's SHL-record theory is SUPERSEDED. Root cause of the
seed-0 fail: the dead-flag elision cascade (SHL 0x6faa198b PF/OF,
SHL 0x6faa1990 OF/PF, ADD 0x6faa1993 CF/OF/SF/ZF/PF — each provably
redefined before any read; the liveness solver keeps every exit
all-flags-live) leaves stale flag IMAGES at instruction boundaries,
and `dead_flag_prefix` accepts an interval only with an overwrite
witness — seed 0's PF interval opened at the 20001-instruction cut.
At prefix 60001 the intervals close: 0x6faa1970 re-witnesses
untriaged-liveness (w3-run4-lp + w3-run5-lp, x2 verdict-identical,
current lifter 7d15b2ff, all 10 other rows unchanged). Any stale-image
consumption would surface as a pc/register/write/call difference;
there is none. The canonical cites w3-run4-lp: 11 rows = 8 V + 3 UL +
0 DIVERGED.
