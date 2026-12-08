# impl-contracts outbox — to root

## Result

Task ③ done: preflight **334/334 bound** ×2 (was 329/334), `unbound_required_by_stage={}`,
39/39 steps, Rogue Camp render intact, gates 59 PASS / 0 FAIL. Full detail in
docs/fleet/status/impl-contracts.md.

## New canonical library hash (for the "Library re-cite" task)

The re-seal changed build/game/libgame114b.a:

- before: `527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c`
  (the hash INTEGRATION_STATE cites; backup kept at
  build/impl-contracts/reseal/libgame114b.a.before-reseal)
- after: **`c4b272536294c60767f48ce2f0037a169622c1a5c3ea991b450b776b64ccbea1`**

RECOMP_STATE's canonical cite should land on the AFTER hash (the before cite
was already stale per your own task note). Member-level proof that nothing but
contracts.o moved: build/impl-contracts/reseal/members_before.txt /
members_after.txt + the byte-compare in the reseal script run (78 members,
exactly one delta). build/game/build_report.json gained an additive
`contracts_reseal` record (method, catalogue sha, before/after hashes);
the overlay history fields are untouched.

## Findings (things I had to decide; veto window open)

1. **Mechanism divergence (important).** "The prepare target" does not
   regenerate contracts.c — `test-game-runtime-prepare` is a unit test of the
   host prepare path. The real generator is build_game.py's
   `emit_contracts()`. More importantly, the sealed library is a **bounded
   overlay** (see its build_report.json `rebuild_note`): a full
   `make game` regeneration today would (a) miss the deleted
   `build/ghidra/game114b_gaps.jsonl` (the whole build/ghidra tree is gone),
   (b) find zero cached `.o` files in build/game/obj (manifests only), and
   (c) produce hash-suffixed member names unlike the archive's plain names —
   i.e. it would silently drop the w19–w22 recovery overlay. I therefore
   sealed the way the artifact itself documents: bounded member replacement
   ("Bounded archive replacement; base report binds unchanged members"),
   swapping only contracts.o. If you want a faithful full re-lift later, the
   rebuild_note's supplement list needs the gaps file recovered first.
2. **One test constant moved** (the only non-data file): the wave-1 count pin
   in tests/glm_wave1/abi_contract_test.py:86, 334 → 343. Forced by the
   ordered data edit; without it `make test` (inside your gates) fails.
3. **The outbox proposal I inherited actually lists 14 beyond-census names,
   not 9.** My orders said 9 and named them; I added exactly those 9. Still
   registered-but-rowless from impl-seams' proposal: LocalReAlloc 12,
   LocalSize/LocalLock/LocalUnlock/LocalDiscard 4 (all stdcall, adapters in
   the kernel32_rsrc lane). 1.14b imports none of them; 1.14d imports
   LocalAlloc/LocalFree (now covered) but not these five. A 5-row follow-up
   would clear the remaining UNKNOWN_IMPORT warnings in the adapter auditor.
4. impl-seams' ask 3 (stale `g_deferred` comment in audio_stub_adapters.c)
   remains open for that lane's owner; I did not touch runtime code.

## Suggested next checks (not run; outside my gates)

- `python3 tools/recomp/test_adapter_contracts.py audit` — with the 9 rows the
  nine kernel32_rsrc registrations should convert from UNKNOWN_IMPORT warnings
  to clean contract checks.
- RECOMP_STATE re-cite to the after hash above; then INTEGRATION_STATE task ③
  can read LANDED and task ④ (D2Client/D2Game scale-up) is next in the chain.

## Gates (final bytes)

- `make test-game-runtime-prepare` → exit 0.
- `make poc test runtime` → exit 0; 59 PASS / 0 FAIL; rsrc suite 5805/0.
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- `python3 tools/recomp/import_contracts.py validate` → 343 contracts;
  328 verified, 15 partial, 0 unverified.
- Boot ×2 from build/impl-contracts/{boot-create,boot-create-x2}: 334/334,
  {}, null, 39/39, rc=4 watchdog (by design), unresolved=0, save 335 B,
  tree_stable=true.
