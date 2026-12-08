# Combat reload evidence (sealed w36, packaged w38)

Concise tracked reference to root's accepted one-kill/reload proof
(docs/fleet/status/w36-combat-reload.md, TERMINAL). Every number below was
verified against the sealed artifacts; nothing here regenerates a seal,
re-runs the game, or copies private bytes. The portable read-only integrity
checker is `tests/astra_wave38/test_combat_reload_evidence.py`.

## Where the evidence lives (gitignored build/ output)

- Sealed source session: `build/w33-combat-observation/observe-0xvelqfy/`
  (663-row `artifact-seal.json`, 389-row `manifest.json`).
- Reload session: `build/w36-combat-reload/<run>/`, run named by
  `active.txt` (`reload-sh4st9x9`); 620-row `artifact-seal.json`.
- Root's ignored helper verifier: `build/w36-combat-reload/verify.py`,
  full output in `verify-final.log`. The tracked checker exists so evidence
  verification does not depend on that ignored helper.

## Seals, closure and inputs

- Reload artifact seal: 620 rows, every sha256 re-verified against the
  sealed bytes in place.
- Predecessor w33 observe seal: 663 rows, all unchanged.
- Frozen closure manifests: 389 rows each, path-for-path identical; hashes
  differ from the sealed w33 manifest at exactly one entry,
  `platform/host/boot_probe.c` — the private XP observer swap
  (combat-observer.c → xp-observer.c, replacement verified textual and
  unique). Frozen w22 runtime closure otherwise unchanged.
- Canonical `build/game/libgame114b.a` (frozen copy):
  sha256 `7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`.
- Seven recovery overlays present
  (`build/game/recovery/w19-input-state-0`, `w20-input-state-2`,
  `w21-input-state-1`, `w21-input-state-3`, `w21-input-state-4`,
  `w22-gfx-unit-type-switch`, `w22-unit-type-creation`, each `recovery.json`).
- Full 8-file combat output state copied byte-exact into the fresh session
  (save set, `default.key`, logs, `registry.txt`); the sealed w33 source
  state is still byte-identical (`input-state.json`).
- Reload route is the sealed w33 route with the combat block replaced by one
  idle `wait presents 60` + `shot reload-stable`; no new combat scripted.
- `registry.txt`: 9 lines, replay-input byte-identical to the frozen output
  state (registry unchanged by the session).

## Live observations (read-only private XP observer, presents counters)

Three XP reads of layer-0 stat key `0x000d0000`, value 33 (XP33), same
identity throughout: unit `7e1c2500`, class 4 / id 1 (level 1 Barbarian,
SaveHero), tile 4873,4228, Rogue Encampment (area id 1), path
`7edf6c00`, statlist `7e1b6300`, owner = stat owner = unit, sorted unique
stat count 21, stat13 metadata shift 0 / min 0:

| presents | label         | meaning                          |
|----------|---------------|----------------------------------|
| 762      | loaded-world  | after fresh load of sealed state |
| 822      | reload-stable | stable after reload window       |
| 843      | pause         | paused before save/exit          |

Post-save world observation is cleared (`unit=00000000`); the planned
exit-result shot does not exist and is not claimed.

## Save proof (independent bitstream + full parser)

- Input save `SaveHero.d2s`: 985 bytes, XP33, sha256
  `588353d19ab0ab74460694bc1e05b5630f5afa9070f855c808aea760f63564a5`,
  checksum 920034035.
- Re-saved output: 985 bytes, XP33, sha256
  `a35130b153e49ae07c9d4cce31a35133fc45d186980cdb76180012df5e92320b`,
  checksum 920035315.
- All twelve saved character stats unchanged (stat 13 = 33 in both). The two
  files are not byte-identical: they differ at offsets 13, 48, 49; each
  separately full-parses and byte-exact roundtrips.
- Both header checksums recompute; name `SaveHero`, class 4, level 1.

## Exit boundary

One bounded run (180 s, no timeout): rc 0, `KERNEL32!ExitProcess` args
`00000000` (ExitProcess(0)), unresolved imports 0, complete stable
provenance (55 frozen inputs), strict mode off with the sole recorded reason
`status guest-exit`. No `COMBAT_INVALID` in the run output.

## Captures

Seven actual screenshots, all pixel-exact against their PPM sources
(`observe-png/manifest.json`): `00-main-menu`, `01-saved-character-list`,
`02-loaded-world`, `03-reload-stable`, `04-pause`, `05-save-exit` and
`entry.frame`. Character list, world, pause and save-exit frames were
visually inspected; save-exit shows the main menu with player/client units
cleared.

## Manifest integrity vs parser behavioural verification

These are different claims and must not be conflated:

- **Manifest integrity** is what the tracked checker re-proves today: seals,
  manifests, captures and save records match their recorded hashes/values,
  and the recorded logs are internally consistent.
- **Parser behavioural verification** was executed once by the frozen
  accepted parser during the w36 run: GCC and Clang each passed 12/12 full
  parses with byte-exact roundtrips including strict reject-unknown, no
  partial parsing (`save-verification/gcc.log`, `clang.log`). The tracked
  checker re-reads those logs; it does not re-execute the parser.

## Scope

This is one SaveHero kill/reload/resave session against the sealed w33
combat output. It establishes live XP33 persistence across one reload and a
faithful re-save. It is not campaign, general persistence, combat-system,
audio, cine or runtime-shutdown acceptance, and never infers game completion.

## Re-verify (read-only)

```
python3 tests/astra_wave38/test_combat_reload_evidence.py
```

Hashes the sealed evidence in place and prints PASS lines per section; never
writes, never regenerates. Without the ignored evidence (fresh checkout) it
skips with an explicit reason and claims nothing; `--require` turns absence
into failure. Observed output on the sealed tree is pasted in
`docs/fleet/status/w38-reload-evidence.md`.
