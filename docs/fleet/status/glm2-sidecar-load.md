# glm2-sidecar-load — wave 44

State: **DONE (design + characterization; no production edits)** (2026-10-08).

## Deliverables

- `docs/fleet/SIDECAR_LOADING.md` (120 lines): evidence + binding design +
  failure modes + unapplied owner diffs.
- `tests/glm_wave2/sidecar_loading_test.py`: synthetic-only characterization
  of the pe_image+dispatch sidecar surface; gcc AND clang, `-Wall -Wextra
  -Werror`; unique run dirs under `build/glm2-sidecar-load/`; never reads
  `priv/`; Python stdlib only.

## Findings (evidence)

- 1.14d Game.exe imports the sidecars **statically in its IAT**: BINKW32 ×9
  by decorated name, SMACKW32 ×6 by name, IJL11 ×3 ordinal-only (#2/#3/#5).
  Sidecar-name strings occur exactly once each — inside the import
  descriptor name table; no dynamic-load path exists for them.
- **Ordinal identity evidence** (sidecars' own export tables, read-only):
  ijl11 #2/#3/#5 = `ijlInit`/`ijlFree`/`ijlWrite` (JPEG *encode/capture*;
  decode `ijlRead` #4 is NOT imported) — corrects ADAPTER_DEBT.md's
  decode-family guess. Cross-check: production `d2r_pe_load` accepts the
  real `ijl11.dll`; `export_by_ordinal(2)->name == "ijlInit"`.
- **No sidecar is on the boot path before the first menu frame** in the
  frozen 1.14b mode-1 evidence (boot_path.toml: GDI slot 13 returns 0 → no
  Bink; Smacker slots 16-18 not called pre-menu; no sidecar in any frozen
  COUNT/LAST ring).
- **Verdict: bind, don't load.** pe_image already thunks every sidecar IAT
  slot from Game.exe's bytes; dispatch binds (dll, name|ordinal) → native
  shims (FFmpeg / libjpeg-turbo bodies). Mapping the real DLLs would add
  DllMain/TLS/own-IAT obligations while their export VAs are not callable
  targets (test G6 trap proof).
- Documented gaps (S1/S2, asserted in the test): `LoadLibraryA` maps no new
  images (misc_adapters.c "only present modules load"); `d2r_misc_add_image`
  (module-identity seeding for GetModuleHandleA/GetProcAddress on sidecar
  handles) has **no production caller** — one-line game_runtime.c proposal.

## Honesty

- Boot-path evidence is 1.14b (BOOT_RUNNER input); census/ordinal evidence
  is 1.14d. Stated in the doc; not mixed.
- ijl11 ABI (convention/stack bytes) is NOT verified — catalogue rows stay
  `unverified`; the test proves binding is refused under today's catalogue.
- No boot/gameplay runs; no git writes; no Blizzard bytes in tracked files.
