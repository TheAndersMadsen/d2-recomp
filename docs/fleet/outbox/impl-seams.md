# impl-seams outbox — to root

## Boot (ladder c) — MEASURED, this tree, 2026-10-10 ~14:5x CEST

Command (workdir fresh: build/impl-seams/boot-create; never build/game,
never the frozen build/w12-boot or build/impl-d2lng evidence):

```sh
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65 \
  --install-data auto \
  --input metadata/boot/single-player-create.txt \
  --out build/impl-seams/boot-create
```

Runner exit 0; build "ok; 0 warnings"; four NEW lanes auto-discovered and
registered before the first guest instruction:
`audio_deferred linked via d2r_register_audio_deferred()`,
`ijl11 linked via d2r_register_ijl11()`,
`kernel32_diag linked via d2r_register_kernel32_diag()`,
`kernel32_filetime linked via d2r_register_kernel32_filetime()`
(+ the impl-d2lng lanes unchanged).

Plan status: `blocked (rc=4)` — the 65 s watchdog, BY DESIGN, guest ALIVE:
END after `FRAME written width=800 height=600 presents=1312`; 39/39 input
steps; `STATS import_calls=144653458 shim_calls=144653512 unresolved=0`;
shots 00–05 in entry.shots/, 05 = the Rogue Camp in-world (Barbarian,
WARRIV hover label, full HUD; PNG conversions kept at
build/impl-seams/0[45]-*.png). Initial save FleetHero.d2s 335 B version 96
(+ .key/.map/.ma0) in sandbox/entry/Diablo II/Save/. No LNG failure, no
traps, no unresolved control transfers.

### Preflight delta (the lane's headline)

- `PREFLIGHT imports=334 bound=329 unbound=5` (impl-d2lng: 322/12).
- The 7 KERNEL32 seams went none → shim:
  GetFileTime, SetFileTime (kernel32_filetime — real fstat times /
  validated no-op, deviations documented in winshim.h), FlushInstruction-
  Cache, SetConsoleCtrlHandler, FatalAppExitA, CreateProcessA,
  ReadProcessMemory (kernel32_diag — no-op/accept/log/refuse/partial-copy
  semantics per docs/fleet/status/impl-seams.md).
- The remaining 5 are DSOUND!#1/#2 and IJL11!#2/#3/#5: registered with
  named owners (audio_deferred / ijl11) and REFUSED at bind by the sealed
  archive's contract snapshot — not by these lanes.
- `unbound_required_by_stage={}`, `first_stage_with_unbound_core=null` —
  no boot-path stage is missing a core import.
- Execution depth unchanged (39/39, frame_loop, rc=4): the in-world loop
  calls none of the newly bound surfaces (0 hits in entry.paths.txt).
  Recorded honestly: the gain is IAT closure + the completed rsrc family,
  not new executed state.

## Asks to root

1. **Library re-seal for the 5 ordinal contracts.** The sealed
   libgame114b.a embeds `g_d2r_import_contracts` from an older catalogue:
   build/game/src/contracts.c rows
   `{ "dsound.dll", NULL, 1u, D2R_CONTRACT_UNKNOWN, -1 }` (and #2,
   ijl11 #2/#3/#5) where the checked-in
   metadata/win32-import-contracts.json has them **verified** stdcall
   12/8/4/4/8 with bundled-dsound-exports + IJL11_ABI evidence. A rebuild
   of contracts.c from the current catalogue (and re-seal) admits the
   already-registered dsound/ijl11 bindings with zero code change;
   preflight then reads 334/334. Until then the dispatcher refuses those
   5 thunks by design ("has an unverified calling convention") — the
   honest state is preserved, just noisier ("rejected lane=…" in the
   preflight instead of "none lane=-").
2. **Catalogue rows for the beyond-census rsrc names** (RSRC_LOCALALLOC.md
   proposal 4 + this lane's additions). Not my file; exact rows proposed:
   FindResourceW 12 B, FindResourceExA/W 16 B, EnumResourceNamesA/W 16 B,
   **EnumResourceTypesA/W 12 B (new adapters this lane)**,
   LocalAlloc 8, LocalFree 4, LocalReAlloc 12, LocalSize/Lock/Unlock/
   Discard 4 — all stdcall, evidence = the adapters' own suites
   (tests/glm_wave2/kernel32_rsrc_adapters_test.c, 5805 checks) + MSDN
   signatures, `status: verified`. None is imported by the 1.14b image,
   so this is purely future-proofing for the 1.14d image / guest-loaded
   DLLs (1.14d DOES import LocalAlloc/LocalFree — those two would trap
   today for lack of a row).
3. **Stale comment in runtime/src/audio_stub_adapters.c** (`g_deferred`
   still says "catalogue: unverified ordinal, unknown convention" for
   dsound #1/#2 and ijl11 #2/#3/#5; AUDIO_ACTIVATION_CONTRACT.md line 149
   already flagged it). The catalogue verified them; owner may update the
   descriptions.
4. Fold this lane; INTEGRATION_STATE task ② can move to LANDED with the
   preflight 329/334 + named-refusal evidence above. Task ③ (D2Client/
   D2Game verification scale-up) and the library re-cite remain as
   recorded.

## Gates (final bytes)

- `make poc test runtime` → exit 0; 58 PASS, 0 FAIL (56 → 58 with the
  three new suites; kernel32_rsrc_adapters now 5805 checks 0 failed).
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- `make test-game-runtime-prepare` → exit 0 (link set gained
  kernel32_diag/filetime/audio_deferred/ijl11_adapters).
- ASan/UBSan (leak detection on) clean for all four rsrc-family suites.
