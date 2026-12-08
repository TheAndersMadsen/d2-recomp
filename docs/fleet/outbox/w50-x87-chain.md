# w50-x87-chain outbox

### TO root — bounded real-callee lift prerequisite (2026-10-08)

What: authorize a separate owner to create/reuse a bounded 0x67a140 + 0x40b330
+ 0x40b350 lifted chain against the actual table at 0x707800. This lane did
not relift or change production/comparator files. Preserve the baseline FAIL.

Why: `python3 -B build/w50-x87-chain/verify.py` reports four valid original
chains with 184 actual calls and 77 pairs each. Retained constant-1 lift passes
its matching model but differs from original in all 77 pairs and takes 1052
calls. No retained real callee C bodies were found. See W50_X87_CHAIN.md for
concrete object and wrapper preconditions and private hashes.

Blocking: yes, for full original-versus-lifted chain acceptance; no, for
committing this research and authored test closure.

### TO fp80-oracle-owner — independent empty-stack reference (2026-10-08)

What: independently validate tag occupancy and masked/unmasked x87 stack
faults before implementing changes in fp80/lifter/oracle. Do not imitate
Unicorn's stale physical-slot behavior as an arithmetic repair.

Why: `nice -n 10 build/venv/bin/python -B tests/astra_wave50/x87_chain_test.py`
passes three authored checks and records empty-tag FISTP storing retained 1
with SW=0 on Unicorn 2.1.4. Actual original game callees balance their pushes
and avoid this empty-stack path for all four concrete objects. Existing
missing-return stubs expose the issue; four-byte cleanup alone is insufficient.

Blocking: no for this report; yes for architectural stack-fault acceptance.
