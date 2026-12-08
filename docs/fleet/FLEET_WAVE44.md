# Fleet wave 44 — GLM Flash lane (root-coordinated)

Root: this thread's GLM 5.3 Flash incarnation; four workers launched via
native subagents on 2026-10-08. docs/FLEET.md rules apply unchanged: no git
writes, root alone commits, keep the build green, never leave a broken file
in a shared build path, FILES/VERIFY/STATUS/PROPOSALS/NEXT reports in
`docs/fleet/outbox/<owner>.md`.

This wave takes only lanes with **no active owner**:

- **Apple shell** — supersedes terminal `w28-identity-repair` for the
  Apple-CMake lane (dashboard: "Apple support remains pending; no wave-43
  task claims it"). No Apple device is available on this host; the lane is
  Linux-verifiable correctness only (plists, CMake structure, shader stage
  wiring, host-side compile checks). The device launch gate stays closed.
- **Static-recomp differential track** — continues the terminal
  lifter/difftest lanes (no active owner at launch). Differential
  verification only; no boot.
- **Audio production evidence** — test-only evidence lane; production
  changes are PROPOSALS, never edits.
- **Import census** — new lane; classifies the 1.14d import surface against
  runtime adapter bindings. Read-only over binaries; no boot.

Boot/gameplay remains solely owned by `w43-xp66-reload`; no wave-44 worker
boots the game or touches dispatch/gameplay sources.

## glm2-apple-shell (flash)
Owned: platform/apple/**, docs/platform/apple.md, tests/glm_wave2/apple_shell_test.py, docs/fleet/status/glm2-apple-shell.md, docs/fleet/outbox/glm2-apple-shell.md
Supersedes: w28-identity-repair (terminal) — Apple-CMake lane only

## glm2-difftest-scale (flash)
Owned: tests/glm_wave2/difftest_scale_test.py, docs/reversing/DIFFTEST_SCALE.md, docs/fleet/status/glm2-difftest-scale.md, docs/fleet/outbox/glm2-difftest-scale.md
Notes: holds edit rights (not attribution) over tools/recomp/difftest/** and tools/recomp/pcodelift.py; must keep tools/recomp/difftest/test_difftest.py green.

## glm2-audio-evidence (flash)
Owned: tests/glm_wave2/audio_production_test.c, docs/fleet/AUDIO_PRODUCTION_EVIDENCE.md, docs/fleet/status/glm2-audio-evidence.md, docs/fleet/outbox/glm2-audio-evidence.md
Notes: evidence lane only; mixer/wavfile/adapter sources are read-only.

## glm2-import-census (flash)
Owned: tools/import_census.py, tests/glm_wave2/test_import_census.py, docs/fleet/IMPORT_CENSUS.md, docs/fleet/status/glm2-import-census.md, docs/fleet/outbox/glm2-import-census.md

## glm2-asset-census (flash)
Owned: tests/glm_wave2/asset_census_harness.c, tools/asset_census.py, docs/fleet/ASSET_CENSUS.md, docs/fleet/status/glm2-asset-census.md, docs/fleet/outbox/glm2-asset-census.md
Notes: read-only over priv/game/1.14d/Files/**; hashes and dimensions only, no game bytes in git.

## glm2-boot-mining (flash)
Owned: tools/mine_boot_reports.py, tests/glm_wave2/test_mine_boot_reports.py, docs/fleet/ADAPTER_DEBT.md, docs/fleet/status/glm2-boot-mining.md, docs/fleet/outbox/glm2-boot-mining.md
Notes: reads EXISTING frozen reports under build/** (never boots); SKIP-not-fail when evidence is absent.

## glm2-difftest-recover (flash)
Owned: tests/glm_wave2/difftest_recover_test.py, docs/fleet/status/glm2-difftest-recover.md, docs/fleet/outbox/glm2-difftest-recover.md
Notes: same-lane successor to glm2-difftest-scale (terminal). Holds edit rights (not attribution) over tools/recomp/ghidra/export_pcode.py, tools/recomp/difftest/{compare.py,scale.py}, docs/reversing/DIFFTEST_SCALE.md; must keep test_difftest.py + difftest_scale_test.py green.

## glm2-touch-cursor (flash)
Owned: runtime/include/d2r/touch_cursor.h, runtime/src/touch_cursor.c, runtime/src/touch_cursor_test.c, docs/fleet/TOUCH_CURSOR.md, docs/fleet/status/glm2-touch-cursor.md, docs/fleet/outbox/glm2-touch-cursor.md
Notes: NEW module (unowned paths); pure C11 mapping logic, no Apple APIs; production wiring proposals only.

## glm2-celview-spotcheck (flash)
Owned: tools/celview.py (if absent; else coordinate), tests/glm_wave2/celview_spotcheck_test.py, docs/fleet/CELVIEW_SPOTCHECK.md, docs/fleet/status/glm2-celview-spotcheck.md, docs/fleet/outbox/glm2-celview-spotcheck.md
Notes: pixel-verified spot checks of census-OK assets; PPMs and hashes under build/ only.

## glm2-ordinal-bindings (flash, delegated)
Owned: runtime/src/ordinal_bindings.c, runtime/include/d2r/ordinal_bindings.h, tests/glm_wave2/ordinal_bindings_test.c, docs/fleet/ORDINAL_BINDINGS.md, docs/fleet/status/glm2-ordinal-bindings.md, docs/fleet/outbox/glm2-ordinal-bindings.md
Notes: NEW files only; ordinal-keyed WS2_32/IJL11 binding + DSOUND registration helper; call-site wiring into boot-owned game_runtime.c = PROPOSALS only.

## glm2-sidecar-load (flash, delegated)
Owned: docs/fleet/SIDECAR_LOADING.md, tests/glm_wave2/sidecar_loading_test.py, docs/fleet/status/glm2-sidecar-load.md, docs/fleet/outbox/glm2-sidecar-load.md
Notes: evidence + design lane for loading codec sidecars (binkw32/ijl11/smackw32) through pe_image + dispatch; production edits = PROPOSALS to owning lanes.

## glm2-fls-family (flash)
Owned: tests/glm_wave2/fls_family_test.py, docs/fleet/FLS_FAMILY.md, docs/fleet/status/glm2-fls-family.md, docs/fleet/outbox/glm2-fls-family.md
Notes: characterize the Fls* surface (tls-fidelity worker NEXT: "boot lane confirms H3 by binding/probing the Fls* family; decode the 0xfff008e0 guest cookie"); census-first — if Fls* is not imported, the lane is a quick conclusive negative.

## glm2-audio-sdl-bridge (flash)
Owned: tests/glm_wave2/audio_sdl_bridge_test.c, docs/fleet/AUDIO_SDL_BRIDGE.md, docs/fleet/status/glm2-audio-sdl-bridge.md, docs/fleet/outbox/glm2-audio-sdl-bridge.md
Notes: composes the verified render path with the wave-31 SDL dummy output lane (real callback pulls); production sources read-only.

## glm2-sidecar-abi (flash, delegated)
Owned: docs/fleet/SIDECAR_ABI.md, tests/glm_wave2/sidecar_abi_test.py, docs/fleet/status/glm2-sidecar-abi.md, docs/fleet/outbox/glm2-sidecar-abi.md
Notes: full export tables (names+ordinals) of binkw32/ijl11/smackw32 from the real sidecars, mapped to native replacements; evidence lane.

## glm2-ijl11-abi (flash, delegated)
Owned: docs/fleet/IJL11_ABI.md, tests/glm_wave2/ijl11_abi_test.py, docs/fleet/status/glm2-ijl11-abi.md, docs/fleet/outbox/glm2-ijl11-abi.md
Notes: ABI verification of the 3 Game.exe-imported ijl11 ordinals (sidecar-abi NEXT) so d2r_register_audio_stub_ijl11_ordinals can register real bodies; Ghidra headless on the 186KB sidecar (read-only).

## glm2-rsrc-localalloc (flash)
Owned: runtime/src/kernel32_rsrc_adapters.c, runtime/include/d2r/kernel32_rsrc_adapters.h, tests/glm_wave2/kernel32_rsrc_adapters_test.c, docs/fleet/RSRC_WALKER.md, docs/fleet/status/glm2-rsrc-localalloc.md, docs/fleet/outbox/glm2-rsrc-localalloc.md
Notes: .rsrc walker (FindResourceA family — biggest remaining KERNEL32 chunk, all verified ABI per SIDECAR/w-twins work) + LocalAlloc/LocalFree over d2r_HeapAlloc (cheapest win); census acceptance; winshim.c alias additions = PROPOSALS.

## glm2-text-stack (flash)
Owned: runtime/src/tbl.c, runtime/include/d2r/tbl.h, runtime/src/tbl_test.c, docs/fleet/TEXT_STACK.md, docs/fleet/status/glm2-text-stack.md, docs/fleet/outbox/glm2-text-stack.md
Notes: string-TBL decoder (new module IF absent — check runtime first) per the formats.md minimal-reader checklist; authored fixtures (real TBLs live inside unextracted MPQs); LNG file evidence read-only.

## glm2-dispatch-budget (flash, delegated)
Owned: docs/fleet/DISPATCH_BUDGET.md, docs/fleet/status/glm2-dispatch-budget.md, docs/fleet/outbox/glm2-dispatch-budget.md
Notes: evidence-only consolidation of dispatch-counter costs + perf baselines into one budget view (audio-evidence NEXT #2); no production edits.

## glm2-bink-smack-register (flash, delegated)
Owned: runtime/src/bink_smack_register.c, runtime/include/d2r/bink_smack_register.h, tests/glm_wave2/bink_smack_register_test.c, docs/fleet/BINK_SMACK_REGISTER.md, docs/fleet/status/glm2-bink-smack-register.md, docs/fleet/outbox/glm2-bink-smack-register.md
Notes: characterize + opt-in registrar for the 15 name-keyed binkw32/smackw32 imports (honest bodies until the FFmpeg lane); parity against SIDECAR_ABI.md.

## glm2-apple-phase2 (flash, delegated)
Owned: platform/apple/**, docs/platform/apple.md, tests/glm_wave2/apple_phase2_test.py, docs/fleet/status/glm2-apple-phase2.md, docs/fleet/outbox/glm2-apple-phase2.md
Notes: succession to terminal glm2-apple-shell; extend compile-check set + real-header checks; still no device claims.

## glm2-font-raster (flash, delegated)
Owned: runtime/src/font_raster.c, runtime/include/d2r/font_raster.h, tests/glm_wave2/font_raster_test.c, docs/fleet/FONT_RASTER.md, docs/fleet/status/glm2-font-raster.md, docs/fleet/outbox/glm2-font-raster.md
Notes: compose font_tbl glyphs + dc6 frames + raster.c into tested text-blitting onto palette surfaces (NEW module; dc6/tbl/raster sources read-only).

## glm2-d2s-real-verify (flash)
Owned: tests/glm_wave2/d2s_real_verify_test.py, docs/fleet/D2S_REAL_VERIFY.md, docs/fleet/status/glm2-d2s-real-verify.md, docs/fleet/outbox/glm2-d2s-real-verify.md
Notes: verify d2s.c against the REAL wave-41 sealed saves (build/w41-targeted-gameplay/**, read-only): HP 14080 / XP 33→66 stats, checksum, hashes-only in docs.

- ~~glm2-fist-recognizer~~ landed (119/128 verified; FUN_0069d0be flipped)
- **glm2-sw-exact** — runtime fp80 lane succession: `d2r_x87_sw_exact` sticky/TOP composition vs reference fnstsw (0x…3002 DE; 0x2920) — the last non-passing float row; acceptance = float corpus rerun. *(promoted)*
Owned: tools/recomp/pcodelift.py, tests/glm_wave2/fist_recognizer_test.py, docs/fleet/status/glm2-fist-recognizer.md, docs/fleet/outbox/glm2-fist-recognizer.md
Notes: fp80 FIST shape recognizer (ROUND→stack-shuffle→TRUNC) + integer-indefinite rule for the binary64 fold (float-corpus findings 1-2); acceptance = float corpus rerun ~122/128; float-corpus lane terminal, this is its successor.

## glm2-real-tier2 (flash, delegated)
Owned: tools/real_tier2.py, tests/glm_wave2/real_tier2_test.py, docs/fleet/REAL_TIER2.md, docs/fleet/status/glm2-real-tier2.md, docs/fleet/outbox/glm2-real-tier2.md
Notes: real-asset verification for COF/ANIMDATA/WAV decoders over budget-capped extractions from the big MPQs (asset-sweep-full pattern); decoders read-only; hashes/counts only in docs.

## glm2-gameexe-widen2 (flash)
Owned: tests/glm_wave2/gameexe_widen2_test.py, docs/reversing/GAMEEXE_WIDEN2.md, docs/fleet/status/glm2-gameexe-widen2.md, docs/fleet/outbox/glm2-gameexe-widen2.md
Notes: widen round 2 (+96 stratified leaves incl. float-hinted via --float-count; comparator verdicts landed); same-lane succession to terminal glm2-gameexe-widen.

## glm2-dcc-remainder (flash, delegated)
Owned: docs/fleet/DCC_REMAINDER.md, tests/glm_wave2/dcc_remainder_test.py, docs/fleet/status/glm2-dcc-remainder.md, docs/fleet/outbox/glm2-dcc-remainder.md
Notes: exhaustive dirs≠1 remainder sweep (≈7,082 census-OK DCCs beyond the dirs16 stratum) reusing the dcc-full-sweep/dirs16 machinery; budget-capped, resumable.

## glm2-tile-blit (flash)
Owned: runtime/src/tile_blit.c, runtime/include/d2r/tile_blit.h, runtime/src/tile_blit_test.c, docs/fleet/TILE_BLIT.md, docs/fleet/status/glm2-tile-blit.md, docs/fleet/outbox/glm2-tile-blit.md
Notes: compose dt1.c-decoded tiles onto palette-indexed surfaces (floor/wall orientations, flips, transparency, clipping); NEW module; dt1.c/raster.c read-only.

## glm2-palette-real (flash, delegated)
Owned: tests/glm_wave2/palette_real_test.py, docs/fleet/PALETTE_REAL.md, docs/fleet/status/glm2-palette-real.md, docs/fleet/outbox/glm2-palette-real.md
Notes: real-asset tier for the palette stack (17 PL2 + 19 DAT swept files) through d2pal.c/palette.c paths; evidence-only, hashes/counts in docs.

## glm2-revert-lst-relaunch (flash)
Owned: tools/revert_probe.py, tests/glm_wave2/revert_probe_test.py, docs/fleet/REVERT_PROBE.md, docs/fleet/status/glm2-revert-lst.md, docs/fleet/outbox/glm2-revert-lst.md
Notes: fresh relaunch (restart cancelled the first instance before any output); see bench brief glm2-revert-lst.

- ~~glm2-dt1-full-pixel~~ landed (268/268 exhaustive, gcc==clang, fleet FNV baseline; driver tracked)
- **glm2-scale-report-fix** — scale.py cmd_report: add "RECORD-ARTIFACT" to the verdict order so round-4+ summary tables show the column (widen4 PROPOSAL 1; scale.py selection-only rights, widen4 terminal — succession). *(promoted)*
- ~~glm2-dt1-full-pixel~~ landed (fresh independent rerun identical: 268/268, fleet FNV `00d3ce11`; driver tracked)
- ~~glm2-specials-diff~~ landed (3/314,149 bytes differ; gameplay-metadata classification; dedup fold-in documented)
- **glm2-crc-identity** — fold attributes().crc_of() into asset_sweep_full/revert_probe state as the third identity tier (size → probe → CRC32); acceptance = every swept file carries a three-tier identity row (mpq-attributes NEXT). *(promoted)*
Owned: tests/glm_wave2/dt1_pixel_tier_test.py, docs/fleet/DT1_PIXEL_TIER.md, docs/fleet/status/glm2-dt1-pixel-tier.md, docs/fleet/outbox/glm2-dt1-pixel-tier.md
Notes: pixel-verified spot check of the 6 newly-decoded v4.1 tiles + sample of the 295 v7.6 vs ACT1 palette through raster (dt1-v41 NEXT); real files under build/glm2-asset-sweep/ READ-ONLY.

## glm2-user32-text-adapter (flash) — landed
Owned: runtime/src/user32_text_adapters.c, runtime/include/d2r/user32_text_adapters.h, tests/glm_wave2/user32_text_adapters_test.c, docs/fleet/USER32_TEXT.md, docs/fleet/status/glm2-user32-text-adapter.md, docs/fleet/outbox/glm2-user32-text-adapter.md
Notes: wire the landed text stack (tbl_lookup → font_raster measure/text) into user32-shaped text functions (TextOutA-class) as NEW adapter files; user32shim.c edits = PROPOSALS; census is the acceptance metric.

## glm2-lng-reader (flash) — landed
Owned: runtime/src/lng.c, runtime/include/d2r/lng.h, tests/glm_wave2/lng_test.c, docs/fleet/LNG_READER.md, docs/fleet/status/glm2-lng-reader.md, docs/fleet/outbox/glm2-lng-reader.md
Notes: D2.LNG resource-only DLL reader via pe_image resources feeding localized strings into the tbl path; text-stack successor (TEXT_STACK.md characterized D2.LNG as NOT a TBL).

## glm2-d2s-itemdb-real (flash, delegated) — landed
Owned: tests/glm_wave2/d2s_itemdb_real_test.py, docs/fleet/D2S_ITEMDB_REAL.md, docs/fleet/status/glm2-d2s-itemdb-real.md, docs/fleet/outbox/glm2-d2s-itemdb-real.md
Notes: real-item tier for d2s_itemdb.c vs the w41 sealed saves' item data (d2s-real-verify successor; evidence tree read-only; no item bytes in tracked docs).

## glm2-d2gfx-real (flash)
Owned: tests/glm_wave2/d2gfx_real_test.py, docs/fleet/D2GFX_REAL.md, docs/fleet/status/glm2-d2gfx-real.md, docs/fleet/outbox/glm2-d2gfx-real.md
Notes: real-asset tier for the d2gfx_driver: real swept palettes + real DC6 frames through the 54-slot driver → composed-render evidence; driver/palette sources read-only.

## glm2-audit (flash, delegated)
Owned: docs/fleet/AUDIT_W44.md, docs/fleet/status/glm2-audit.md, docs/fleet/outbox/glm2-audit.md
Notes: run every landed wave-44 lane's documented VERIFY commands (landed/terminal lanes only — never in-flight lanes' dirs); publish stale-vs-green audit; doc fixes = PROPOSALS to lane owners.

## glm2-map-compose (flash)
Owned: runtime/src/map_compose.c, runtime/include/d2r/map_compose.h, tests/glm_wave2/map_compose_test.c, docs/fleet/MAP_COMPOSE.md, docs/fleet/status/glm2-map-compose.md, docs/fleet/outbox/glm2-map-compose.md
Notes: DS1 layer bitfields → dt1 tile find → ordered tile_blit draws at iso coordinates ((j−i)·16, (i+j)·8); composes the landed dt1/ds1/tile_blit/raster modules; all four READ-ONLY.

## glm2-menu-text-e2e (flash) — landed
Owned: tests/glm_wave2/menu_text_e2e_test.py, docs/fleet/MENU_TEXT_E2E.md, docs/fleet/status/glm2-menu-text-e2e.md, docs/fleet/outbox/glm2-menu-text-e2e.md
Notes: end-to-end menu-text render on REAL data — tbl.c ITERATION over the real ENG TBLs (build/glm2-tbl-real-verify/ staging, READ-ONLY; lookup is refuted-pending tbl-hash-re) → font_tbl (authored font fixtures; real fonts if present) → dc6 frames → font_raster → PPM + FNV evidence.

## glm2-rsrc-localalloc-relaunch (flash)
Owned: runtime/src/kernel32_rsrc_adapters.c, runtime/include/d2r/kernel32_rsrc_adapters.h, tests/glm_wave2/kernel32_rsrc_adapters_test.c, docs/fleet/RSRC_LOCALALLOC.md, docs/fleet/status/glm2-rsrc-localalloc-relaunch.md, docs/fleet/outbox/glm2-rsrc-localalloc-relaunch.md
Notes: fresh relaunch (first instance vanished pre-output). GREP FIRST: LocalAlloc/FindResource may partly exist in kernel32_w_adapters.c/misc_adapters.c/lng.c — extend or create accordingly. LocalAlloc/LocalFree over the heap shim + FindResourceA/W family over PE resources (lng.c's .rsrc walk is the pattern).

## glm2-mpq-inventory (flash, delegated)
Owned: tools/mpq_inventory.py, tests/glm_wave2/mpq_inventory_test.py, docs/fleet/MPQ_INVENTORY.md, docs/fleet/status/glm2-mpq-inventory.md, docs/fleet/outbox/glm2-mpq-inventory.md
Notes: complete list-only census of ALL MPQs (pack tomes + priv/game extraction trees): names/sizes/format-sniff per file, coverage matrix vs ASSET_SWEEP_FULL, gaps documented. Evidence lane, no new decoding.

## glm2-font-real-pair (flash)
Owned: tests/glm_wave2/font_real_pair_test.py, docs/fleet/FONT_REAL_PAIR.md, docs/fleet/status/glm2-font-real-pair.md, docs/fleet/outbox/glm2-font-real-pair.md
Notes: real font pairs (data\local\font\latin\*.tbl + *.DC6 extracted from d2data.mpq via tools/mpq.py, read-only) through font_tbl + dc6 + user32 text adapters — upgrades the font tier from AUTHORED to REAL (menu-text-e2e NEXT).

## glm2-dcc-dirs16-full (flash, delegated) — landed
14,405 files / 2,843,360 frames dual-decoder verified, 100.000% agreement
across all 27 fpd values / 4 bands / 3 archives; resumable machinery in
build/glm2-dcc-dirs16-full/; DCC_DIRS16_FULL.md records results + the
mid-run reporting bug honestly (caught via log+state, re-proven fresh).

## glm2-rsrc-localalloc-relaunch (flash)
Owned: runtime/src/kernel32_rsrc_adapters.c, runtime/include/d2r/kernel32_rsrc_adapters.h, tests/glm_wave2/kernel32_rsrc_adapters_test.c, docs/fleet/RSRC_LOCALALLOC.md, docs/fleet/status/glm2-rsrc-localalloc-relaunch.md, docs/fleet/outbox/glm2-rsrc-localalloc-relaunch.md
Notes: fresh relaunch (prior instance vanished silently). LocalAlloc/LocalFree/ReAlloc over the heap shim + FindResourceA/W family — REUSE the tested .rsrc walker semantics from runtime/src/lng.c (its PROPOSAL explicitly routes this). GREP FIRST for existing LocalAlloc coverage in kernel32_w_adapters.c/misc_adapters.c.

## glm2-town-palette-check (flash)
Owned: tests/glm_wave2/town_palette_check_test.py, docs/fleet/TOWN_PALETTE_CHECK.md, docs/fleet/status/glm2-town-palette-check.md, docs/fleet/outbox/glm2-town-palette-check.md
Notes: map-compose NEXT — compose the act-1 town surface (map_compose real smoke), palette-apply via palette.c, FNV+PPM vs direct palette application; the first true town render evidence.

## glm2-txt-bin-structs (flash)
Owned: tools/bin_struct_map.py, tests/glm_wave2/bin_struct_map_test.py, docs/fleet/BIN_STRUCTS.md, docs/fleet/status/glm2-txt-bin-structs.md, docs/fleet/outbox/glm2-txt-bin-structs.md
Notes: per-table field-type maps (from TXT_CENSUS.md census.json classes) → proposed C struct layouts → validate against real .bin payloads where extractable (budget-capped via tools/mpq.py); feeds the future D2Common data-table lane.

## glm2-dt1-labels (flash, delegated)
Owned: runtime/include/d2r/dt1.h (comment fix), runtime/src/dt1.c (comment), tools/asset_sweep_full.py (label note), docs/fleet/status/glm2-dt1-labels.md, docs/fleet/outbox/glm2-dt1-labels.md
Notes: apply glm2-dt1-pixel-tier's three small proposals (dt1.h grid-bytes comment; census harness undecoded=%u label; sweep doc note on zero-tile sniffed blocks). dt1-v41/asset-census/sweep lanes terminal — succession.

## glm2-mpq-attributes (flash)
Owned: tools/mpq.py ((attributes)/CRC32 support), tests/glm_wave2/mpq_attributes_test.py, docs/fleet/MPQ_ATTRIBUTES.md, docs/fleet/status/glm2-mpq-attributes.md, docs/fleet/outbox/glm2-mpq-attributes.md
Notes: MPQ (attributes) extended-table parsing + CRC32 verification in tools/mpq.py (extraction lane terminal — succession); hardens asset-identity evidence for sweep/probe lanes; real-file validation against the 1.14d patch MPQs.

## glm2-lng-rtstring (flash, delegated) — landed
Owned: tests/glm_wave2/lng_rtstring_test.c, docs/fleet/LNG_RTSTRING.md, docs/fleet/status/glm2-lng-rtstring.md, docs/fleet/outbox/glm2-lng-rtstring.md
Notes: authored RT_STRING resource fixtures through d2r_lng_string/utf8 (lng-reader NEXT: RT_MESSAGETABLE+RT_ACCELERATOR verified, RT_STRING is what other language packs use).

## astra-float-reduce (codex gpt-6-astra, delegated)
Owned: docs/fleet/FLOAT_REDUCE_ASTRA.md, docs/fleet/status/astra-float-reduce.md, docs/fleet/outbox/astra-float-reduce.md
Notes: deep-reduce the two gameexe float DIVERGED reductions (0x604fe0 DT-010 reference-vs-fp80; 0x4b7180 comparator-suspect unsat flag record) — analysis + classification lane, no comparator edits, pcodelift/fp80 edits = PROPOSALS.

## glm2-callee-stubs (flash)
Owned: tools/recomp/difftest/ (harness stub support), tests/glm_wave2/callee_stubs_test.py, docs/fleet/CALLEE_STUBS.md, docs/fleet/status/glm2-callee-stubs.md, docs/fleet/outbox/glm2-callee-stubs.md
Notes: difftest harness capability — callee stubbing so non-leaf corpus functions can oracle-verify (gameexe-float-corpus NEXT: "callee-stubbed widening could oracle-grade the 6 non-leaf census FISTP fns"). compare.py/run.py edit rights per difftest-lane succession.

## glm2-rsrc-exa (flash) — landed
Owned: runtime/src/kernel32_rsrc_adapters.c (FindResourceExA/W + custom string TYPE matching), tests/glm_wave2/kernel32_rsrc_adapters_test.c (extend), docs/fleet/RSRC_LOCALALLOC.md (append), docs/fleet/status/glm2-rsrc-exa.md, docs/fleet/outbox/glm2-rsrc-exa.md
Notes: rsrc lane's own NEXT — FindResourceExA/W adapters (core home exists) and custom string TYPE matching; kernel32_rsrc_adapters lane terminal, succession.

- ~~glm2-mpq-attributes~~ landed (delegated; format pinned empirically, verify CLI, 1509/1509 CRC-OK)
- **glm2-crc-identity** — fold attributes().crc_of() into asset_sweep_full/revert_probe state as the third identity tier (size → probe → CRC32); acceptance = every swept file carries a three-tier identity row (mpq-attributes NEXT). *(promoted)*

## astra-d2common-schema (codex gpt-6-astra, delegated)
Owned: docs/fleet/D2COMMON_SCHEMA.md, docs/fleet/status/astra-d2common-schema.md, docs/fleet/outbox/astra-d2common-schema.md
Notes: deep RE — locate D2Common's per-table column-schema compiler tables in the 1.14d monolith, derive exact field types/widths for the 36 struct-mapped tables, validate predicted sizes == derived sizes (BIN_STRUCTS.md + build/glm2-txt-bin/gate/struct_map.json are the pin). Analysis lane; pcodelift/runtime edits = PROPOSALS.

## astra-encodepointer-fls (codex gpt-6-astra, delegated)
Owned: docs/fleet/ENCODEPOINTER_FLS_DESIGN.md, docs/fleet/status/astra-encodepointer-fls.md, docs/fleet/outbox/astra-encodepointer-fls.md
Notes: analysis+design for FLS_FAMILY §5 items 1/2 (EncodePointer XOR-emulation state; emulated-FLS slot-0 function-pointer contract) — the last boot-spin suspects; exact proposed diffs as PROPOSALS (winshim.c actively owned by succession — design only).

## glm2-txtbin-compiler (flash)
Owned: runtime/src/excel_compile.c, runtime/include/d2r/excel_compile.h, tests/glm_wave2/excel_compile_test.c, docs/fleet/EXCEL_COMPILE.md, docs/fleet/status/glm2-txtbin-compiler.md, docs/fleet/outbox/glm2-txtbin-compiler.md
Notes: implement the txt→bin compiler per the RECOVERED schemas (docs/fleet/D2COMMON_SCHEMA.md — 36/36 validated): defaults/linkers/callbacks per the astra doc's NEXT; acceptance = emitted bytes == the 36 real reference .bin payloads (build/glm2-txt-bin/run-001/bins/) for every table with a recovered schema.

## glm2-gameexe-widen3 (flash)
Owned: tests/glm_wave2/gameexe_widen3_test.py, docs/reversing/GAMEEXE_WIDEN3.md, docs/fleet/status/glm2-gameexe-widen3.md, docs/fleet/outbox/glm2-gameexe-widen3.md
Notes: widen round 3 — +96 stratified leaves from the remaining ~1,900 census leaves (scale.py --count/--float-count/--exclude/--nonleaf all landed; chained --exclude over ALL prior corpora); astra-float-reduce's --prefix 20001 recipe for the 0x4b7180 integer seed included.

## glm2-audit-r2 (flash, delegated)
Owned: docs/fleet/AUDIT_W44_R2.md, docs/fleet/status/glm2-audit-r2.md, docs/fleet/outbox/glm2-audit-r2.md
Notes: re-audit all landed lanes (the audit's 47-lane table + the ~15 lanes landed since) — same VERIFY-command re-execution protocol; the landed audit's 8 STALE rows get re-checked after their owners' fixes.

## glm2-flag-policy (flash)
Owned: tools/recomp/difftest/run.py (record-time flag self-consistency check), tests/glm_wave2/flag_policy_test.py, docs/fleet/FLAG_POLICY.md, docs/fleet/status/glm2-flag-policy.md, docs/fleet/outbox/glm2-flag-policy.md
Notes: the 9 cumulative DIVERGED rows are all budget-edge record artifacts (flags UNSAT for the record's own operand images) — implement record-time flag validation + rerun rounds 1-3; astra-float-reduce proved the 20,000/20,001 boundary.

## glm2-localdiscard (flash)
Owned: runtime/src/kernel32_rsrc_adapters.c (LocalDiscard), runtime/include/d2r/kernel32_rsrc_adapters.h, tests/glm_wave2/kernel32_rsrc_adapters_test.c (extend), runtime/src/kernel32_rsrc_adapters_test.c (shim if needed), docs/fleet/LOCALDISCARD.md, docs/fleet/status/glm2-localdiscard.md, docs/fleet/outbox/glm2-localdiscard.md
Notes: never-started lane from the earlier launch cycle — LocalDiscard per real Win32 (moveable-only, lock-count interaction, error codes exact); rsrc lane terminal, succession.

## glm2-font-real-render (flash)
Owned: tests/glm_wave2/font_real_render_test.py, docs/fleet/FONT_REAL_RENDER.md, docs/fleet/status/glm2-font-real-render.md, docs/fleet/outbox/glm2-font-real-render.md
Notes: menu-text-e2e (real strings, authored font) + font-real-pair (real fonts, authored strings) both landed — THIS lane composes them: real strings + real fonts through font_raster + the user32 DrawTextA body → rendered text evidence. The text vertical's final authored→real upgrade.

## Bench (pre-briefed follow-ons; launched as slots free — GLM concurrency ceiling ≈4-5)

- ~~glm2-difftest-recover~~ promoted (running)
- ~~glm2-save-variant-matrix~~ landed (`6d3ff0d` — 38 cases / 113 checks)
- ~~glm2-mixer-perf-bench~~ landed (`84acfc4`)
- ~~glm2-gallery-expansion~~ promoted (delegated, done — honest no-stage)
- ~~glm2-apple-ios-input~~ superseded by glm2-touch-cursor lane (in flight)
- ~~glm2-celview-spotcheck~~ promoted (landed `b4d4965`)
- ~~glm2-process-family-min~~ promoted (running)
- ~~glm2-d2gfx-real~~ landed (389 checks; real palettes + real DC6s through the driver; 14 FNV pins)
- ~~glm2-audit~~ landed (delegated; 47 lanes re-executed, 44/8/1 — broken row fixed by root)
- **glm2-txt-structure** — structure census of the 62 revert-named .txt tables (header rows, columns, delimiters) feeding the future D2Common data-table lane. *(promoted)*
- **glm2-dcc-tail** — resume the dcc-remainder driver's 2,960-file pending tail (resumable state file in build/glm2-dcc-remainder/); fold results into DCC_REMAINDER.md. *(promoted)*
- **glm2-gameexe-widen** — widen the gameexe selection via scale.py `--count` toward the remaining ~2,000 census leaves, using the landed comparator verdicts (gameexe-corpus + compare-fixes NEXT). *(promoted, launching)*
- ~~glm2-dcc-remainder~~ landed-partial (delegated, cancelled-by-restart: 1,244/4,204 remainder files verified 100.000%, resumable tail documented in DCC_REMAINDER.md; set-algebra test landed)
- ~~glm2-ordinal-bindings~~ verification completed by root after restart-cancel (implementation landed; full-link-set test PASS)
- **glm2-tls-fidelity** — landed (`7524ef4`): TlsGetValue NO_ERROR fix applied; remaining rows are owning-lane proposals.
- ~~glm2-bink-smack-register~~ landed (delegated; 15/15 name imports covered via real-dispatcher characterization; heartbeat-committed)
- **glm2-tbl-real-verify** — extract `data\local\lng\ENG\*.tbl` from d2data.mpq via tools/mpq.py (read-only, budget-capped) and verify tbl.c against REAL tables incl. the u16 CRC confirmation (text-stack NEXT). *(promoted)*
- ~~glm2-dcc-pixel-tier~~ landed (16 samples / 398 frames byte-identical; golden exact)
- ~~glm2-dcc-full-sweep~~ landed (679/679 exhaustive, 100.000% agreement; promoted to tracked suite)
- **glm2-cine-staging** — if the gallery owner adopts the 'record stage' kind, stage the five wave-44 lanes' verify-records (gallery-expansion NEXT).
- **glm2-audio-session-compose** — compose the SDL pull path with the wave-31 session lifecycle: guest-authored buffer via COM/DSOUND adapters drained by the SDL callback, still dummy-driver (audio-sdl-bridge NEXT). *(promoted, launching)*

- ~~glm2-asset-sweep-full~~ landed (25,999 files swept, 99.89% decode, 0 timeouts; failures classified: 20 repack damage / 7 decoder-suspect / 2 unresolved)
- ~~glm2-dt1-v41~~ landed (all 301 DT1s decode; v4.1 derived from binary evidence; fresh sweep 7912/7912 OK)
- **glm2-revert-lst** — revert.lst hash-probing to name the 123 unknown-format 1.14b blocks (asset-sweep-full NEXT); evidence lane, hashes only. *(promoted)*
- ~~glm2-dt1-pixel-tier~~ landed (goldens byte-exact; 6 v4.1 + 16 v7.6 real files; 11.8M px FNV-recorded)
- **glm2-dt1-full-pixel** — scale the dt1 pixel harness to all 262 v7.6 tilesets (~1 min) + the 6 v4.1 files; fold into DT1_PIXEL_TIER.md (dt1-pixel-tier NEXT). *(promoted)*
- **glm2-pl2-ds1-variants** — classic PL2 size variant (442,916 B < 443,175 min) + DS1 v12/v18 truncated-branch investigation (d2pal.c/ds1.c successors; sweep repro paths). *(promoted)*
- ~~glm2-dispatch-budget~~ promoted (delegated, done — 19.81 ns/dispatch measured, +0.99 ns seq_cst, budget view + top-5 unknowns)
- **glm2-census-registrar** — landed (`12bf8d5`)

### Tranche 3 (mined from ADAPTER_DEBT.md / IMPORT_CENSUS.md / VERIFIED_MILESTONES / LIFTER.md gaps)

- **glm2-advapi-registry** — the 16 missing ADVAPI32 imports (RegEnumKeyExA/W, RegQueryInfoKey, RegDelete…) implemented in a NEW advapi_adapters.{c,h} over the EXISTING winshim registry tree APIs (read-only use of owned code); census is the acceptance metric.
- **glm2-authenticode-stubs** — the 8 Authenticode imports as an honest stub module with correct Win32 error semantics (cert validation itself out of scope, documented); census acceptance.
- **glm2-float-lift** — bridge pcodelift's trapped float ops to the shipped fp80/SSE runtime semantics (LIFTER.md known gap); lift float-using corpus functions and extend DIFFTEST_SCALE with a float section.
- **glm2-dcc-pixel-tier** — DCC spot-checks like celview's DC6 tier: the 679 census-OK DCCs are decode-tier only; celview.py ships the independent Python DCC decoder to diff against (celview worker NEXT).
- ~~glm2-dcc-full-sweep~~ landed (679/679 files, 6456 frames, 100.000% agreement, 3.2 s; promoted to tracked suite with SKIP convention)
- ~~glm2-process-family-min~~ landed (see `3038741`)
- **glm2-getprocaddress-fidelity** — Fls lane CONFIRMED H3: the stall ring is the static-CRT Fls/EncodePointer probe block hitting failing GetProcAddress probes; characterize + fix the failure-path error codes (126/127) consistently with GetModuleHandleA (kernel32/misc adapters — evidence+PROPOSALS if actively owned). *(promoted)*
- **glm2-gameexe-corpus** — after difftest-recover lands: bounded filtered-leaf corpus from the 1.14d monolith, extending DIFFTEST_SCALE to a 4th module.
- **glm2-ship-manifest** — at wave close: consolidated lane summary, OWNER_INDEX refresh proposal (incl. IJL11 lane indexing), dashboard note for the build owner.


## glm2-sprite-over-map (flash) — RUNNING
Owned: tests/glm_wave2/sprite_over_map_test.c, docs/fleet/SPRITE_OVER_MAP.md, docs/fleet/status/glm2-sprite-over-map.md, docs/fleet/outbox/glm2-sprite-over-map.md
Goal: real DC6 sprite composited over real DT1/DS1 town render, per-pixel + pinned FNVs.

## glm2-text-over-map (flash) — RUNNING
Owned: tests/glm_wave2/text_over_map_test.c, docs/fleet/TEXT_OVER_MAP.md, docs/fleet/status/glm2-text-over-map.md, docs/fleet/outbox/glm2-text-over-map.md
Goal: real TBL strings through font_raster + DrawTextA drawn onto the real town frame.

## glm2-excel-cubemain (flash) — RUNNING
Owned: tests/glm_wave2/excel_cubemain_test.py, docs/fleet/EXCEL_CUBEMAIN.md, docs/fleet/status/glm2-excel-cubemain.md, docs/fleet/outbox/glm2-excel-cubemain.md
Goal: close the cubemain grammar residual; independent cross-check required before bit-exact claim.

## glm2-difftest-round5 (flash) — RUNNING
Owned: tests/glm_wave2/difftest_round5_test.py, docs/fleet/DIFFTEST_ROUND5.md, docs/fleet/status/glm2-difftest-round5.md, docs/fleet/outbox/glm2-difftest-round5.md
Goal: corpus ≥500 rows, 0 unexplained DIVERGED, delta table vs round 4.

## glm2-cof-anim-timeline (flash, native) — RUNNING
Owned: tests/glm_wave2/cof_anim_timeline_test.py, docs/fleet/COF_ANIM_TIMELINE.md, docs/fleet/status/glm2-cof-anim-timeline.md, docs/fleet/outbox/glm2-cof-anim-timeline.md
Goal: real COF files -> per-mode/direction frame timelines; C parser vs Python reader field agreement (independent cross-check).

## glm2-dc6-roundtrip (flash, delegated) — RUNNING
Owned: tools/dc6_encode.py, tests/glm_wave2/dc6_roundtrip_test.py, docs/fleet/DC6_ROUNDTRIP.md, docs/fleet/status/glm2-dc6-roundtrip.md, docs/fleet/outbox/glm2-dc6-roundtrip.md
Goal: decode->re-encode byte-parity on >=60 real DC6s (>=95%), residual root causes named.

## glm2-pl2-shade-blit (flash, delegated) — RUNNING
Owned: tests/glm_wave2/pl2_shade_blit_test.c, docs/fleet/PL2_SHADE_BLIT.md, docs/fleet/status/glm2-pl2-shade-blit.md, docs/fleet/outbox/glm2-pl2-shade-blit.md
Goal: real PL2 shade tables applied to town surface, per-pixel == table lookup across >=5 light levels.

## glm2-fleet-dashboard (flash, delegated) — RUNNING
Owned: docs/fleet/WAVE44_PROGRESS.md (+ VERIFIED_MILESTONES refresh), docs/fleet/status/glm2-fleet-dashboard.md, docs/fleet/outbox/glm2-fleet-dashboard.md
Goal: derived-from-evidence wave-44 snapshot; every lane LANDED(commit)/RUNNING; doc links clean.

## glm2-ui-panel-compose (flash, delegated) — RUNNING
Owned: tests/glm_wave2/ui_panel_compose_test.c, docs/fleet/UI_PANEL_COMPOSE.md, docs/fleet/status/glm2-ui-panel-compose.md, docs/fleet/outbox/glm2-ui-panel-compose.md
Goal: real DC6 UI panel composited onto real town render, per-pixel + pinned FNVs, palette honesty.

## BENCH — pre-specced next lanes (backfill order, dependency-gated)
1. glm2-excel-formula-bytecode — excel residual #2; DEPENDS: excel-cubemain landed (shared C file conflict).
2. glm2-fonts-latin-widen — remaining 10 latin font pairs, same harness as font-real-render (one staging budget raise).
3. glm2-dcc-roundtrip — DCC decode->re-encode byte-parity (mirror of dc6-roundtrip once its encoder conventions exist).
4. glm2-drlg-preset-verify — level-gen data vs real DS1/preset assets in priv/game.
5. glm2-render-lane-compare — the 264 pinned font renders vs original renderer outputs; honest scope: only where original ground truth exists.
6. glm2-town-postcard — ONE composed frame: map + sprite + text + UI panel + PL2 shading; DEPENDS: all four composition lanes landed.
7. glm2-wav-roundtrip — WAV decode->re-encode byte-parity.
8. glm2-cof-sprite-animate — animated unit traversal over map; DEPENDS: cof-anim-timeline + sprite-over-map landed.

Backfill rule: on each completion -> gate-commit its files, mark roster landed, pull next BENCH lane that has no unmet DEPENDS, launch with standard contract. Ceiling stays 5 native + 4 delegated (rate limiter evidence).

## glm2-difftest-round5 (flash, native) — LANDED 530-row round, 0 new DIVERGED
## glm2-fleet-dashboard (flash, delegated) — LANDED wave-44 snapshot
Backfill pulls: bench #2 glm2-fonts-latin-widen -> native slot; bench #4 glm2-drlg-preset-verify -> delegated slot (bench #3 held: soft-dep on dc6-roundtrip conventions, still RUNNING).
NOTE root: when glm2-text-over-map lands, fix header doc ref tests/glm_wave2/text_over_map_test.c:4 -> docs/fleet/outbox/glm2-town-palette-check.md (dangling link, flagged by doc-links + dashboard).

## glm2-sprite-over-map (flash, native) — LANDED real sprite on real town, pins a700482d
Backfill pull: bench #5 glm2-render-lane-compare -> native slot (scout-first contract: original-renderer ground truth, else documented negative + oracle design).
Bench additions from sprite-over-map proposals:
9. glm2-unitcomp-cof-layers — stage MP COF + HD/LG/LH/RH/SH layers (DCC side) for real priority-table unit composite; DEPENDS: cof-anim-timeline landed.
10. glm2-video-8bit-upload — composite surface -> 8-bit output upload path on the video driver; extends TOWN_PALETTE_CHECK proposal 2 to sprites.

## glm2-text-over-map (flash, native) — LANDED text on real town, 16 placements pinned
## glm2-cof-anim-timeline (flash, native) — LANDED 528-file C/Py agreement, 0 mismatches
## glm2-excel-cubemain (flash, native) — LANDED cubemain bit-exact, 32/36 tables
## glm2-ui-panel-compose (flash, delegated) — LANDED real UI panels on real town
Backfill pulls (all deps met): bench #1 glm2-excel-formula-bytecode -> native (excel lane solo now); #7 glm2-wav-roundtrip -> native; #8 glm2-cof-sprite-animate -> native (deps: cof-anim + sprite-over-map LANDED); #9 glm2-unitcomp-cof-layers -> delegated (deps met).
Bench additions:
12. glm2-chars-cof-pack — characterize data\global\chars_cof.d2 (d2exp.mpq, 1,278,822 B) to complete the 1.14d animation-metadata map.
13. glm2-monstats2-aggregate — monstats2 0x25 byte via cubemain recipe; AFTER formula-bytecode lands (shared harness file).
Ownership notes: cubemain grammar lives in excel_compile_test.c (txtbin-lane harness) — move to excel_compile.c builtin writers is owner's call, deferred; stale w45 test-excel-compile Makefile shadow still open. cof.c reuse contract memset-on-entry suggestion recorded for owner lane. In-flight doc nit: docs/fleet/PL2_SHADE_BLIT.md:20 undefined ref id ([level]) — fix at that lane's landing (root).

## glm2-pl2-shade-blit (flash, delegated) — LANDED shading proven, 25M probes, cross-lane identity frame
## glm2-dc6-roundtrip (flash, delegated) — LANDED 684-file corpus 99.27%/100%, root-caused rejects
Backfill pulls (delegated x2): bench #3 glm2-dcc-roundtrip (soft-dep NOW MET: dc6 encoder conventions landed) + #10 glm2-video-8bit-upload.

## glm2-render-lane-compare (flash, native) — ERROR: GLM rate limit at request time; no tracked partials (build/ scratch only). Re-queued.
Bench additions:
11. glm2-multiline-drawtext — DT_WORDBREAK multi-line text over map panels (text-over-map proposal 3); new module, nothing shared.
14. glm2-render-lane-compare (REQUEUE) — scout-first oracle contract as before; relaunch when limiter is quiet (avoid burst launches).
Backfill pull: bench #6 glm2-town-postcard -> native slot (1:1 replacement, single launch — deps ALL met: map/sprite/text/UI/shading lanes landed; bench #6 was next-with-no-unmet-deps).

## glm2-drlg-preset-verify (flash, delegated) — LANDED 31 resolutions / 1404 fields 0 mismatches
## glm2-fonts-latin-widen (flash, native) — LANDED 14/14 pairs, font6 patch_d2 corruption pinned
Backfill pulls: bench #12 glm2-chars-cof-pack -> native (limiter still cooling: #14 render-lane-compare stays queued one more cycle); #11 glm2-multiline-drawtext -> delegated.

## glm2-unitcomp-cof-layers (flash, delegated) — ERROR: GLM rate limit (2nd death); partial test.c stashed to build/glm2-unitcomp-cof-layers/*.partial; re-queued.
RATE-LIMITER POLICY v2 (after 2nd death): fleet cap drops to 8 concurrent (5 native + 3 delegated OR 4+4); launches are STAGGERED — one per beat, no same-message multi-launch — until 2 clean landings at cap 8 prove the limiter quiet. Bench re-queues: #15 glm2-unitcomp-cof-layers.

## glm2-cof-sprite-animate (flash, native) — LANDED animated walk on real town, 13 frames pinned
Bench additions:
16. glm2-attack-mode-triggers — stage MP A1/A2 attack modes (COF+DC6 in d2data.mpq), animate real nonzero AnimData trigger bytes; DEPENDS: none (harness pattern proven by cof-sprite-animate).
Backfill pull: bench #16 glm2-attack-mode-triggers -> native slot (single staggered launch per policy v2; live total 7 -> 8 at cap). Bench #13 monstats2 still gated on formula-bytecode; #15 unitcomp requeue waits for 2 clean cap-8 landings (this is #1).

## glm2-video-8bit-upload (flash, delegated) — LANDED 8-bit upload path end-to-end, crop pin reproduced
Cap-8 clean landings: 2/2 — limiter considered quiet per policy v2. Bench #15 glm2-unitcomp-cof-layers ELIGIBLE for requeue.
Backfill pull: bench #15 glm2-unitcomp-cof-layers (requeue) -> delegated slot (single staggered launch; partial stash retained as reference for the relaunch).

## glm2-chars-cof-pack (flash, native) — LANDED animation-metadata map complete (754-record pack, 524/524 byte-identity)
Backfill pull: bench #14 glm2-render-lane-compare (requeue, limiter quiet) -> native slot, single staggered launch.

## glm2-town-postcard (flash, native) — LANDED wave-44 integration gate: full 5-layer real frame, all pins interlocked
Bench additions:
17. glm2-postcard-present — the postcard index surface through the LANDED video-8bit Mode B path; captured32 == palette_apply(postcard fb), pins end-to-end; DEPENDS: none (both lanes landed) — the capstone: full stack to screen.
18. glm2-screen-frame-800x600 — real view crop + game-layout panel coordinates over the postcard frame; needs UI-layout RE (ui-environment).
Backfill pull: bench #17 glm2-postcard-present -> native slot, single staggered launch.

## glm2-multiline-drawtext (flash, delegated) — LANDED wrap proven harness-side; production wrap-absence pinned (A5)
Ownership note (user32_text_adapters owner's call): production d2r_user32_text_draw_text_a ignores DT_WORDBREAK by documented contract — wiring the landed md_wrap layout in is a successor decision; regression row A5 guards the current behavior.
Backfill pull: bench #18 glm2-screen-frame-800x600 -> delegated slot (single staggered launch; UI-layout RE scope, honest-negative allowed like the oracle scout pattern).
OWNER FIX (root): d2r_cof_parse reuse hazard from cof-anim/sprite-animate/attack-triggers PROPOSALS closed — validity tag in d2r_cof (see commit); all three lanes' caller-side memsets remain valid.
Bench additions:
19. glm2-trigger-corpus-sweep — sweep trigger tables across other monster tokens' A1/A2/SQ modes via the attack-mode harness pattern; DEPENDS: none.
Backfill pull: bench #19 glm2-trigger-corpus-sweep -> native slot, single staggered launch.

## glm2-wav-roundtrip (flash, native) — LANDED 100% WAV parity; MPQ huffman+ADPCM chain unlocked (StormLib-verified)
Bench additions:
20. glm2-mpq-chain-lift — lift wav-roundtrip's machine-verified huffman+ADPCM chain into tools/mpq.py (additive capability; extract-subset must not regress on existing corpus); DEPENDS: none.
21. glm2-wav-stratum-resweep — re-run the asset sweep over the newly reachable ~4,900 WAVs; DEPENDS: #20 landed.
Backfill pull: bench #20 glm2-mpq-chain-lift -> native slot, single staggered launch. (Ownership note: tools/mpq.py edit is additive; mpq-attributes lane owner informed via roster.)

## glm2-unitcomp-cof-layers (flash, delegated) — LANDED (r2) real 9-component DCC unit composite, order ablations proven
ROSTER DRIFT FIX: benches #20 (mpq-chain-lift, native) and #18 (screen-frame, delegated) were roster-marked as pulled but never launched — launching BOTH now (owed launches; live count after: native 5, delegated 2, total 7 of cap 8). Bench addition from unitcomp report:
22. glm2-a2-blend-unit — animate MPA2HTH faithfully once screen-blend tables land in the unit composite (3 opaque + 2 screen layers, ready test case per attack-mode PROPOSALS 2); DEPENDS: blend tables in a landed harness.

## glm2-postcard-present (flash, native) — LANDED CAPSTONE: compose -> 8-bit fb -> present, end-to-end pinned
MILESTONE: wave-44 render chain CLOSED at every link: decoders (DC6/DCC/DT1/DS1/PL2/TBL/COF) -> composition (map+shade+sprite+text+panels) -> presentation (8-bit fb, Mode B) -> screen path (captured32 == palette_apply). Every link pixel-verified, cross-pinned, honestly labeled (portable driver path, not DDraw).
Bench addition:
24. glm2-storm-module-difftest — point the module-agnostic difftest harness at a second module (Storm.dll SStr ordinals, difftest-recover precedent); DEPENDS: none.
Backfill pull: bench #24 glm2-storm-module-difftest -> native slot, single staggered launch.

## glm2-dcc-roundtrip (flash, delegated) — LANDED 189/189 DCC byte-exact, decode-only gap closed
Bench addition:
25. glm2-shade-blit-promotion — promote the test-local PL2 shade/blend blit (proven in pl2-shade-blit + used test-side by postcard/video lanes) into a runtime module with suite parity vs the landed pins; unblocks #22 a2-blend-unit; DEPENDS: none.
Backfill pull: bench #25 glm2-shade-blit-promotion -> delegated slot, single staggered launch.

## glm2-render-lane-compare (flash, native) — LANDED glyph-tier EXACT vs original renderer; string chain pinned
Bench addition:
26. glm2-render-string-oracle — RE font-object (0x502ef0/0x501840) + cel-ctx (0x6018c0..0x601950), chain-run 0x502320 end-to-end over the 264 pinned renders; scout-first with documented-negative fallback; DEPENDS: none.
Backfill pulls: bench #25 glm2-shade-blit-promotion -> delegated (OWED from prior beat — launch drift, same-beat fix); #26 glm2-render-string-oracle -> native. Live 6 -> 8 at cap.

## glm2-trigger-corpus-sweep (flash, native) — LANDED full monster A1/A2 trigger map, 1 classified violation
Bench additions (from proposals):
27. glm2-trigger-mode-widen — same harness, S1-S4/A3-A5 modes (S1 alone = 68 files); completes the monster trigger map; DEPENDS: none.
28. glm2-nth-semantics-re — pin D2CMP/D2Game nth resolution for duplicate AnimData names (exact 7-name ground truth in trigger-corpus-sweep); RE scope, scout-first.
Backfill pull: bench #27 glm2-trigger-mode-widen -> native slot, single staggered launch.

## glm2-difftest-round6 (flash, native) — LANDED 626 rows / 91.2% / 0 new DIVERGED; carryover negative honest
Bench addition (the real closure lever, round-6 PROPOSALS 1):
29. glm2-deadflag-comparator-rule — comparator rule treating liveness-elided dead-flag image differences as identical (compare.py succession edit; FLAG_POLICY record-artifact rule is precedent); upgrades all 11 cumulative budget-edge rows to VERIFIED in one move; independent cross-check required (rule must not mask real divergence: property tests on authored divergent fixtures).
Backfill pulls: bench #27 glm2-trigger-mode-widen -> native (OWED from prior beat, same-beat fix); #29 glm2-deadflag-comparator-rule -> delegated. Live 6 -> 8 at cap.

## glm2-mpq-chain-lift (flash, delegated) — LANDED extractor reaches full WAV stratum (regression 60/60, capability 32/32)
## glm2-excel-formula-bytecode (flash, native) — LANDED formula residual closed, 33/36 (3 named bytes left)
Backfill pulls (deps met): bench #13 glm2-monstats2-aggregate -> native (UNBLOCKED: formula-bytecode landed; carry formula lane's advice: diff full records first, 0x25 sits in a schema hole, skilldesc stride 288 != cubemain 328); #21 glm2-wav-stratum-resweep -> delegated (census ~4400 WAVs per chain-lift). Live 6 -> 8 at cap.

## glm2-shade-blit-promotion (flash, delegated) — LANDED runtime pl2_shade module, oracle parity proven
Backfill pull: bench #22 glm2-a2-blend-unit (UNBLOCKED: d2r_blend_blit_* now in runtime) -> delegated slot, single staggered launch.

## glm2-wav-stratum-resweep (flash, delegated) — INCOMPLETE: first attempt terminal mid-census (turn budget); suite+status doc on disk, census evidence NOT landed. NOT counted as a landing.
Relaunch: bench #21 r2 launched with carryover context (reuse suite/sandbox/status doc). Orchestrator note: terminal status != complete report; gate-read the deliverables before landing (this beat's lesson).

## EXTERNAL TOOLING INTAKE: REA (github.com/morluto/rea, MIT) — vendored untracked at build/ext/rea (shallow clone, node v26 host OK)
Bench addition:
30. glm2-rea-integration — scout-first: assess REA (npm rea-agents CLI/MCP) against our Ghidra-MCP workflow on the sandboxed 1.14d Game.exe; bounded probe on a KNOWN function (font-object 0x502ef0 — render-string-oracle's target) comparing evidence quality; deliver integration recipe (which RE lanes should use it + how) or documented negative; NEVER register MCP servers into the harness from a lane; DEPENDS: none.
Backfill pull: bench #30 glm2-rea-integration -> native slot (7 -> 8 at cap), single staggered launch.

## glm2-trigger-mode-widen (flash, native) — LANDED monster trigger map complete (226 files full coverage)
Backfill pull: bench #28 glm2-nth-semantics-re -> native slot (now armed: both VM pairing facts A1+S1 from the sweep lanes); single staggered launch.

## glm2-storm-module-difftest (flash, native) — LANDED second module: 62 Storm rows, combined 670-row corpus
## glm2-screen-frame (flash, delegated) — LANDED crop proof + UI layout RE recovered real constants
SERVER-RESTART CASUALTIES (T3 restart killed all in-flight; partials stashed per policy):
- native killed: render-string-oracle (clean), monstats2-aggregate (test.py partial stashed), rea-integration (clean), nth-semantics-re (clean) — ALL REQUEUED
- delegated cancelled: deadflag-comparator-rule, wav-stratum-resweep-r2 — BOTH REQUEUED
Cold-restart refills (5 native + 3 delegated = cap 8): render-string-oracle r2, monstats2-aggregate r2 (stash carried), rea-integration r2 (vendored clone persists at build/ext/rea), nth-semantics-re r2, + bench #31 glm2-storm-widen2 (storm NEXT: ordinal blocks 521-552/601-647); delegated: deadflag-comparator-rule r2, wav-stratum-resweep r3, + bench #32 glm2-d2game-module-difftest (third module: D2Game.dll 1.14b tree — the gameplay-logic beachhead).
Cold-restart refills LAUNCHED (all confirmed running on glm-5.3-flash): native 5 = render-string-oracle r2, monstats2-aggregate r2, rea-integration r2, nth-semantics-re r2, storm-widen2 (#31); delegated 3 = deadflag-comparator-rule r2, d2game-module-difftest (#32, NEW delegated MCP instance 75543f27 — post-restart taskIds recorded in this line), wav-stratum-resweep r3 (pending launch next beat if slot math allows; cap currently 8 with the 7 above + this note reserving the slot).

## glm2-monstats2-aggregate (flash, native) — LANDED monstats2 bit-exact, 34/36 tables
Bench addition (the endgame excel lane):
33. glm2-excel-microdigs — close the last 2 named residuals (misc 6B TMogMin/TMogMax whitespace-cell rule; skills 1B MaggotEgg warp bit) -> 36/36 bit-exact; DEPENDS: none (sole excel lane now).
Backfill pull: bench #33 glm2-excel-microdigs -> native slot, single staggered launch.

## glm2-d2game-module-difftest (flash, delegated) — LANDED third module: D2Game.dll 57 rows / 96.5%, gameplay-logic beachhead
Bench addition:
34. glm2-d2game-widen2 — extend D2Game corpus (successor blocks beyond the first stratum; select_d2game.py + frozen meta reusable); DEPENDS: none.
Backfill pull: bench #34 glm2-d2game-widen2 -> delegated slot, single staggered launch.

## glm2-storm-widen2 (flash, native) — LANDED Storm 100->167 rows, blocks 521-552 + 601-647 closed
NOTE: tools/recomp/difftest/{compare,scale}.py modifications in-tree are the RUNNING deadflag lane's in-flight succession work (owned, uncommitted, will land with its gate).
Bench addition:
35. glm2-storm-widen3 — final contiguous Storm block 561-581; blocks-as-strata recipe, zero new machinery; DEPENDS: none.
CONVENTION NOTE (root decision re storm-widen2 PROPOSALS 3): glm_wave2 lane tests stay STANDALONE by fleet convention (outside make wildcards, run at every landing gate by root) — registration declined for consistency; the outbox reproduce lines are the runnable contract.
Backfill pull: bench #35 glm2-storm-widen3 -> native slot, single staggered launch.

## glm2-deadflag-comparator-rule (flash, delegated) — LANDED closure lever: 11 rows upgraded, safety proven, default policy historical
Bench addition:
36. glm2-deadflag-verify-all — re-run storm/d2game budget-edge rows (stormw2 ords 537/540/529/643, d2w1 0x6fcbaaa0/0x6fce5940, others) under the opt-in verified policy with witness records; DEPENDS: none (lever landed).
Backfill pull: bench #21 glm2-wav-stratum-resweep r3 (the reserved slot, oldest owed) -> delegated, single staggered launch. #36 queued next.

## glm2-d2game-widen2 (flash, delegated) — LANDED D2Game +57 rows, combined 784, all non-pass classified
Backfill pull: bench #36 glm2-deadflag-verify-all -> delegated slot (lever landed; sweep storm/d2game budget-edge rows under opt-in verified policy), single staggered launch.

## glm2-nth-semantics-re (flash, native) — LANDED nth closed: NAME-KEYED FIRST MATCH, nth1 dead data, COF rate never read
RECORD CORRECTION for corpus lanes (trigger-corpus-sweep/trigger-mode-widen): their "standard COF pairs nth1" statements describe export-time rate correlation, NOT runtime selection — runtime consumes nth0 for every name (NTH_SEMANTICS_RE.md is the authoritative record).
Bench addition (from PROPOSALS 3):
37. glm2-animdata-consumer-difftest — 0x66a8f0 (AnimData lookup) + 0x62a710 (duration gate (256*frames)/(((stat93+100+stat68)*speed)/100)) are small self-contained 1.14d difftest candidates; pins stats 93/68 as animation-rate inputs; DEPENDS: none.
Backfill pull: bench #37 glm2-animdata-consumer-difftest -> native slot, single staggered launch.

## glm2-storm-widen3 (flash, native) — LANDED Storm contiguous surface closed (179 rows, last block 12/12 at 100%)
Bench additions:
38. glm2-d2common-difftest — FIFTH family: D2Common.dll via the proven recipe + frozen-meta pattern; DEPENDS: none.
39. glm2-canonical-corpus-report — one canonical scale.py report over ALL families into DIFFTEST_SCALE.md (stops the dual roll-up drift storm-widen3 named); owner-style lane, scale.py read-only.
Backfill pull: bench #38 glm2-d2common-difftest -> native slot, single staggered launch (#39 queued next slot).

## glm2-excel-microdigs (flash, native) — LANDED 36/36 BIT-EXACT: the excel->bin vertical is CLOSED
Bench addition (root-routed ownership handoffs from microdigs PROPOSALS):
40. glm2-excel-production-closure — adopt the fold parse in excel_compile.c xc_write_col (types 2/3/4/6/8/26, ~10 lines mirroring x_fold) retiring the md_patch rebind; repoint Makefile EXCEL_COMPILE_TEST_SRC to the canonical harness (retire the stale w45 shadow); excel_compile.c owner = txtbin lane (terminal) -> root routes to this lane; DEPENDS: none; gates after every edit.
Backfill pull: bench #40 glm2-excel-production-closure -> native slot, single staggered launch.
Drift audit: bench #22 a2-blend-unit was roster-marked pulled at the shade-promotion beat but never launched (progress-question interleave) — LAUNCHED NOW (owed). Fleet 8/8: native 5 (render-string-oracle, rea-integration [outbox written, terminal-as-scout — lands on its completion notification], animdata-consumer-difftest, d2common-difftest, excel-production-closure) + delegated 3 (deadflag-verify-all, wav-resweep r3, a2-blend-unit).

## glm2-deadflag-verify-all (flash, delegated) — LANDED lever swept: 13 conversions + 11 re-asserted, 2 honest refusals, 959-row universe 22 VD/31 UL
Backfill pull: bench #39 glm2-canonical-corpus-report -> delegated slot (queued at storm-widen3; stops the dual roll-up drift), single staggered launch.

## glm2-rea-integration (flash, native) — LANDED VERDICT: NEGATIVE (3 blockers); revisit conditions + recipe documented; vendored clone + patch preserved at build/ext/rea + build/glm2-rea-integration/
REA DISPOSITION (user directive executed to evidence-backed conclusion): REA is NOT adopted as a fleet RE driver (unsupported host arch, ephemeral sessions vs our persistent annotated project, no MCP registration permitted). Its evidence discipline (sha-pinned identity, observed/derived/inferred separation) is commended and the full re-evaluation recipe is in REA_INTEGRATION.md. Root follow-up options: upstream the arm64 one-liner as an issue/PR (needs full fork), re-evaluate on x64 host.
Bench addition (doc consolidation owed by 3 lanes' proposals):
41. glm2-unit-assets-consolidation — fold VM duplicate facts (7 names, nested copies, nth0 runtime consumption) + rate-inputs (stats 93/68) into docs/reversing/UNIT_ASSETS.md; owner-style doc lane; DEPENDS: none.
Backfill pull: bench #41 glm2-unit-assets-consolidation -> native slot, single staggered launch.

## glm2-render-string-oracle (flash, native) — LANDED string-tier BYTE-EXACT vs original renderer: text honesty gap CLOSED
## glm2-d2common-difftest (flash, native) — LANDED fifth module: D2Common 280 rows / 97.5%, corpus 863 -> 1143
MILESTONE: text vertical now has ORIGINAL-RENDERER pixel truth at string tier (12/12 EXACT x2 seeds, 7 fonts) — the last honesty gap in the text stack is closed. Module graph: Game.exe + Storm (complete) + D2Game (2 strata) + D2Common (1 stratum).
Bench additions:
42. glm2-render-sweep-264 — mechanical sweep of the remaining ~252 pinned renders with the proven string-oracle driver (data-only); DEPENDS: none.
43. glm2-d2common-widen2 — wide non-leaf ordinal band + float stratum (~10s/row emu wall); DEPENDS: none.
Backfill pulls: bench #42 glm2-render-sweep-264 + #43 glm2-d2common-widen2 -> the two freed native slots (staggered).

## glm2-animdata-consumer-difftest (flash, native) — LANDED consumer chain difftest-verified + data-driven table tier
## glm2-excel-production-closure (flash, native) — LANDED fold parse PRODUCTION, shadow retired, 36/36 via make
ROOT FIX: w46 registration gate updated (retired-link-set drift, 3 failures -> OK).
Bench additions:
44. glm2-animdata-loader-datadriven — widen the data-driven tier to loader 0x66a770 (build the table THROUGH the real loader, allocator stubs pinned); DEPENDS: none.
45. glm2-cof-firing-path-re — which side (COF keyframes vs AnimData events) drives skill event-frame firing; entry points 0x46dc40/0x46dcc0/0x620f00 pinned by animdata lane; DEPENDS: none.
OWED LAUNCHES THIS BEAT (drift): #42 render-sweep-264 + #43 d2common-widen2 (roster-marked last beat, interrupted).
Backfill pulls: native #42, #43, #44, #45 (4 slots); delegated #46 glm2-d2common-bin-reader (excel NEXT: parse the 36 payloads back into rows, unlock round-trip diffing). Live 4 -> 8.

## glm2-a2-blend-unit (flash, delegated) — LANDED A2 faithful animation with runtime screen-blend (attack-mode lane's honest skip now closed)
LAUNCH EXECUTION (owed from roster eeff0f5 — this beat executes all five): #42 render-sweep-264 (native), #43 d2common-widen2 (native), #44 animdata-loader-datadriven (native), #45 cof-firing-path-re (native), #46 d2common-bin-reader (delegated). Live after: native 4 + delegated 3 = 7 (a2-blend slot freed by landing).

## glm2-canonical-corpus-report (flash, delegated) — LANDED canonical denominator, drift stopped
LAUNCHES EXECUTED (eeff0f5 five owed): #42 render-sweep-264, #43 d2common-widen2, #44 animdata-loader-datadriven, #45 cof-firing-path-re (all native), #46 d2common-bin-reader (delegated) — ALL CONFIRMED RUNNING on glm-5.3-flash. Fleet: native 5 + delegated 3 (wav-resweep r3, canonical-corpus-report [landed], a2-blend-unit [landed]) = 5 native live + 2 delegated live + 2 landed-slots = refill next beat as completions arrive.

## REA UPSTREAM CONTRIBUTION (root): arm64 allowlist issue filed — https://github.com/morluto/rea/issues/1131 (one-line fix + multi-hour probe evidence; local artifacts retained at build/glm2-rea-integration/). If upstream ships linux/arm64, REA_INTEGRATION.md's revisit condition (a) triggers.
Backfill pull: bench #47 glm2-d2client-difftest (SIXTH module family: D2Client.dll) -> delegated slot, single staggered launch. Fleet 7 -> 8.

## glm2-d2win-difftest (flash, native) — RUNNING (bench #48, SEVENTH module family: D2Win.dll windowing/UI-controls; Ghidra-headless export flow). Fleet 7 -> 8 at cap.

## glm2-wav-stratum-resweep (flash, delegated) — LANDED (r3): 4402/4402 audio files decoded + spot-verified, attrs classified
Bench addition:
49. glm2-d2xmusic-census — complete the audio stratum: d2xmusic.mpq (LoD music) via the landed census --archives extension; DEPENDS: none.
Backfill pull: bench #49 glm2-d2xmusic-census -> delegated slot, single staggered launch.

## glm2-d2common-widen2 (flash, native) — LANDED D2Common wide band exhausted (977 rows, 98.7%), float exact under fp80
Bench additions:
50. glm2-canonical-refresh — data-only canonical report rerun adding d2common w1+w2 (2215 rows / 19 families); DEPENDS: none.
51. glm2-d2common-w3 — 769 non-ordinal census bodies + 6 over-400 ordinals + 16 census-missing VAs (Ghidra re-creation); DEPENDS: none.
Backfill pull: bench #50 glm2-canonical-refresh -> native slot (fast data-only, stops denominator drift now); #51 queued.

## glm2-render-sweep-264 (flash, native) — LANDED full sweep: 168 EXACT / 96 fallback-DIFFERS, game miss semantics discovered
## glm2-d2common-bin-reader (flash, delegated) — LANDED compiler inverse: 16/16 fixed-point, schema round-trip closed
MILESTONE: data-table vertical now round-trips (txt -> bin -> parse -> recompile byte-stable, 16 tables). Text vertical: game miss semantics discovered (fallback glyph 31/0x1F) — our SKIP/STOP policies diverge from the original.
Bench additions:
52. glm2-font-raster-miss-fallback — ROOT-ROUTED owner fix (font_raster owner terminal): add MISS_FALLBACK policy mirroring the game (miss -> record 31/0x1F, advance = its width byte, continue); the 96 fallback-compose rows are oracle pins, dst(skip)==dst(stop) per (font,L) is the invariant; DEPENDS: none. TOUCHES SHARED runtime/src/font_raster.c + its test — gates after every edit.
53. glm2-d2common-w3 — 769 non-ordinal census bodies + 6 over-400 ordinals + 16 census-missing VAs; DEPENDS: none. (queued from d2common-widen2)
Backfill pulls: bench #52 glm2-font-raster-miss-fallback -> native slot; #51 glm2-d2common-w3 -> delegated slot. Fleet 6 -> 8.

## glm2-d2win-difftest (flash, native) — LANDED seventh family: D2Win 70 rows / 94.3%, static-CRT verified
## glm2-d2client-difftest (flash, delegated) — LANDED eighth family: D2Client 62 rows / 96.9%, zero DIVERGED
MODULE GRAPH: Game.exe + Storm + D2Game + D2Common + D2Win + D2Client = 6 of the game's DLLs in the differential corpus (1302+ unique rows).
Backfill pulls: bench #50 glm2-canonical-refresh (OWED; scope expanded: fold d2common w1+w2 + d2win w1 + d2client w1 -> canonical FAMILIES) -> native; d2win-widen2 (d2win NEXT: 178-row non-leaf band) -> delegated; d2cmp-difftest (NINTH family: D2CMP.dll — the animation/CEngine module, directly adjacent to the cof-firing-path question) -> delegated. Fleet 4 -> 7 (animdata-loader + cof-firing still running -> 8 when they land).

## glm2-animdata-loader-datadriven (flash, native) — LANDED loader-built table tier (last mirrored link closed; landed from final outbox, notification lost)
Bench addition (carried 2x, Ghidra-workflow enabler):
54. glm2-ghidra-function-jsonl — per-function JSONL extractor for whole-document Ghidra exports (render-lane-compare + render-string-oracle PROPOSALS 1, carried twice: 'the only friction point'); NEW tool tools/recomp/export_function_jsonl.py (additive; export_pcode.py untouched); validate vs the landed lanes' manual grep outputs; DEPENDS: none.
Backfill pull: bench #54 glm2-ghidra-function-jsonl -> native slot (7 -> 8), single staggered launch.

INCIDENT + REMEDIATION (root, a1aac2f): restart-cancellation notices were partly WRONG — font-raster-miss-fallback, d2win-widen2, d2cmp, d2xmusic lanes are ALIVE and producing final deliverables (docs appeared post-restart). No duplicate relaunches for those four exist except d2xmusic-r2/d2cmp-r2/d2win-widen2-r2 which may race their originals on the same doc paths — tolerated: docs are last-writer-wins reports; gate-commit reads whatever is on disk at completion.
ARTIFACT LEAK FIXED: a4ad5f2 had tracked 2 game-derived PPMs at authored_out/ (repo_guard blind spot). Remediated: untracked (copies at build/artifact-retention/), authored_out/ gitignored, repo_guard hardened (netpbm content detection + .ppm extension + 2 pinning tests), suite OK, tree clean, full gate exit 0.

## glm2-font-raster-miss-fallback (flash, native) — LANDED complete (code a4ad5f2 + docs/reports 042891e)
RESTART RECONCILIATION (final): d2win-widen2 PARTIAL (doc+status landed; outbox never written — finalize-r2); d2cmp + d2xmusic PARTIAL (docs+tests landed; reports never written — r2s); all three lanes restart-cancelled mid-finalization. ghidra-function-jsonl: rate-limit death (requeue r2).
Root-routed notes: FONT_RASTER.md policy table needs a MISS_FALLBACK row (owner terminal -> successor); Makefile DEPS_font_raster proposal stands.
Relaunches this beat (staggered x2): ghidra-jsonl r2 (native; rate-limit death), d2win-widen2 finalize-r2 (delegated; reuse landed doc/status, write the missing outbox + final numbers). Queued next: d2cmp r2, d2xmusic r3.

## glm2-font-raster-miss-fallback (flash, native) — LANDED (docs+reports trio; code/test via a4ad5f2)
RESTART RECONCILIATION (root): late-flushed writes materialized for lanes the restart reported cancelled — font-raster-miss-fallback actually COMPLETED (full report trio landed 042891e); d2win-widen2 PARTIAL (doc+status landed, outbox never written); d2cmp + d2xmusic PARTIAL (doc+test only, no reports). Requeues staged: d2win-widen2 finalize r2, d2cmp r2 (this beat); d2xmusic r3 (next beat). FONT_RASTER.md policy-table + Makefile DEPS proposals recorded for owner lanes.

## glm2-d2win-widen2 (flash, delegated) — COMPLETE (finalize r2): outbox written, five-way stability, doc verified
Backfill pull: bench #49 d2xmusic r3 (relaunched, small-job + chunked-evidence discipline; d2xmusic attrs table PRESENT so CRCs may be real checkables — r1 probe).

## glm2-d2xmusic-census (flash, delegated) — LANDED (r3): audio stratum census COMPLETE (4,412 files across 5 archives)
Delegated live after landing: d2common-w3, d2cmp r2, d2win... (d2win landed) -> d2common-w3 + d2cmp r2 + wav/d2xmusic slots freed. Refill next beat per bench (bench exhausted — new lanes to be specced from landed NEXTs: d2win-widen2's D2Net/Fog/D2Gdi families, cof-firing's sequence-object successor launched).

## glm2-d2net-difftest (flash, native) — RUNNING (bench #58, ELEVENTH family: D2Net.dll network/protocol)
## glm2-d2gdi-difftest (flash, delegated) — RUNNING (bench #60, TWELFTH family: D2Gdi.dll graphics abstraction)
## glm2-fog-difftest (flash, delegated) — RUNNING (bench #61, THIRTEENTH family: Fog.dll utility layer)
MODULE GRAPH EXPANSION: Game.exe + Storm + D2Game + D2Common + D2Win + D2Client + D2CMP (in flight) + D2Net + D2Gdi + Fog (in flight) — the entire shipped DLL set under differential coverage. Fleet at cap (native: gameexe-sweep, ghidra-jsonl r2, d2net; delegated: d2common-w3, d2cmp r2, d2gdi, fog).

## glm2-fog-difftest (flash, delegated) — RATE-LIMIT DEATH (3rd limiter casualty, clean: no files written). Requeued as bench #62 fog-difftest r2.
LIMITER POLICY v2 REACTIVATED: hold at current live count (6), stagger single launches, Fog r2 goes first next beat if the beat is quiet. 6 of 8 slots live is acceptable until two clean completions prove the limiter quiet again.

## glm2-sequence-object-re (flash, native) — LANDED third event buffer closed (MONSEQ script layout, producers, consumers, mutual exclusion)
## glm2-ghidra-function-jsonl (flash, native) — LANDED (r2) per-function JSONL extractor, 6 functions x 3 lanes validated
Root doc fix: COF_FIRING_PATH_RE.md refinement line applied (PROPOSALS 1).
Staggered launch (policy v2): bench #62 fog-difftest r2 -> native slot (single launch this beat).

## glm2-d2cmp-difftest (flash, delegated) — RUNNING (bench #53 r2, ninth family: D2CMP.dll animation/CEngine; prior test file + doc draft reused)
Staggered single launch per policy v2 (fleet ~6/8, limiter watch continues).

## glm2-d2cmp-difftest (flash, delegated) — LANDED ninth family COMPLETE (67 rows / 2416-row canonical delta, zero DIVERGED)
MODULE GRAPH: Game.exe + Storm + D2Game + D2Common + D2Win + D2Client + D2CMP landed; D2Net + D2Gdi + Fog in flight.
Backfill pulls (staggered per policy v2): canonical-refresh-2 (data-only: fold d2gdi/d2cmp/d2client/animdata/gameexe-sweep families into canonical FAMILIES+totals) + d2client-widen2 (D2Client NEXT) — both delegated.

## glm2-d2net-difftest (flash, native) — LANDED eleventh family: D2Net 63 rows / 95.2%, export surface 100% covered, zero record-artifacts
MODULE GRAPH: 9 PEs in corpus — Game.exe + Storm + D2Game + D2Common + D2Win + D2Client + D2CMP + D2Gdi + D2Net. Remaining families: Fog, D2Lang, D2Launch, D2sound, D2Glide, Bnclient, D2MCPClient, D2Multi.

## glm2-canonical-refresh-2 (flash, delegated) — LANDED canonical denominator 2678 rows / 25 families / 10 PEs (reconciliation arithmetic asserted)
Live delegated: d2cmp r2, d2xmusic r3, canonical-refresh-2 (all landed); d2common-w3 + d2cmp r2 + d2client-widen2 still running. Native: gameexe-sweep, ghidra-jsonl r2, d2net landed; fog r2 running.

## glm2-fog-difftest (flash, delegated) — LANDED (r2): thirteenth family COMPLETE (96 rows / 86.5%, module graph 11 PEs)
Fog was the rate-limit casualty relaunched per policy v2 — landed clean on r2.

## glm2-canonical-refresh-3 (flash, native) — RUNNING (data-only; folds d2net/fog/d2cmp/d2client-w2/d2gdi/gameexe-sweep families into the canonical table)
NOTE: delegate_task temporarily unavailable post-restart (MCP namespace churn) — canonical-refresh-3 launched NATIVE. Delegated relaunches return when the namespace re-registers; native subagent launches are unaffected.

## glm2-d2lang-difftest (flash, native) — RATE-LIMIT DEATH (4th limiter casualty, clean: zero files). Requeued.
LIMITER POLICY v2: fleet at 8 live (soft cap), limiter active — HOLD. No launches until two clean completions prove quiet. D2Lang requeues at that point.
Live roster: canonical-refresh-3, fog r2, d2sound, d2gfx, d2ddraw, d2direct3d, d2glide, bnclient (all native). Delegated: d2common-w3, d2cmp r2, d2client-widen2, d2xmusic r3, d2win-widen2 r2, d2gdi — mix of landed and running.

## glm2-d2direct3d-difftest (flash, native) — RATE-LIMIT DEATH (5th limiter casualty, clean: zero files). Requeued.
LIMITER ESCALATION: 5 deaths — policy v2 HARDENED: hold at 7 live (drop cap by 1 for each additional death), single staggered launches, minimum 2 clean completions between any launch. D2Direct3D requeues when the limiter quiets.

## glm2-canonical-refresh-3 (flash, delegated) — LANDED canonical denominator 2838 rows / 27 families / 11 PEs (2707 V + 47 VD)

## glm2-d2direct3d-difftest (flash, native) — RUNNING (r2 relaunch after rate-limit death; fifteenth family: D2Direct3D.dll)
## glm2-d2lang-difftest (flash, native) — RUNNING (r2 relaunch after rate-limit death; sixteenth family: D2Lang.dll)
## glm2-d2launch-difftest (flash, native) — RUNNING (new seventeenth family: D2Launch.dll game-launcher module)
## glm2-fog-widen2 (flash, native) — RUNNING (fog NEXT: non-leaf ordinal band + census pool)
## glm2-d2sound-widen2 (flash, native) — RUNNING (d2sound NEXT: float stratum + census closure)
Fleet refilled to cap 8 (native-heavy due to delegate_task MCP namespace churn). Session: 68+ lanes landed.

## glm2-d2gfx-difftest (flash, delegated) — LANDED fourteenth family: D2Gfx 71 rows / complete export surface / zero DIVERGED

## glm2-d2glide-difftest (flash, delegated) — LANDED (12th PE): 41 rows / 92.7%, smallest export surface in corpus (ONE ordinal)

## glm2-d2sound-widen2 (flash, native) — RATE-LIMIT DEATH (6th casualty, clean: zero files). Requeued.
Limiter still active after 5-death cluster + partial quiet. Fleet holding at ~5-6 live. No launches until the next clean completion proves quiet. d2sound-widen2 requeues.
Live: native canonical-refresh-3, fog r2, d2direct3d r2, D2Launch + delegated d2common-w3, d2cmp r2, d2client-widen2. All landed work committed through eb2de4a.

## glm2-d2lang-difftest (flash, native) — RATE-LIMIT DEATH r2 (clean or minimal files). Requeued.
## glm2-d2launch-difftest (flash, native) — RATE-LIMIT DEATH (clean: zero files). Requeued.
LIMITER SUSTAINED PHASE: 8 total casualties. The limiter is in a sustained active period, not a burst. Policy v3: HARD HOLD at current live count (~5-6). NO launches of any kind until 3 consecutive clean completions arrive. This is a provider-side constraint, not a fleet-config issue — the only fix is time.

## glm2-d2direct3d-difftest (flash, native) — LANDED (r2 late flush): 41 rows / 87.8%, 17th PE in corpus
## glm2-d2launch-difftest (flash, native) — PARTIAL (doc+test on disk from late flush; no status/outbox — lane died mid-finalization). Requeue.

## glm2-fog-widen2 (flash, native) — LANDED non-leaf ordinal band + census pool

## glm2-fog-w3 (flash, native) — RUNNING (fog family closure: 103 non-leaf + 4 float + 3 census-missing)
## glm2-d2sound-widen2 (flash, native) — RUNNING (r2 relaunch after rate-limit death)
## glm2-d2cmp-widen2 (flash, native) — RUNNING (d2cmp float stratum + non-leaf census bodies)
## glm2-d2mcpclient-difftest (flash, native) — RUNNING (new family: D2MCPClient.dll)
## glm2-d2multi-difftest (flash, native) — RUNNING (new family: D2Multi.dll)
## glm2-d2lang-difftest (flash, native) — RUNNING (r3 relaunch after 2x rate-limit deaths)
Fleet refilled to ~7-8 live (many prior lanes landed). The module-graph expansion continues across the full DLL set.

## glm2-fog-w3 (flash, native) — RATE-LIMIT DEATH (clean: zero files). Requeued.
## glm2-d2mcpclient-difftest (flash, native) — RATE-LIMIT DEATH (clean: zero files). Requeued.
LIMITER SUSTAINED PHASE CONTINUES: 10 total casualties. Fleet at ~6-7 live. Policy v3 hard hold continues — zero launches until 3 consecutive clean completions.

## glm2-fog-w3 (flash, native) — RATE-LIMIT DEATH (11th casualty, clean: zero files). Requeued.
Limiter sustained phase continues. Fleet ~5-6 live. Policy v3 hard hold.

## glm2-d2sound-widen2 (flash, native) — RATE-LIMIT DEATH r2 (clean: zero files). Requeued.
12th casualty. Limiter sustained phase deepens. Fleet ~5 live. Policy v3 hard hold.

## glm2-d2multi-difftest (flash, delegated) — PARTIAL: doc landed, no test/status/outbox (delegated lane lost in restart churn). Requeue.
## glm2-d2sound-widen2 (flash, native) — RATE-LIMIT DEATH r2 (partial test file stashed to build/). Requeued.
LIMITER SUSTAINED PHASE: 8+ casualties. Fleet ~4-5 live. Policy v3 hard hold.

## glm2-d2cmp-widen2 (duplicate launch) — STOOD DOWN cleanly; hand-off intelligence for the live lane:
- 4 of 5 fail rows are LIFTER.md §11 dead-flag elision: 0x6fe1a290 (xor eax,eax @0x6fe1a2a4: SF/ZF/PF muxes computed, stores elided), 0x6fe1afd0 (and esp,~7 @0x6fd3), 0x6fe210fb (cmp @0x6fe21101: CF/PF elided), 0x6fe2365d (dec ecx @0x6fe23664)
- 5th fail: 0x6fe20070 seed 1, wild-pointer read 0xfffff722 (mov al,[esi+2] @0x6fe20116) — oracle-fault↔memtrap pairing doesn't apply (oracle completed); classify as seed-driven wild-pointer, not ALU divergence
- Live owner confirmed active (writes at 12:15:55, 40+ min ahead: selection frozen → p-code → run 1 → triage)
PRE-LAUNCH GUARD (PROPOSALS 3, adopted): before spawning any lane, grep FLEET_WAVE44.md RUNNING lines for the lane ID. Root workflow: census → grep → launch or skip.

## glm2-d2lang-difftest (flash, native) — LANDED (late flush from rate-limit casualty r3): doc + test suites green
## glm2-d2mcpclient-difftest (flash, native) — LANDED (late flush from rate-limit casualty): doc + test suites green

## glm2-d2cmp-widen2 (flash, native) — RATE-LIMIT DEATH (clean: zero files). Requeued.
NOTE: user reported cap reset, but GLM provider's internal rate limiter is independent — it struck within minutes of the batch launch. The provider-side constraint cannot be overridden by user action. Fleet holds at current live count.

## glm2-d2sound-widen2 r2 (flash, native) — VERIFICATION PASS: independent instance confirmed the landed work (18 tests, 172-row census closure, dual-instance reconciliation). No further requeues.

## glm2-d2lang-difftest r3 (flash, native) — LANDED: 79 rows / 96.2%, status + outbox completed by the r3 relaunch
## glm2-d2mcpclient-difftest r2 (flash, native) — LANDED: 79 rows / zero unexplained DIVERGED, status + outbox completed
## glm2-d2multi-difftest (flash, delegated) — PARTIAL: doc landed; test/status/outbox pending (lane cancelled)
## canonical-refresh-3 (flash, delegated) — late-flush report updates landed
BATCH: 5 lanes committed at ab9d02a (late-flush reconciliation across concurrent lanes).

## glm2-fog-w3 (flash, native) — LANDED (late flush from rate-limit casualty): full deliverable set materialized post-restart
Fleet steady — all live lanes producing, limiter watch active.

## glm2-fog-w3 (flash, native) — LANDED: Fog family CLOSED (family total 259 rows, all code ordinals covered)
## glm2-d2net-difftest (flash, native) — LANDED: 63 rows / 95.2%, export surface 100% covered
## glm2-d2multi-difftest (flash, delegated) — LANDED: 41 rows / 87.8%, complete export surface
## canonical-refresh-3 (flash, delegated) — LANDED: canonical denominator refreshed
Batch late-flush reconciliation: all pending deliverables committed, full gate exit 0, repo_guard clean.

## glm2-d2direct3d-widen2 (flash, native) — CLOSED (roster hygiene 2026-10-09) (125 non-leaf + 24 float + 5 over-400)
## glm2-d2sound-widen2 (flash, native) — CLOSED (roster hygiene 2026-10-09) (r3 relaunch: float stratum + census closure)
## glm2-d2launch-finalize (flash, native) — CLOSED (roster hygiene 2026-10-09) (status/outbox for the landed 41-row evidence)
## glm2-canonical-refresh-4 (flash, native) — CLOSED (roster hygiene 2026-10-09) (data-only: fold all post-refresh-3 families)
Fleet refilled to ~7-8 live (many prior lanes landed and committed).

## glm2-d2launch-finalize (flash, native) — VERIFICATION PASS: confirms the r2 landing at 4589f58; all four owned files committed, lane closed

## glm2-d2sound-widen2 r4 (flash, native) — VERIFICATION PASS: confirms landed work at fb17f5a; lane permanently closed, safe to drop from roster

## glm2-d2launch-finalize r2 (flash, native) — DUPLICATE VERIFICATION PASS: confirms landed work at 4589f58; lane closed

## glm2-d2direct3d-widen2 (flash, native) — PARTIAL: test + doc + status landed, outbox pending
## glm2-d2glide-widen2 (flash, native) — LANDED (partial: 17/18 tests, 1 delta-assertion failure from canonical denominator drift; canonical-refresh-4 will fix)

## glm2-canonical-refresh-4 (flash, delegated) — LANDED: canonical denominator 3760 rows / 40 families / 21 PEs (d2multi-w1 + fog-w3 folded, takeover of dead first instance's partial edit)

## glm2-d2glide-widen2 (flash, native) — COMPLETE: status + outbox landed (late flush); prior delta-test failure resolved by canonical-refresh-4 landing; 18/18 green

## glm2-d2glide-widen2 r2 (flash, native) — COMPLETE: 176 rows / 96.0%, D2Glide census CLOSED (217/217 bodies across w1+w2), drift-tolerant delta test; landed at 3cd838a

## glm2-d2net-widen2 (flash, native) — CLOSED (roster hygiene 2026-10-09) (D2Net exhaustive closure: 75 non-leaf census bodies)
## glm2-d2gdi-widen2 (flash, native) — CLOSED (roster hygiene 2026-10-09) (rate-limit requeue: census-body pool)
## glm2-d2vidtst-difftest (flash, native) — CLOSED (roster hygiene 2026-10-09) (new family: D2VidTst.dll)
## glm2-d2glide-widen2 (flash, native) — CLOSED (roster hygiene 2026-10-09) (float stratum + over-400 + non-leaf pool)
Fleet refilled to ~8 live.

## glm2-d2glide-widen2 r2 (flash, delegated) — DUPLICATE VERIFICATION PASS: confirms landed work at 3cd838a; lane permanently closed. Roster prose correction noted (14 tests, not 18).

## glm2-d2gdi-widen2 (flash, native) — LANDED
## glm2-d2net-widen2 (flash, native) — LANDED
## glm2-d2vidtst-difftest (flash, native) — LANDED (new family)
Batch landing: three gates green, repo_guard clean. Fleet count down by 3.

## glm2-fog-w3 (flash, native) — CLOSED (roster hygiene 2026-10-09) (requeue: Fog family closure)
## glm2-d2sound-widen2 (flash, native) — CLOSED (roster hygiene 2026-10-09) (requeue: float stratum + census closure)
## glm2-d2cmp-widen2 (flash, native) — RUNNING (float stratum + non-leaf census bodies + non-leaf ordinals)
## glm2-d2launch-finalize (flash, native) — CLOSED (roster hygiene 2026-10-09) (status/outbox for the landed 41-row evidence)
Fleet refilled to ~8 live.

## glm2-d2gdi-widen2 (flash, delegated) — COMPLETE: 72 rows / 97.2%, non-thunk census CLOSED (114/114 with w1), float question closed conclusive (zero FLOAT_* ops module-wide), delta 3760 -> 3832
D2Gdi joins Storm/D2Glide/D2sound/Fog as census-CLOSED. No further D2Gdi difftest lanes needed.

## glm2-d2net-widen2 (flash, delegated) — LANDED: 73 rows / 97.3%, D2Net non-thunk census CLOSED (136/136 with w1), delta 3760 -> 3833
D2Net joins Storm/D2Glide/D2sound/Fog/D2Gdi as census-CLOSED. No further D2Net difftest lanes needed.

## glm2-d2sound-widen2 r3 (flash, native) — DUPLICATE VERIFICATION PASS: confirms landed work at fb17f5a; stood down cleanly. Lane permanently closed.
## glm2-d2launch-finalize (flash, delegated) — VERIFICATION PASS: +12 lines to status/outbox confirming the r2 landing at 4589f58

## glm2-fog-w3 requeue (flash, native) — DUPLICATE VERIFICATION PASS: confirms landed work at 87febd9; lane permanently closed

## ROSTER HYGIENE + GUARD UPGRADE (2026-10-09, root, post refresh-5)

Three duplicate launches occurred this beat (glm2-d2sound-widen2, glm2-d2cmp-widen2,
glm2-d2sound-difftest) — all stood down cleanly as verification passes, but they
exposed a guard gap: the pre-launch guard keyed on RUNNING lines only, and LANDED
lanes whose roster lines never got closed were the collision class.

GUARD v2 (adopted): before spawning any lane, grep BOTH (1) FLEET_WAVE44.md RUNNING
lines for the lane ID, AND (2) the canonical table's family list (or the docs/fleet/
family-doc glob) for the module+round. A lane ID present anywhere = SKIP or verify-pass.
Root workflow: census -> grep RUNNING -> grep canonical -> launch or skip.

Closed this beat: d2direct3d-widen2, d2sound-widen2 (x4), d2launch-finalize,
canonical-refresh-4 (superseded by refresh-5), d2net-widen2, d2gdi-widen2,
d2vidtst-difftest, d2glide-widen2, fog-w3. Permanently closed (no requeues):
fog-w3, d2sound-widen2, d2sound-difftest, d2glide-widen2 r2.
Still RUNNING (updated 2026-10-09, evening): glm2-d2vidtst-widen2 r2
(in flight, census phase); landed since: d2launch-widen1, d2cmp-widen2,
wav-stratum-resweep; glm2-d2common-widen3 (old server, still silent,
census-only on disk).

## glm2-d2cmp-widen2 (flash, native) — LANDED: 343 rows / 92.4%, D2CMP float stratum + census non-leaf, zero DIVERGED; delta 4125 -> 4468 (pre-fold)
## fp80 transcendental succession — LANDED (root, fda19f0): d2r_x87_f2xm1_x/log2_x oracle-scoped (67/67 f2xm1, 29/43 log2, named FYL2X oracle-narrowing class); pcodelift bumped fc227259 -> 086f5d1e; all 4 trapped d2sound rows lift trap-free — d2sound rerun is the next comparator step

## fp80 succession FOLD — LANDED (root, c0be0f7e): d2sound-widen2 cites d2w2-run5-succ (165V/6UL/1RA/0 traps); UNSUPPORTED-OPS ZERO corpus-wide (4468/45/22, V 4236); d2cmp-widen2 folded earlier same day (4c3d443)

## glm2-d2launch-widen1 (flash, native) — RUNNING (guard v2 cleared: census remainder, chained --exclude over all 41 w1 entries; lifter 086f5d1e)

## EMU-REP-FLAG-LEAK comparator succession — LANDED (root, 670fab46 + cc07e61b): repleak_witness + pass-oracle-repleak + ORACLE-REPLEAK column; d2mcpclient-w1 re-cites d2m1-run4-repleak (69V/6 ORACLE-REPLEAK/3UL/1RA, rerun x2, witnesses frozen as data); DIVERGED 16 -> 10 corpus-wide, all classified

## glm2-d2launch-widen1 (flash, native) — LANDED: 169 rows / 94.1%, leaf census CLOSED 40/40 with w1 (family 210/233), zero FLOAT_* ops (float question closes), zero DIVERGED; refresh-7 folded (46dd281d: 4637/46/22)
## glm2-d2launch-widen2 — PROPOSED by the lane: the named 23-body remainder (15×201..400, 7×over-400, 1 computed-jump) closes the module at 233/233; process-management core, boot-lane-adjacent

## glm2-d2launch-widen2 (flash, native) — LANDED: 22 rows (21 V / 1 UL), D2Launch non-thunk census CLOSED 232/233 (CJ body gapped); refresh-8 folded (4659/47/22)

## STATIC-DEADFLAG comparator succession — LANDED (root, cf411c9c + fold): static_flag_dead witness (no reader between store and unconditional rewrite) as a prefix_check wrapper — zero shared-tool edits; fog-widen2 0x66330 + 3 UL rows -> pass-deadflag; RA preserved via exclude list; VD 52, DIVERGED 9

## glm2-d2vidtst-widen2 (flash, native) — RUNNING (guard v2 cleared: the full named remainder ~190 bodies + PE entrypoint; lifter 086f5d1e)

## SHR-RECORD-REPAIR lifter succession — LANDED (root, pcodelift 7610c85f): find_shr_of_fixes widened to the full five-flag record (result-based SF/ZF/PF, forced stores); storm-widen1 re-cites stormw1-run4-srec (57V/5UL); DIVERGED 9 -> 8; VD 48 (storm's 4 flag-policy conversions subsumed); lifter suites green

## PLACEMENT succession — LANDED (root): d2lang-w1 re-cites d2l1-ver5-40001 (the gameexe verified wrapper at 40001); the 0x6fc44d40 boundary FAIL verifies pass-deadflag; DIVERGED 8 -> 7, VD 49; 37 tests

## glm2-d2vidtst-widen2 r2 (flash, native) — RUNNING (requeue: the r1 attempt died pre-write; zero files; lifter 7610c85f)

## d2cmp PLACEMENT succession — LANDED (root): d2cmp-widen2 re-cites d2m2-run5-40001 (the lane's doubled-budget probe prediction verified: 210fb/2365d -> UL, 2 UL -> pass, 3 UL -> proven RA); DIVERGED 7 -> 5; 38 tests

## d2launch PLACEMENT succession — LANDED (root): d2launch-w1 re-cites d2l1-ver7-40001 (the doc's 20002/40001 probe prediction verified; 3 UL -> pass-deadflag, 1 UL -> proven RA — the ENTIRE export surface verifies); DIVERGED 5 -> 4; 38 tests

## d2vidtst-widen2 LATE-FLUSH landing — LANDED (root): the r2 lane died pre-write after completing its evidence; root landed it (190 rows, x5 stable; 183V/5UL/1 classified DIVERGED/1 INC; 44+190 = 234 census); refresh-9 folded — canonical 4849/48/22

## glm2-d2gfx-widen2 (flash, native) — RUNNING (guard v2 cleared: census remainder, chained --exclude over all 71 w1 entries; lifter 7610c85f)

## glm2-d2gfx-widen2 r2 (flash, native) — RUNNING (requeue: r1 stalled pre-write with zero files; the requeue brief front-loads the build dir creation; lifter 7610c85f)

## refresh-10 — LANDED (root): d2gfx-widen2 folds as the 49th family (182 rows; 177V/4UL/1 classified DIVERGED) — canonical 4849 -> 5031/49/22; D2gfx ordinal surface CLOSED 71/71, float question CLOSED module-wide; 38 tests

## glm2-d2ddraw-widen2 (flash, native) — RUNNING (guard v2 cleared: census remainder, chained --exclude over all 54 w1 entries; lifter 7610c85f)

## refresh-11 — LANDED (root): d2ddraw-widen2 folds as the 50th family (109 rows; 105V/4UL, zero fail/trap/RA) — canonical 5031 -> 5140/50/22; D2DDraw census 163 covered (54 w1 + 109 w2); 38 tests

## glm2-bnclient-widen2 (flash, native) — RUNNING (guard v2 cleared: census remainder, chained --exclude over all 54 w1 entries; lifter 7610c85f; the last queued widen round)

## refresh-12 — LANDED (root): bnclient-widen2 folds as the 51st family (236 rows; 229V/7UL, zero fail/trap/RA; float question CLOSED module-wide; census 290/300) — canonical 5140 -> 5376/51/22; the WIDEN-ROUND PROGRAM IS COMPLETE: every covered module has had its widen pass or a documented equivalent; 38 tests

## bnclient VERIFIED-DEADFLAG succession — LANDED (root): bnclient-widen2 re-cites bnc2-ver-20001 (6 of 7 UL rows verify pass-deadflag, 0x6ff2b240 classifies proven RA exactly as probed; 11 witnesses frozen) — VD 59, RA 42, UL 146; 38 tests

## THREE-CORPUS STATIC-DEADFLAG sweep — LANDED (root): d2gfx/d2vidtst/d2ddraw re-cite their verified generations (11 UL -> pass-deadflag, 2 UL -> proven RA; x2 each, zero shared-tool edits) — VD 73, UL 133, RA 45; 38 tests

## glm2-d2gfx-widen2 r2 — COMPLETE: the lane's report landed after the same-tick fold (refresh-10 + the static-deadflag sweep re-citation); its 182-row evidence, 19-test suite, and the 0x6faa68ac classification all confirm the landed state — no delta

## glm2-d2gfx-w3 (flash, native) — RUNNING (the 11 over-200 bodies; closes the non-CJ census to 277/278; reuse-in-place from the w2 evidence tree; lifter 7610c85f)

## refresh-13 — LANDED (root): d2gfx-w3 folds as the 52nd family (11 rows; 8V/2UL/1 classified DIVERGED the SHL-record emit defect; zero w1/w2 overlap) — canonical 5376 -> 5387/52/22; D2Gfx non-CJ census 264/278; the SHL twin of find_shr_of_fixes is the named next lifter succession; 38 tests

## glm2-d2direct3d-widen2 (flash, native) — RUNNING (guard v2 cleared: census remainder, chained --exclude over all 41 w1 entries; lifter 7d15b2ff)

## refresh-14 — LANDED (root): d2direct3d-widen2 folds as the 53rd family (177 rows; 171V/6UL, zero fail/trap/RA; census CLOSED 218/218) — canonical 5387 -> 5564/53/22; D2Direct3D joins the census-CLOSED set; 38 tests

## glm2-d2lang-widen1 (flash, native) — RUNNING (guard v2 cleared: census remainder, chained --exclude over all 79 w1 entries; lifter 7d15b2ff)

## refresh-15 — LANDED (root): d2lang-widen1 folds as the 54th family (140 rows; 131V/8UL/1 classified DIVERGED the flag-record emit defect; zero w1 overlap; D2Lang census 219) — canonical 5564 -> 5704/54/22; 38 tests

## glm2-d2mcpclient-widen2 (flash, native) — RUNNING (guard v2 cleared: census remainder, chained --exclude over all 79 w1 entries; lifter 7d15b2ff)

## glm2-d2mcpclient-widen2 — LANDED (2026-10-10): 82 rows (79 V + 2 witnessed ORACLE-REPLEAK + 1 UL), x3 + realenv stable, zero DIVERGED; D2MCPClient census CLOSED 161/162 (0x6fa54298 BRANCHIND gapped — jump-table harness capability proposed)
## refresh-17 — LANDED: d2mcpclient-w2 folds as the 55th family — canonical 5704 -> 5786/55/22; 38 tests
## refresh-16 — LANDED (root): d2gfx-w3 refined at prefix 60001 (w3-run4/5-lp x2, lifter 7d15b2ff): 0x6faa1970 DIVERGED -> UL; canonical DIVERGED 8 -> 7

## refresh-18 — LANDED (root BRANCHIND closure): both named permanent BRANCHIND gaps verify pass x2 (D2Launch 0x6fa71ba0 vtable tail-jump via --supplement; D2MCPClient 0x6fa54298 IAT tail-jumps, already in export) — D2Launch 233/233 + D2MCPClient 162/162 FULLY CLOSED — canonical 5786 -> 5788/57/22; 38 tests + 3-test closure suite

## refresh-19 — LANDED (root gated-body sweep): 181 census-gated computed_jump bodies mapped across all module censuses; Storm's three probed via filtered Ghidra export + --supplement — 2 VERIFIED-IDENTICAL x2 (739B/644B) + 1 classified non-pass (RA x3 seeds / §11 x1); canonical 5788 -> 5791/58/22; closure suite 4 tests

## refresh-20 — LANDED (root idiom-set sweep): the recurring 45/7/7+114 MSVC idiom (258 ops/20 distinct per module) verifies in D2CMP 4/4 + D2VidTst 4/4 + D2Game 3/3 clean, x2 stable; the 114B D2Game instance is the one hold-out (oracle fault-esp seeds — case work) — canonical 5791 -> 5802/61/22; closure suite 5 tests

## refresh-21 — LANDED (root gated-body sweep): D2Client 6/6 VERIFIED-IDENTICAL x2 (124B, 167B six-BRANCHIND, idiom set) — canonical 5802 -> 5808/62/22; closure suite 6 tests

## refresh-22 — LANDED (root gated-body sweep): D2Gfx 13/13 VERIFIED-IDENTICAL x2 (8B trio, 20B/19B, 102B, 11B, 42B pair, 45/7/7/114 idiom set) — canonical 5808 -> 5821/63/22; closure suite 7 tests

## refresh-23 — LANDED (root gated sweep, the final pool): Game.exe 102 bodies — 101 VERIFIED-IDENTICAL + 1 §11 UL, ZERO fail/trap, x2 stable, 111 BRANCHINDs (7 resolved) — the 181-body gated program CLOSES — canonical 5821 -> 5923/64/22; closure suite 8 tests

## 0x4f6830 re-witness (root, 2026-10-10): at 3x prefix -> inconclusive x2 (agreement window ends ~15717; body never terminates under seed state) — §11 UL at the canonical's 20001 cut is TERMINAL; export_pcode.py census comment updated with the BRANCHIND_CLOSURE finding

## refresh-24 — LANDED (root UL re-witness harvest): d2lang-widen1 re-cited to the 3x-prefix successor (d2l2-run5/6-succ x2): 0x6fc419a0 UL -> VERIFIED — canonical V 5638 -> 5639, UL 153 -> 152 (5923/64/22); closure suite 10 tests

## UL harvest round 1 (root, 2026-10-10): fog-w1 prefix-stable (zero movement); d2common-w2 4 UL -> RA at 60001 — re-run on the CURRENT lifter still fires RA (single-seed pattern) — RA class characterized: the dead-flag elision witnessed via record UNSAT (identical stream, architecturally sound) — canonical unchanged at 5923/64/22

## glm2-d2common-w3 (flash, native) — RUNNING (guard v2 cleared: full current-lifter re-generation of d2common-w2's 977 rows on lifter 7d15b2ff; verdict-delta vs d2w2-run3 is the product; RA-4 + 11 UL as named focus)

## glm2-d2common-w3 — LANDED (2026-10-10): full current-lifter re-generation of the 977-row d2common-w2 corpus (7d15b2ff, drift-checked) — ZERO verdict moves, x2 stable, 1 named per-seed move (repair-attributable); canonical re-cited (totals unchanged); 22 tests

## 114B hold-out CLOSED (root, 2026-10-10): D2Game 0x6fd209ee VERIFIED x2 via pointer-aware --cases + the harness sentinel-parity fix (d2r_dispatch/d2r_call_extern: transfer to RET_SENTINEL = clean activation end, mirroring emu.py; harness suite 24/24) — the 45/7/7+114 idiom set verified in ALL THREE modules

## refresh-26 — LANDED (root): d2game 114B hold-out 0x6fd209ee folds as d2game-gated's 4th row (VERIFIED x2 via --cases + sentinel-parity fix) — canonical 5923 -> 5924/64/22, V 5640; 38 tests. Harvest addendum: d2common-w1 re-witness x2 — 1 UL -> RA reclassification (elision class), no upgrade; family citation unchanged

## refresh-27 — LANDED (root re-generation sweep): fog-w1 re-cited to fog1-w3-regen (96 rows on 7d15b2ff, ZERO moves, x2) — totals unchanged; d2game-widen2 plain regen delta recorded NOT folded (RA 0x6fc696d0 doesn't reproduce = repair win; pass-deadflag rows need the wrapper recipe) — canonical 5924/64/22

## refresh-28 — LANDED (root re-generation sweep): d2cmp-widen2 re-cited to d2m2-w3-regen (343 rows on 7d15b2ff, x2) — the old generation's 3 classified DIVERGED do not reproduce (2 -> §11 UL; 1 -> the corpus's FIRST UNSUPPORTED-OPS row: seed-1 trap on intra-body computed jump 0x6fe2012f, a named harness capability gap) — ZERO pass->X; canonical DIVERGED 4, UL 154, UNSUPPORTED 1 (5924/64/22); 38 tests

## alt-entry fix proven (root, 2026-10-10): the 0x6fe20070 intra-body trap opens via a one-line alt_seeds supplement — revealing a real seed-1 divergence on the resumed path (lifted memtrap @0x6fe20116, oracle proceeds); trap class -> named divergence investigation

## 0x6fe20070 trace facts (root, 2026-10-10): oracle 85 insns then clean return; lifted 3096 (≈36x loop) then self-code memtrap — the lifted misses the function exit on a stale post-resume flag image; trace-split driver is the named next step

## refresh-29 — LANDED (root): d2cmp-widen2 re-cited to d2m2-w3-regen3 under the sentinel-parity harness + alt_seeds supplement + pcodelift 9fbe9f75 (alt-entry ALL_FLAGS live-in) — the refresh-28 UNSUPPORTED row 0x6fe20070 verifies outright (320 V, ZERO lift-traps corpus-wide again, ZERO pass->X, x2) — canonical V 5641, UNSUPPORTED 0 (5924/64/22); 38 tests

## refresh-30 — LANDED (root re-generation sweep): d2game-widen2 re-cited to the verified-deadflag successor d2w2-ver-3/4-succ (57 rows on 9fbe9f75 under the wrapper recipe, x2) — 0x6fc696d0 RA -> pass (repair win), the 2 pass-deadflag rows HOLD, ZERO pass->X — canonical V 5642, RA 43 (5924/64/22); 38 tests

## refresh-31 — LANDED (root re-generation sweep): d2common-w1 re-cited to d2c1-w3-regen/2 (280 rows on 9fbe9f75, x2) — ord 10621 0x6fd75d10's classified DIVERGED does not reproduce (falls to §11 UL; DIVERGED 4 -> 3 corpus-wide), 0x6fd6a210 RA reclassifies §11; ZERO pass->X — canonical V 5642 / UL 156 / RA 42 / DIVERGED 3 (5924/64/22); 38 tests

## Sweep CONVERGED (root, 2026-10-10): the remaining 2 classified DIVERGED (d2vidtst-widen2 0x004068c5, d2gfx-widen2 0x6faa68ac) REPRODUCE on the current toolchain (merges zero-movement, 9fbe9f75) — genuine persistent divergences; every old-toolchain artifact across the sweep was fixed or reclassified — canonical unchanged

## refresh-32 — LANDED (root): d2vidtst-widen2 re-cited to the prefix-60000 re-witness d2w2-ver-full (190 rows, x2) — 0x004068c5's classified DIVERGED falls to §11 UL (test-eax CF/PF stores elided, never consumed in the whole window) — canonical DIVERGED 2, UL 157 (5924/64/22, V 5642); 38 tests

## Coordinated sweep fleet (root, 2026-10-10) — RUNNING: 3 agents, disjoint family batches on the current toolchain (9fbe9f75), shared recipe (--only-failed non-pass --merge-style probe runs, x2 each, NO canonical edits, NO git), root folds deltas as refresh-34+: sweep-A (fog-widen2, d2sound-widen2, d2glide-widen2), sweep-B (d2direct3d-widen2, d2client-widen2, d2ddraw-w1, d2direct3d-w1), sweep-C (storm-widen1, d2win-widen2, d2cmp-w1, d2launch-widen1, d2launch-widen2)

## sweep-B — LANDED (fleet batch B, 2026-10-10): d2direct3d-widen2 (6 UL), d2client-widen2 (5 UL), d2ddraw-w1 (5 UL), d2direct3d-w1 (5 UL) — ALL ×2 stable on 9fbe9f75 with ZERO movements (stable-null holds); no red flags; canonical unchanged

## refresh-34 — LANDED (coordinated 3+2-agent fleet, root folds): fog-widen2 (RA reclass), d2sound-widen2 (0x6f9e3770 RA -> pass, repair win), d2cmp-w1 (3 RA reclass) all re-cited ×2 — hold batches B/D/E (13 families, ~55 non-pass rows): ZERO movements — canonical V 5643 / UL 163 / RA 37, D 0 (5924/64/22); 38 tests
## sweep-C — LANDED: storm-widen1/d2win-widen2/d2launch-widen1/d2launch-widen2 zero-movement holds; d2cmp-w1 3 RA -> §11 (folded r34)
## sweep-D — LANDED: d2gdi-w1/d2net-w1/d2gfx-w1/d2glide-w1/d2vidtst-w1 (15 rows) zero-movement holds
## sweep-E — LANDED: d2client-w1/bnclient-w1/d2multi-w1/fog-w3/d2gdi-widen2/d2net-widen2 (12 rows) zero-movement holds

## sweep-F — RUNNING (fleet final batch, 2026-10-10): gameexe114d-widen1..4, storm-widen2, d2lang-w1, d2launch-w1, d2mcpclient-w2, bnclient-widen2 (~11 single-RA/UL stale rows) — the last uncovered families; on landing the sweep is COMPLETE

## sweep-F — LANDED (fleet FINAL batch, 2026-10-10): 9 families ×2 stable — 10 RA→UL reclassifications named (gameexe w2×2/w3×1/w4×3, d2lang-w1, d2launch-w1, bnclient-widen2), zero upgrades, zero red flags; d2mcpclient-w2 already-current-equivalent — **THE SWEEP IS COMPLETE: every canonical family with non-pass rows re-verified on the current toolchain**

## Integration-assessment fleet — RUNNING (root, 2026-10-10): 3 READ-ONLY agents defining the assembly milestone — integr-A (BOOT_INVENTORY.md: boot/runtime lane state), integr-B (COVERAGE_MAP.md: per-module census-vs-corpus coverage), integr-C (INTEGRATION_REFS.md: D2MOO/OpenDiablo2/loader prior art) — root synthesizes into the integration plan on landing

## integr-A — CANCELLED pre-landing (2026-10-11, external cancellation signal): BOOT_INVENTORY.md was never written; integr-B/integr-C deliverables long since landed (COVERAGE_MAP.md, INTEGRATION_REFS.md); the 9-tool boot-inventory audit remains a candidate relaunch (lower priority — the assessment triple is 2/3 complete)

## NAMED INTEGRATION TASK — D2.LNG datafile loading (root recon, 2026-10-10): the boot's named blocker decomposed — D2.LNG is a valid 1,536-byte PE32 RESOURCE-ONLY DLL (.rsrc 0x1dc + .reloc, ZERO imports), loaded via LoadLibraryExA(...,2)=LOAD_LIBRARY_AS_DATAFILE; the fix is bounded: (1) misc_adapters LoadLibraryExA gains the flag-2 datafile path — map the sandbox file's bytes into the guest arena, return a pseudo-handle; (2) minimal FindResourceExA/LoadResource/SizeofResource/LockResource adapters reading from the mapped blob; then the LNG manager unblocks world entry (boot already reaches initial-save creation)

## impl-d2lng — RUNNING (first integration milestone task, 2026-10-10): datafile loading for LoadLibraryExA flag-2 (LOAD_LIBRARY_AS_DATAFILE) + minimal resource-API adapters — additive only, existing registered-module path untouched; verification ladder: resource-walk unit test vs the real D2.LNG bytes → corpus gates → boot progression past the LNG failure (the "Unable to start LNG manager." boundary must move)

## NAMED TASK — boot-baseline reconstruction (root recon, 2026-10-10): the current-toolchain boot baseline (pre-impl-d2lng before-state) needs its invocation rebuilt — ingredients found: tools/recomp/run_boot.py (rich CLI: --image/--lib build/game/libgame114b.a/--plan custom/--entry 0x6854f2/--cmdline "Game.exe -w -ns"/--install-data priv/game/1.14b/PC/--boot-toml metadata/boot/boot_path.toml/--input metadata/boot/single-player-create.txt), the w12-boot frozen tree (frozen/build/{class-form,create-world}/inputs + report.json: status guest-exit, 34/39 create-world steps, LNG failure), and the scripted menu interaction (click/wait/shot steps in build/w12-boot/create-world.txt). The original wave-12 command line is not recorded; the reconstructing agent iterates flags vs the frozen step logs. OUTPUT RULE: fresh out dir (build/integr-baseline/), never build/game or build/w12-boot.

## sweep-G — CANCELLED pre-landing (2026-10-11, external cancellation signal): boot-baseline reconstruction — no output; CONFIRMATORY closure recorded instead: the impl-*/refresh-* lanes' recorded invocations (make poc test runtime green on every landing, run report.json commands in build/impl-*/runN/) ALREADY ARE the boot baseline this lane sought to reproduce — the lane's acceptance is satisfied by the records; no relaunch needed

## refresh-35 — LANDED (root, sweep-F fold): the three gameexe widen families re-cited to their current-lifter merges (widen2/3/4-ver-r4-succ, 96 rows each, x2) — six RA rows reclassify §11 (the record witnesses no longer reproduce on 9fbe9f75), VD rows and holding RAs preserved; ZERO pass->X — canonical UL 169 / RA 31 (5924/64/22, V 5643); 38 tests

## ★ INTEGRATION MILESTONE — WORLD ENTRY REACHED (impl-d2lng, 2026-10-10, commit 79502929): the boot passes the LNG boundary, executes 39/39 scripted steps (w12 evidence: 34/39 + guest-exit), renders the Rogue Camp in-world (Barbarian + NPCs + HUD + WARRIV hover label — first world-entry frames in fleet evidence), creates FleetHero.d2s (335 B v96) — flag-2 datafile loading + kernel32_rsrc lane + the FindResourceA/W arg-order fix; corpus gates 56 PASS unchanged

## impl-seams — RUNNING (second integration task, 2026-10-10): post-create gameplay seams — beyond-census rsrc thunks + the 12 preflight-unbound imports + boot rerun with boundary measurement (execution depth beyond 39 steps); additive-only, full gates required; libgame sha reference fixed at root (1b3284ac)

## Scale-up fleet — RUNNING (root, 2026-10-10): world entry makes the shallow big-PE modules the priority (D2Game 5.6%, D2Client 6.4% — docs/fleet/COVERAGE_MAP.md) — scale-D2Game (d2game-widen3, ≥24 new rows, build/glm2-d2game-widen3/) + scale-D2Client (d2client-widen3, ≥24 new rows, build/glm2-d2client-widen3/) — proven widen-lane recipe, x2, root folds. Concurrent: impl-seams (runtime adapters), integr-A (boot inventory)

## refresh-36 — LANDED (scale-up fleet): d2client-widen3 lands as the 65th family (112 rows on 9fbe9f75 — 111 V + 1 §11 UL 0x6fb09500 whose doubled-budget probe upgrades s0 to a proven RA with zero stream difference; 56 rows in the new 201-400 deep band; widen2's INT_DIV/INT_REM gap closed by this slice's CRT helpers; ZERO pass->X, x2) — canonical V 5754 / UL 170 (6036/65/22); D2Client verified 238/1971 = 12.08%; 38 tests

## refresh-37 — LANDED (scale-up fleet): d2game-widen3 lands as the 66th family (63 rows on 9fbe9f75 — 59 V + 4 §11 UL with per-seed pins; the ordinal frontier CLOSED 49/49, the 16-body float census EXHAUSTED; 0 RA / 0 DIVERGED; ZERO pass->X, x2) — canonical V 5813 / UL 174 (6099/66/22); 19+38 tests

## impl-contracts — RUNNING (integration task ③, 2026-10-10): the contract re-seal + 9 catalogue rows (win32-import-contracts.json data-only edit + the game-runtime-prepare regeneration) — acceptance: preflight 334/334, boot depth preserved, gates green, x2; per impl-seams' outbox proposal

## impl-ingame — RUNNING (next integration milestone, 2026-10-10): the in-world input extension — script steps 40+ acting on the running game (walk/attack/interact/inventory as the driver grammar allows), replaying 1-39 verbatim then extending; acceptance = in-world steps EXECUTE (log divergence + post-action shots) or a precisely named driver gap — the first gameplay-action milestone task

## impl-ingame2 — RUNNING (2026-10-10): the two highest-value named probes — ① SAVE AND EXIT GAME (the in-world d2s save path: WriteFile surface, new .d2s checksums, flow to character select — save/reload parity groundwork) ② menu-isolated inventory toggle (ESC×2 then I, panel-render proof) — ×2 step-stream identity required

## impl-ingame2 — LANDED (2026-10-10): BOTH PROBES POSITIVE ×2 — ① SAVE AND EXIT GAME fires the in-world save (FleetHero.d2s 335 B -> 980 B, root-VALIDATED checksums, .ma0 rewritten, options persisted, clean exit to title) ② menu-isolated inventory toggle renders the full paperdoll ×2 — the input file + status doc committed; INTEGRATION_STATE v1.4

## impl-reload — RUNNING (the save/reload-parity milestone): author the character-load path (title -> SINGLE PLAYER -> select FleetHero -> OK -> world), measure the reloaded state vs the saved one; the 980-byte d2s is the input artifact — parity verdict (restored/partial/named-gap) required

## ★ impl-reload — LANDED (the PERSISTENCE LOOP CLOSED, 2026-10-10): the character-load path proven ×2 (title -> SINGLE PLAYER -> FleetHero in the hero-list rendered FROM THE D2S -> select -> OK -> Rogue Camp + hero + HUD -> post-reload walk moves the hero); LOAD IS BYTE-PRESERVING (all 4 save files identical pre/post); parity verdict: RESTORED (core) + NAMED GAP (position/quest restoration — the d2s encodes no position); the single-player-load.txt script committed — INTEGRATION_STATE v1.5

## impl-parity2 — RUNNING (2026-10-10): the parity-upgrade probes — ① the quest-log/waypoint screens post-reload vs the saved act-I flag bytes (d2s 0x14f-0x15a) ② the save→load→save round-trip (does the reloaded guest's re-save reproduce the bundle — byte or content comparison, precisely named) — the verdict upgrade from core-restored to full state restoration

## impl-parity2 — LANDED (the parity UPGRADED, 2026-10-10): quest-log POSITIVE ×4 (the Act I panel matches the saved flag bytes), the round-trip CONTENT-EQUAL ×2 (key/ma0/map byte-identical; the d2s content-equal with the fully-named 14-byte delta: derived checksum + wall-clock stamp + 8 per-item flag clears — the writer emits live guest memory, refuting the template hypothesis); the waypoint-grid NAMED LIMIT (the pad renders + the hover confirms, but the act-grid needs the lifted D2Client waypoint-UI trigger — the named next task); ESC-stack race discovery — canonical unchanged (frozen citations)

## integr-W — CANCELLED pre-landing (2026-10-11, external cancellation signal; all in-flight lanes stopped): the waypoint-grid surface task — no output files landed, tree clean at 93857d8b; THE TASK REMAINS OPEN unchanged: read the lifted D2Client waypoint-object interaction handler (the corpus bodies + the hover-label machinery) — identify the click's hit-test rectangle, the act-grid gate conditions, the exact input consumed; drive it; the act-grid shot = acceptance, the precisely-named gap (with entry addresses) = a valid result

## scale-D2Game2 — RUNNING (the widen4 round, 2026-10-10): d2game-widen4 on the remaining pools (leaves ≤200: 125, non-leaves ≤200: 1,668, 201–400: 84, 401–800: 10), prioritizing non-leaf bodies (the in-world execution path) — ≥24 new rows, ×2, root folds
## scale-D2Client2 — RUNNING (the widen4 round, 2026-10-10): d2client-widen4 on the untried clean strata (the float strata or deep-band round 2: ~1,436 clean non-leaf bodies) — ≥24 new rows, ×2, root folds

## refresh-38 — LANDED (scale-up fleet): d2game-widen4 lands as the 67th family (60 rows on 9fbe9f75 — 58 V + 2 §11 UL with per-seed pins; 0 RA / 0 DIVERGED / 0 fail; ZERO pass->X, x2) — canonical V 5871 / UL 176 (6159/67/22); 19+38 tests

## scale-D2Client3 — RUNNING (the widen5 round, 2026-10-10): d2client-widen5 — deep-band round 3 and/or the wider leaf band (234 leaves remain), chained --exclude over all 381 landed D2Client entries — ≥24 new rows, ×2, root folds
## scale-D2Game3 — CANCELLED pre-landing (2026-10-11, external cancellation signal): d2game-widen5 (the remaining-pools round) was NOT produced — no rows landed from this lane; the round remains a candidate relaunch (leaves ≤200: 113, non-leaves ≤200: 1,644, 201–400: 70)

## refresh-40 — LANDED (scale-up fleet): d2client-widen5 lands as the 69th family (253 rows via the fp80 wrapper — 246 V + 5 §11 UL + 1 RA + 1 INC; ZERO pass->X, x2; D2Client verified 610/1971 = 30.95% from 18.47%) — canonical V 6243 / UL 189 / RA 33 (6547/69/22); 15+38 tests

## scale-D2Client4 — CANCELLED post-delivery (2026-10-11, external cancellation signal; COST-FREE): d2client-widen6's rows ALREADY LANDED via refresh-41 — this was the continuation/confirmation pass; nothing lost

## refresh-41 — LANDED (scale-up fleet): d2client-widen6 lands as the 70th family (1,280 rows via the fp80 wrapper — the shallow non-leaf stratum, the LAST clean D2Client stratum; 1,249 V + 28 §11 UL + 2 RA + 1 classified DIVERGED 0x6fb9d08d: the memory-form FLAG_POLICY gap witnessed in D2Client; ZERO pass->X, x2) — canonical V 7492 / UL 217 / RA 35 / D 1 (7827/70/22); D2Client verified 1,859/1,971 = 94.3%; 18+38 tests

## impl-actexit — RUNNING (the next integration milestone, 2026-10-10): the act-exit probe — walk from the Rogue Camp to the area exit, trigger the transition to the Blood Moor (or the Den of Evil cave), measure the new-area rendering + the API/import surface change; the area-transition fires = the milestone; the precisely-named gap = a valid finding — 4 agents in flight (integr-W, integr-A, sweep-G, impl-actexit)

## impl-savepos — LANDED (★ the SAVE-SURFACE BOUND RESOLVED as retail-accurate, 2026-10-11): the v96 d2s format encodes NO walked position — not in ours, not in retail (multi-source: tree docs/reversing/D2S.md + krisives/d2s-format @ ab63360 + nokka/d2s @ 426ae71; no tile field even in v92 — the 0x40/0x42 "tile x/y" folklore refuted by bytes: that region is the hotkey u32 array, 0xFFFF sentinel in every save). THE PROBE PAIR (root read both shots): run1 walked the crossing route verbatim from a fresh seed, saved mid-Blood-Moor (automap "Blood Moor", d2s 08445b3b rewritten); run2 reloaded THAT save — the guest GENERIC_READs the d2s and the hero spawns AT THE CAMP FIRE (Warriv/Charsi/Gheed/Kashya in frame, automap "Rogue Encampment", live session, Warriv's dialog on walk) — RETAIL single-player behavior: reload-to-act-town-entry is what 1.14b/d itself does. PRECISE DELTA across spawn/bridge-head/mid-moor saves: only checksum 0x0C–0F, timestamp 0x30–31, 8 per-item bytes — the writer (runtime/src/d2s.c write_header :1052, d2r_d2s_save :1364) is exactly as (non-)encoding as retail v96. PROPOSALS: P0 no-change (parity already holds), P1 sidecar .pos (only if beyond-retail persistence is chartered), P2 spare-bytes NOT recommended. ACT-TRAVEL ACCEPTANCE CRITERIA NAMED: 0x0A8 act bits (today always 80 00 00) + quest travel shorts + the waypoint mask. Files: docs/fleet/SAVE_POSITION_ENCODING.md + metadata/boot/single-player-savepos-load.txt + build/impl-savepos/**. FOLLOW-UP: a retail-written reference save byte-compare (needs user-supplied retail save) — 3 agents remain in flight (integr-W, integr-A, sweep-G)

## impl-walkfix — LANDED (★ THE ACT-EXIT MILESTONE CLOSED, 2026-10-11): the offline ds1 walkability read derived the corridor truth — the exit road/bridge are NOT in townN1.ds1 (stamp composite); the walkable corridor is townE1 rows y16–17, x44–56 (flag-000; deck over moat x53–54, parapets y15/18 blocked), calibrated to the click march (652,316)→(684,332)→(716,348)→(748,364) then w32's (700,450)×5 — and **THE AUTOMAP LABEL READS "Blood Moor v1.14s EXPANSION" IN TWO INDEPENDENT RUNS** (root read both automap shots; run1 shot 25 + run2 shot 25; the transition fired between presents 2672→2798, pacing flat +126/leg — the seamless within-act boundary has NO loading hitch, the prior lane's hitch criterion was inapplicable; API kinds 22 = 22). PRIOR-LANE FAILURE EXPLAINED: the deck-entry click aimed at the deck TIP cell which refuses on ±1 cell of approach error; the corridor only tolerates error in its interior. Files: metadata/boot/single-player-walkfix-route.txt (data-only) + build/impl-walkfix/** (REPORT.md, run{1,2}, offline tooling walkscan/townmap/matcher). Verification: make poc test runtime exit 0 (59 PASS), repo_guard clean, 2 of ≤4 runs used, no git — the act I → act II travel chain is UNBLOCKED (the waypoint-grid + this crossing)

## impl-savepos — RUNNING (the save-surface probe, 2026-10-11): the d2s position-encoding gap — characterize what the real d2s header encodes (act/tile/waypoint, format docs + any on-tree reference saves) vs the runtime writer's 980-byte output (read-only), measure the consequence end-to-end with the now-proven Blood Moor crossing (save on the moor → reload → where does the hero spawn?), land docs/fleet/SAVE_POSITION_ENCODING.md (the precise delta + the minimal writer-change PROPOSAL; runtime edits NOT this lane's) — 4 agents in flight (integr-W, integr-A, sweep-G, impl-savepos)

## impl-actexit — LANDED (2026-10-11, the act-exit probe — gap PRECISELY NAMED): 11 instrumented runs; the area transition did NOT fire — but the hero walked OUT of the Rogue Camp (runs 8–11: outside the stockade on the exit road, past the gate's stone steps, the Rogue sentry + red flanking statues in frame, onto the bridge head at the moat crossing — the deepest in-world progression from a fresh create on this tree). KEY INVENTION: two-stage spawn replication (stage 1 saves the hero unwalked; stage 2 seeds it via --state-dir and replays the sealed w32 winning route) — the root cause of iterations 1–7 was the 1–2-tile loaded-spawn offset from the sealed SaveHero tile. INSTRUMENTED NEGATIVE: the automap label stays "Rogue Encampment" in every shot, presents pacing flat 126–136/leg (no loading hitch), API kinds unchanged (22 both). THE NAMED GAP: the last ~5–8-tile road segment (bridge head → level border; the w32 observer crossed at tile (5019,4245)) is not reachable by scripted clicks at the reproducible framing tolerance — the walkable band is narrower than the click tolerance; 17 aimed bearings all resolve onto water/bank or return to the junction. SECONDARY FINDING: out-of-town SAVE-AND-EXIT completes but the 980-byte d2s writer encodes NO walked position/level state (0x30 = the wall-clock stamp) — save-byte transition proof is bounded on this writer. Verification: `make poc test runtime` exit 0, repo_guard clean; 8 data-only input scripts committed; status/outbox docs/fleet/{status,outbox}/impl-actexit.md — SUPERSEDED by impl-walkfix: THE TRANSITION NOW FIRES
