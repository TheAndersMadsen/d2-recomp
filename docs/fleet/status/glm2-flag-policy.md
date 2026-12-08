# status — glm2-flag-policy (wave 44)

Lane: record-time flag self-consistency for the difftest comparator
(docs/fleet/FLAG_POLICY.md). The 9 cumulative gameexe DIVERGED rows were
hypothesized to be budget-edge record artifacts (flags UNSAT for the
record's own operand images). Implemented in tools/recomp/difftest/run.py
(owned): `flag_spec` (capstone -> plain operand data), `flag_image_check`
(closed conservative ISA-theorem set: zero-forcing xor/sub/cmp r,r,
logic reg forms, add, sub/cmp, shifts with decoded count), `flag_artifact`
(stream-identical traced pair + first differing flag image UNSAT on the
lifted record while the oracle record is SAT), `record-artifact` verdict
(RANK 2.5, own count, never DIVERGED, never VERIFIED-*),
`artifact-log.jsonl` per workdir, tests/glm_wave2/flag_policy_test.py
(19 fast tests).

Result: fresh controlled rerun of all five gameexe rounds (same frozen
inputs + wrappers; ONLY run.py differs — pristine control vs patched):
309 VERIFIED / 21 UNTRIAGED / 8 DIVERGED -> 309 VERIFIED / 24 UNTRIAGED
/ 4 RECORD-ARTIFACT / 1 DIVERGED. Of the 8 fresh DIVERGED rows: 4 ->
record-artifact, 3 -> untriaged-liveness (one proven-artifact seed each),
1 (float 0x0069d0be, fistp STORE) stays a real fail — not the flag
class. The frozen roll-up's 9th row (widen1 0x604fe0, DT-010) passes
today under the fresh fp80 wrapper (upstream sw-exact fix). Frozen
9 DIVERGED -> 1. Verified count unchanged — no comparator weakening.
compare.py untouched (read-only per brief).

VERIFY: flag_policy_test (19 OK); all twelve difftest-adjacent suites
green; build/glm2-flag-policy/rollup.py base|flag; repo_guard clean.
No boot, no git writes, priv/ read-only, Python stdlib only; unique
dirs under build/glm2-flag-policy/.
