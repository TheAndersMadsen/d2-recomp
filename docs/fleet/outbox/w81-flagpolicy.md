# outbox — w81-flagpolicy

### TO glm2-flag-policy — PROPOSAL: cover dec/inc/neg (+ memory operand images) in flag_image_check  (2026-10-12)
What: tools/recomp/difftest/run.py `flag_image_check` — add a unary
branch (dec/inc/neg, full 32-bit reg dst, result-witnessed; CF
deliberately NOT demanded for dec/inc per SDM) and memory-operand
images (spec M2: dst None for X86_OP_MEM; M1: `src is not None` guard
in the sub/cmp branch). Exact theorems + conservative guards in
docs/fleet/FLAG_POLICY_DIVERGENCE.md (PROPOSALS).
Why: the canonical corpus's ONE DIVERGED row (d2client-widen6
`0x6fb9d08d` s2, `dec ebx` @ `0x6fb9d094`) is a proven stale-record
image that the landed policy cannot witness: first-hand repro on the
retained traces (build/w81-flagpolicy/repro.py) — landed
flag_artifact → None; proposed dec theorem → oracle SAT + lifted UNSAT
(OF requires 0 claims 1; PF requires 0 claims 1) → artifact record,
same shape as the five retained D2Client witnesses. Blast radius over
all 70 canonical generations: 1 row / 1 family; D 1 → 0, RA 35 → 36.
Blocking: no (the row is classified; this converts it honestly).
