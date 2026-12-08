# SIDECAR_LOADING.md — codec sidecars: bind them, don't load them

Owner: `glm2-sidecar-load` (wave 44). Design lane — no production edits.
Evidence: IMPORT_CENSUS.md, ADAPTER_DEBT.md, metadata/boot/boot_path.toml,
the sidecars' export tables (read-only), tests/glm_wave2/sidecar_loading_test.py.

## 1. What Game.exe actually requests (evidence)

- **The sidecars are statically imported.** 1.14d Game.exe carries them in
  its import table — BINKW32 ×9 by decorated name (`_BinkOpen@8` …),
  SMACKW32 ×6 by name (`_SmackOpen@12` …), IJL11 ×3 **by ordinal only**
  (#2/#3/#5) — of 371 imports, all `stub_known`, none `missing`.
- **No dynamic-load path for sidecars.** The strings `binkw32.dll`,
  `smackw32.dll`, `ijl11.dll` each occur exactly once in Game.exe — in the
  import descriptor name table (file offsets 0x303098/0x30310E/0x30311C).
  Disk files: `binkw32.dll`, `ijl11.dll`, `SmackW32.dll` (case differs;
  Windows and our dispatch fold DLL names — test G3 registers
  `BINKW32.DLL`). LoadLibraryA/ExA/W + GetProcAddress are bound (misc
  lane), but frozen evidence ties them to D2.LNG/mscoree probes
  (BOOT_RUNNER.md wave12, ADAPTER_DEBT.md hotspots), never sidecars.
- **Ordinal identities (sidecars' own export tables, read-only)**:
  ijl11.dll #1..#6 = `ijlGetLibVersion`, `ijlInit`, `ijlFree`, `ijlRead`,
  `ijlWrite`, `ijlErrorStr`; so Game.exe's #2/#3/#5 = **ijlInit / ijlFree /
  ijlWrite** — a JPEG *encode/capture* lifecycle (`ijlRead`/decode, #4, is
  NOT imported) — correcting ADAPTER_DEBT.md's "IJL_Decode-family" guess.
  binkw32.dll has 68 exports, smackw32.dll 61 — imported ones all by name
  (`_BinkClose@4` = ord 16). Cross-check (untracked `build/glm2-sidecar-load/`):
  production `d2r_pe_load` takes the real `ijl11.dll`;
  `export_by_ordinal(2)->name` is `ijlInit`.
- **Boot path**: frozen 1.14b world-wave evidence (caveat: 1.14b image,
  mode 1 bring-up config) shows no sidecar call before the first main-menu
  frame: boot_path.toml says GDI slot 13 "returns 0 so no Bink plays in
  mode 1", Smacker slots 16-18 "not called before the main menu"; no
  sidecar import in any `COUNT`/`LAST` ring of the frozen reports (e.g.
  `build/boot-lead-wave11/verified-2/`). First consumer: `intro` (#27).

## 2. Verdict: bind through dispatch, do not map through pe_image

pe_image patches a synthetic thunk into **every** Game.exe IAT slot — the
sidecar descriptors included — from Game.exe's bytes alone; dispatch then
binds thunk → (dll, name|ordinal) → registered native shim. The sidecar
files never need to be mapped as guest images, and mapping them would be
a net negative: DllMain/TLS and their own imports
(KERNEL32/USER32/WINMM/GDI32/VERSION/ADVAPI32) become obligations, while
their export VAs are **not** dispatch-resolvable targets (test G6: calling
one traps `unresolved control transfer`). Native replacements bind behind
the export surfaces instead (ARCHITECTURE.md §3): Bink/Smacker → FFmpeg,
ijl11 → libjpeg-turbo (the imported `ijlInit`/`ijlFree`/`ijlWrite`).

Binding rules (already supported; tests G2/G3): binkw32/smackw32 register
by **decorated name** — `d2r_register_shim(dll, "_BinkOpen@8", fn,
nargs/4, stdcall)`; names exact, DLL case-folded. ijl11 registers by
**ordinal** — `d2r_register_shim_ordinal("ijl11.dll", 2, fn, 1,
D2R_CONV_STDCALL)`. Ordinal discipline: identities come from the sidecar's
export table, never invented; convention/stack bytes still need the
catalogue's verification standard — with today's rows (`status: unverified`,
`calling_convention: unknown`) binding is **refused at bind time**
(`unverified calling convention`, test G5), exactly why `audio_stub`
defers the ijl11 registrar. Register before guest entry, quiescent
(dispatch.h contract).

## 3. Failure modes

| case | behavior today | verdict |
|---|---|---|
| sidecar import, no shim (IJL11!#2/#3/#5) | loud trap `ijl11.dll!#2 … no registered shim`; `describe()` → `[NO SHIM]` (G4) | documented fatal, never silent (ADAPTER_DEBT #3–#5) |
| shim registered, catalogue row UNKNOWN | bind-time trap `unverified calling convention` (G5) | documented fatal until contracts lane verifies ABI |
| bink/smack via `audio_stub` default | returns 0: opens "fail", guest continues (cinematic-optional; §1 boot evidence) | graceful default; FFmpeg bodies land via `d2r_audio_set_bink_*` hooks |
| sidecar file missing on disk | irrelevant to IAT binding (bytes never read); `LoadLibraryExA(DATAFILE)` → `ERROR_MOD_NOT_FOUND` (misc_adapters.c) | no frozen evidence Game.exe datafiles a sidecar |
| `GetProcAddress(GetModuleHandleA("binkw32.dll"), "_BinkOpen@8")` | module table seeded only by `d2r_misc_add_image` — **no production caller** (gap S2); post-fix: IAT thunk → dispatch-bound replacement; exports outside Game.exe's IAT → 0/ERROR_PROC_NOT_FOUND | close S2 for module-handle fidelity |

## 4. Proposed touch points (unapplied; owners must apply)

```diff
--- a/platform/host/game_runtime.c        # owner: game-runtime lane
+++ b/platform/host/game_runtime.c
@@ -305,6 +305,11 @@ (after d2r_dispatch_add_image succeeded)
+    /* A real Windows process has every statically imported DLL resident
+     * before entry — the sidecars included. Seed misc's module table from
+     * the IAT so module APIs resolve sidecar identities (gap S2). */
+    if (HAS(MISC) && d2r_misc_add_image(img) < 0) {
+        fail(error, size, "misc module seeding failed"); goto rollback;
+    }
     r->ledger.contracts_attempted = 1;
```

```diff
--- a/runtime/src/audio_stub_adapters.c   # owner: audio_stub lane (sketch)
+++ b/runtime/src/audio_stub_adapters.c
@@ (beside the deferred DSOUND ordinal registrar)
+/* IJL11: Game.exe imports ordinals #2/#3/#5 only; export-table evidence
+ * (priv/game/1.14d/ijl11.dll): #2=ijlInit #3=ijlFree #5=ijlWrite. Opt-in
+ * like d2r_register_audio_stub_dsound_ordinals; register ONLY once the
+ * catalogue carries verified rows (UNKNOWN rows refuse the binding). */
+int d2r_register_audio_stub_ijl11_ordinals(uint32_t init, uint32_t fr,
+                                           uint32_t wr);
```

```diff
--- a/metadata/win32-import-contracts.json   # owner: contracts lane (sketch)
+++ b/metadata/win32-import-contracts.json
@@ ijl11 rows:
-  {"dll": "ijl11.dll", "ordinal": 2, "status": "unverified", ...}
+  {"dll": "ijl11.dll", "ordinal": 2, "symbol": "ijlInit",
+   "status": "partial", "calling_convention": "stdcall", "stack_bytes": 4,
+   "evidence": [{"source": "pe-export-table",
+                 "locator": "priv/game/1.14d/ijl11.dll export dir"}],
+   "notes": ["conv/stack_bytes still need the w34-audio-contracts
+              verification standard"]}
```
(#3 `ijlFree`, #5 `ijlWrite` analogous; identity facts alone never prove ABI.)

## 5. Verification

`python3 tests/glm_wave2/sidecar_loading_test.py` — G1 pe_image maps a
sidecar-shaped DLL (name+ordinal parity, HIGHLOW reloc); G2 consumer IAT
thunks (bink by name, ijl by ordinal 2/3/5); G3 dispatch binds both forms;
G4 unregistered → loud trap; G5 UNKNOWN catalogue refuses binding; G6
mapped-sidecar export VAs are not callable; S1/S2 gaps asserted. Never
reads `priv/`; synthetic fixtures only.
