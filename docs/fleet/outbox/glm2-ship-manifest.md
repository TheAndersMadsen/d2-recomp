# outbox — glm2-ship-manifest (wave 44 closeout)

FILES:
- docs/fleet/WAVE44_MANIFEST.md (new, owned: consolidated wave-44 record)
- docs/fleet/status/glm2-ship-manifest.md (new, owned)
- docs/fleet/outbox/glm2-ship-manifest.md (this file)

TO: root; w35-owner-refresh's successor (block A); w42-build-integration
(block B). Both blocks are adopt-as-is drafts for files their owners own.

## Block A — OWNER_INDEX refresh: wave-44 manifest additions

For the next owner-refresh lane. Policy decisions (each avoids a
`duplicate_path` or `stale_successor` conflict, validated with the tool —
see VERIFY):

- Wave-44 lanes were native subagents: the roster carries no delegated-task
  ids. `task` is the verbatim roster anchor string; substitute root's ids if
  any were recorded, never invent one.
- Contested edit-rights paths are assigned to the current/last holder:
  `docs/reversing/DIFFTEST_SCALE.md` + `tools/recomp/difftest/scale.py` +
  `tools/ghidra/export_pcode.py` → glm2-difftest-recover;
  `tools/recomp/difftest/compare.py` → glm2-compare-fixes;
  `tools/recomp/pcodelift.py` → glm2-fist-recognizer (float-lift's landed
  edit noted); `tools/import_census.py` +
  `tests/glm_wave2/test_import_census.py` → glm2-census-registrar.
- Terminal-at-close lanes with an explicit named successor leave the owners
  list and become `superseded` history records (apple-shell, difftest-scale,
  gameexe-float-corpus, gameexe-widen, celview-spotcheck); their per-lane
  test/doc/status paths go unindexed (absence is not abandonment, per the
  contract).
- `w28-identity-repair` has NO history record: its verbatim delegated-task
  id is not in any wave-44 tree roster, and the contract requires verbatim
  provenance. The succession sentence is preserved in apple-phase2's notes;
  the adopter should add the record only after transcribing the real id.
- Rostered-not-started lanes with no owned paths (`glm2-authenticode-stubs`,
  `glm2-revert-lst-probing`, `glm2-dt1-pixel-tier`, blocked
  `glm2-cine-staging`) are NOT indexed — they claim no paths yet.
  `glm2-real-tier2`, `glm2-rsrc-localalloc`, `glm2-gameexe-widen2` and
  `glm2-dcc-remainder` are indexed on their roster `Owned:` lines (presence
  is informational).
- Cross-wave overlap resolved in the block: `metadata/win32-import-
  contracts.json` stays with active owner `w34-audio-contracts`;
  `glm2-contracts-graduate` does NOT claim it (no roster succession names
  that owner) — its graduation edit is recorded in the entry notes instead.
  Merging this block with the current embedded roster then validates
  conflict-free (see VERIFY).

```json
{
  "schema": "fleet-owner-index/1",
  "note": "Wave-44 additions proposed by glm2-ship-manifest (2026-10-08) from docs/FLEET_WAVE44.md + lane outbox FILES lists. Merge with the embedded wave-34/35 roster; terminal predecessors moved to 'superseded' are documented in WAVE44_MANIFEST.md.",
  "owners": [
    {"agent": "glm2-apple-phase2", "wave": 44, "role": "Apple platform shell (phase 2; Linux-verifiable only, device gate closed)", "owned": ["platform/apple/**", "docs/platform/apple.md", "tests/glm_wave2/apple_phase2_test.py", "docs/fleet/status/glm2-apple-phase2.md", "docs/fleet/outbox/glm2-apple-phase2.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "supersedes": ["glm2-apple-shell"], "source": "docs/FLEET_WAVE44.md", "notes": "Predecessor glm2-apple-shell (terminal) had superseded w28-identity-repair for the Apple-CMake lane; w28's verbatim task id is not in wave-44 rosters, so no history record is proposed for it."},
    {"agent": "glm2-difftest-recover", "wave": 44, "role": "static-recomp differential track (edit rights: scale.py, export_pcode.py, DIFFTEST_SCALE.md)", "owned": ["tests/glm_wave2/difftest_recover_test.py", "docs/reversing/DIFFTEST_SCALE.md", "tools/recomp/difftest/scale.py", "tools/ghidra/export_pcode.py", "docs/fleet/status/glm2-difftest-recover.md", "docs/fleet/outbox/glm2-difftest-recover.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "supersedes": ["glm2-difftest-scale"], "source": "docs/FLEET_WAVE44.md", "notes": "scale.py select/prepare edits also landed by gameexe-corpus/--census, gameexe-float-corpus/--float-count, gameexe-widen/--nonleaf (all terminal); export_pcode.py --census landed by gameexe-corpus."},
    {"agent": "glm2-audio-evidence", "wave": 44, "role": "audio production-path evidence (test-only)", "owned": ["tests/glm_wave2/audio_production_test.c", "docs/fleet/AUDIO_PRODUCTION_EVIDENCE.md", "docs/fleet/status/glm2-audio-evidence.md", "docs/fleet/outbox/glm2-audio-evidence.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-import-census", "wave": 44, "role": "1.14d import census (doc/report ownership)", "owned": ["docs/fleet/IMPORT_CENSUS.md", "docs/fleet/status/glm2-import-census.md", "docs/fleet/outbox/glm2-import-census.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "notes": "tools/import_census.py + tests/glm_wave2/test_import_census.py passed to successor lane glm2-census-registrar (landed registrar model)."},
    {"agent": "glm2-asset-census", "wave": 44, "role": "real-payload decoder census", "owned": ["tests/glm_wave2/asset_census_harness.c", "tools/asset_census.py", "docs/fleet/ASSET_CENSUS.md", "docs/fleet/status/glm2-asset-census.md", "docs/fleet/outbox/glm2-asset-census.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-asset-sweep-full", "wave": 44, "role": "big-MPQ decode sweep", "owned": ["tools/asset_sweep_full.py", "docs/fleet/ASSET_SWEEP_FULL.md", "docs/fleet/status/glm2-asset-sweep-full.md", "docs/fleet/outbox/glm2-asset-sweep-full.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-boot-mining", "wave": 44, "role": "frozen boot-report mining (never boots)", "owned": ["tools/mine_boot_reports.py", "tests/glm_wave2/test_mine_boot_reports.py", "docs/fleet/ADAPTER_DEBT.md", "docs/fleet/status/glm2-boot-mining.md", "docs/fleet/outbox/glm2-boot-mining.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-touch-cursor", "wave": 44, "role": "touch->cursor mapping module (new, unwired)", "owned": ["runtime/include/d2r/touch_cursor.h", "runtime/src/touch_cursor.c", "runtime/src/touch_cursor_test.c", "docs/fleet/TOUCH_CURSOR.md", "docs/fleet/status/glm2-touch-cursor.md", "docs/fleet/outbox/glm2-touch-cursor.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "notes": "Superseded the never-launched bench item glm2-apple-ios-input before it claimed any path."},
    {"agent": "glm2-ordinal-bindings", "wave": 44, "role": "ordinal-keyed import bindings (new files; live wiring = proposals)", "owned": ["runtime/src/ordinal_bindings.c", "runtime/include/d2r/ordinal_bindings.h", "tests/glm_wave2/ordinal_bindings_test.c", "docs/fleet/ORDINAL_BINDINGS.md", "docs/fleet/status/glm2-ordinal-bindings.md", "docs/fleet/outbox/glm2-ordinal-bindings.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-sidecar-load", "wave": 44, "role": "sidecar loading evidence + design", "owned": ["docs/fleet/SIDECAR_LOADING.md", "tests/glm_wave2/sidecar_loading_test.py", "docs/fleet/status/glm2-sidecar-load.md", "docs/fleet/outbox/glm2-sidecar-load.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-fls-family", "wave": 44, "role": "Fls* import surface characterization", "owned": ["tests/glm_wave2/fls_family_test.py", "docs/fleet/FLS_FAMILY.md", "docs/fleet/status/glm2-fls-family.md", "docs/fleet/outbox/glm2-fls-family.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-audio-sdl-bridge", "wave": 44, "role": "SDL3 callback composition (test-only)", "owned": ["tests/glm_wave2/audio_sdl_bridge_test.c", "docs/fleet/AUDIO_SDL_BRIDGE.md", "docs/fleet/status/glm2-audio-sdl-bridge.md", "docs/fleet/outbox/glm2-audio-sdl-bridge.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-audio-session-compose", "wave": 44, "role": "COM/DSOUND session + SDL drain composition (test-only)", "owned": ["tests/glm_wave2/audio_session_compose_test.c", "docs/fleet/AUDIO_SESSION_COMPOSE.md", "docs/fleet/status/glm2-audio-session-compose.md", "docs/fleet/outbox/glm2-audio-session-compose.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-sidecar-abi", "wave": 44, "role": "sidecar export-table manifests", "owned": ["docs/fleet/SIDECAR_ABI.md", "tests/glm_wave2/sidecar_abi_test.py", "docs/fleet/status/glm2-sidecar-abi.md", "docs/fleet/outbox/glm2-sidecar-abi.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-ijl11-abi", "wave": 44, "role": "ijl11 ordinal ABI verification", "owned": ["docs/fleet/IJL11_ABI.md", "tests/glm_wave2/ijl11_abi_test.py", "docs/fleet/status/glm2-ijl11-abi.md", "docs/fleet/outbox/glm2-ijl11-abi.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-ijl11-register", "wave": 44, "role": "ijl11 ordinal registrar (honest bodies; wiring = proposals)", "owned": ["runtime/src/ijl11_ordinals.c", "runtime/include/d2r/ijl11_ordinals.h", "tests/glm_wave2/ijl11_ordinals_test.c", "docs/fleet/status/glm2-ijl11-register.md", "docs/fleet/outbox/glm2-ijl11-register.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-rsrc-localalloc", "wave": 44, "role": ".rsrc walker + LocalAlloc/LocalFree (in flight, report pending)", "owned": ["runtime/src/kernel32_rsrc_adapters.c", "runtime/include/d2r/kernel32_rsrc_adapters.h", "tests/glm_wave2/kernel32_rsrc_adapters_test.c", "docs/fleet/RSRC_WALKER.md", "docs/fleet/status/glm2-rsrc-localalloc.md", "docs/fleet/outbox/glm2-rsrc-localalloc.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "notes": "Roster Owned line indexed at launch; no file present yet (presence is informational, never liveness). winshim.c alias additions = proposals."},
    {"agent": "glm2-text-stack", "wave": 44, "role": "string-TBL reader module", "owned": ["runtime/src/tbl.c", "runtime/include/d2r/tbl.h", "runtime/src/tbl_test.c", "docs/fleet/TEXT_STACK.md", "docs/fleet/status/glm2-text-stack.md", "docs/fleet/outbox/glm2-text-stack.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-dispatch-budget", "wave": 44, "role": "dispatch-cost budget view (evidence only)", "owned": ["docs/fleet/DISPATCH_BUDGET.md", "docs/fleet/status/glm2-dispatch-budget.md", "docs/fleet/outbox/glm2-dispatch-budget.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-bink-smack-register", "wave": 44, "role": "binkw32/smackw32 name-keyed registrar (opt-in; wiring = proposals)", "owned": ["runtime/src/bink_smack_register.c", "runtime/include/d2r/bink_smack_register.h", "tests/glm_wave2/bink_smack_register_test.c", "docs/fleet/BINK_SMACK_REGISTER.md", "docs/fleet/status/glm2-bink-smack-register.md", "docs/fleet/outbox/glm2-bink-smack-register.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-font-raster", "wave": 44, "role": "text blitting composition (landed)", "owned": ["runtime/src/font_raster.c", "runtime/include/d2r/font_raster.h", "runtime/src/font_raster_test.c", "docs/fleet/status/glm2-font-raster.md", "docs/fleet/outbox/glm2-font-raster.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "notes": "Landed 926d16f (1305 checks, both compilers). dc6/tbl/raster sources read-only."},
    {"agent": "glm2-d2s-real-verify", "wave": 44, "role": "real sealed-save fidelity evidence", "owned": ["tests/glm_wave2/d2s_real_verify_test.py", "docs/fleet/D2S_REAL_VERIFY.md", "docs/fleet/status/glm2-d2s-real-verify.md", "docs/fleet/outbox/glm2-d2s-real-verify.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-fist-recognizer", "wave": 44, "role": "fp80 FIST shape recognizer (landed)", "owned": ["tools/recomp/pcodelift.py", "tests/glm_wave2/fist_recognizer_test.py", "docs/fleet/status/glm2-fist-recognizer.md", "docs/fleet/outbox/glm2-fist-recognizer.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "supersedes": ["glm2-gameexe-float-corpus"], "source": "docs/FLEET_WAVE44.md", "notes": "pcodelift.py edit right inherited from the float track; glm2-float-lift's landed fp80-standalone changes preserved byte-identical. Corpus 119/128 verified (dc22319); lane terminal at close."},
    {"agent": "glm2-real-tier2", "wave": 44, "role": "COF/ANIMDATA/WAV real-asset verification (rostered, not started)", "owned": ["tools/real_tier2.py", "tests/glm_wave2/real_tier2_test.py", "docs/fleet/REAL_TIER2.md", "docs/fleet/status/glm2-real-tier2.md", "docs/fleet/outbox/glm2-real-tier2.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "notes": "No file present yet (roster Owned line indexed; presence is informational)."},
    {"agent": "glm2-census-registrar", "wave": 44, "role": "registrar-aware import-census discovery", "owned": ["tools/import_census.py", "tests/glm_wave2/test_import_census.py", "docs/fleet/status/glm2-census-registrar.md", "docs/fleet/outbox/glm2-census-registrar.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md", "notes": "Holds the import_census.py edit right passed on from glm2-import-census."},
    {"agent": "glm2-adapter-w-twins", "wave": 44, "role": "KERNEL32 W-twins + file mapping adapters", "owned": ["runtime/src/kernel32_w_adapters.c", "runtime/include/d2r/kernel32_w_adapters.h", "tests/glm_wave2/kernel32_w_adapters_test.c", "docs/fleet/W_ADAPTERS.md", "docs/fleet/status/glm2-adapter-w-twins.md", "docs/fleet/outbox/glm2-adapter-w-twins.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-advapi-registry", "wave": 44, "role": "ADVAPI32 registry tier-2 surface", "owned": ["runtime/src/advapi_adapters.c", "runtime/include/d2r/advapi_adapters.h", "tests/glm_wave2/advapi_adapters_test.c", "docs/fleet/ADVAPI_ADAPTERS.md", "docs/fleet/status/glm2-advapi-registry.md", "docs/fleet/outbox/glm2-advapi-registry.md"], "task": "tranche-3 promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-compare-fixes", "wave": 44, "role": "difftest comparator fixes", "owned": ["tools/recomp/difftest/compare.py", "tests/glm_wave2/compare_fixes_test.py", "docs/fleet/status/glm2-compare-fixes.md", "docs/fleet/outbox/glm2-compare-fixes.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-contracts-graduate", "wave": 44, "role": "import-contract catalogue graduation (one-off edit under the active catalogue owner)", "owned": ["tests/glm_wave1/abi_contract_test.py", "docs/fleet/status/glm2-contracts-graduate.md", "docs/fleet/outbox/glm2-contracts-graduate.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md", "notes": "Graduated the 3 ijl11 rows in metadata/win32-import-contracts.json, which stays owned by w34-audio-contracts (no roster sentence names a succession; claiming it would be a duplicate_path conflict). Catalogue: 334 rows, 319 verified / 15 partial / 0 unverified."},
    {"agent": "glm2-dcc-dirs16", "wave": 44, "role": "dirs=16 stratified DCC pixel tier", "owned": ["tests/glm_wave2/dcc_dirs16_test.py", "docs/fleet/DCC_DIRS16.md", "docs/fleet/status/glm2-dcc-dirs16.md", "docs/fleet/outbox/glm2-dcc-dirs16.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-dcc-full-sweep", "wave": 44, "role": "exhaustive DCC pixel sweep (tracked suite)", "owned": ["docs/fleet/DCC_FULL_SWEEP.md", "docs/fleet/status/glm2-dcc-full-sweep.md", "docs/fleet/outbox/glm2-dcc-full-sweep.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md", "notes": "Sweep driver lives under gitignored build/glm2-dcc-sweep/; tracked suite reuses the celview machinery unchanged."},
    {"agent": "glm2-dcc-pixel-tier", "wave": 44, "role": "DCC pixel spot-check tier", "owned": ["tests/glm_wave2/dcc_spotcheck_test.py", "docs/fleet/DCC_SPOTCHECK.md", "docs/fleet/status/glm2-dcc-pixel-tier.md", "docs/fleet/outbox/glm2-dcc-pixel-tier.md"], "task": "tranche-3 promotion, docs/FLEET_WAVE44.md (2026-10-08)", "supersedes": ["glm2-celview-spotcheck"], "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-float-lift", "wave": 44, "role": "lifter float-surface bridge", "owned": ["tests/glm_wave2/float_lift_test.py", "docs/reversing/DIFFTEST_FLOAT.md", "docs/fleet/status/glm2-float-lift.md", "docs/fleet/outbox/glm2-float-lift.md"], "task": "tranche-3 promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md", "notes": "pcodelift.py edit right passed to glm2-fist-recognizer (landed fp80-standalone changes preserved)."},
    {"agent": "glm2-font-tbl", "wave": 44, "role": "font-TBL decoder module", "owned": ["runtime/src/font_tbl.c", "runtime/include/d2r/font_tbl.h", "runtime/src/font_tbl_test.c", "docs/fleet/FONT_TBL.md", "docs/fleet/status/glm2-font-tbl.md", "docs/fleet/outbox/glm2-font-tbl.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-gallery-expansion", "wave": 44, "role": "gallery stage check (honest no-stage; gallery untouched)", "owned": ["docs/fleet/status/glm2-gallery-expansion.md", "docs/fleet/outbox/glm2-gallery-expansion.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md", "notes": "Gallery tool/tests owned by w34-gallery-bloodmoor stay untouched; 'record stage' kind proposed to that owner."},
    {"agent": "glm2-gameexe-corpus", "wave": 44, "role": "Game.exe differential corpus (4th module)", "owned": ["tests/glm_wave2/gameexe_corpus_test.py", "docs/reversing/GAMEEXE_CORPUS.md", "docs/fleet/status/glm2-gameexe-corpus.md", "docs/fleet/outbox/glm2-gameexe-corpus.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md", "notes": "export_pcode.py/scale.py edit rights consolidated under glm2-difftest-recover."},
    {"agent": "glm2-getprocaddress-fidelity", "wave": 44, "role": "module-resolution probe fidelity", "owned": ["tests/glm_wave2/getprocaddress_fidelity_test.c", "docs/fleet/GETPROCADDRESS_FIDELITY.md", "docs/fleet/status/glm2-getprocaddress-fidelity.md", "docs/fleet/outbox/glm2-getprocaddress-fidelity.md"], "task": "tranche-3 promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-mixer-perf-bench", "wave": 44, "role": "audio hot-path perf baselines", "owned": ["tests/glm_wave2/mixer_perf_bench.c", "docs/fleet/PERF_BASELINES.md", "docs/fleet/status/glm2-mixer-perf-bench.md", "docs/fleet/outbox/glm2-mixer-perf-bench.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-pl2-ds1-variants", "wave": 44, "role": "PL2/DS1 decoder variant fixes", "owned": ["runtime/src/d2pal.c", "runtime/src/ds1.c", "runtime/src/d2pal_test.c", "runtime/src/ds1_test.c", "docs/fleet/PAL_DS1_VARIANTS.md", "docs/fleet/status/glm2-pl2-ds1-variants.md", "docs/fleet/outbox/glm2-pl2-ds1-variants.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-process-family-min", "wave": 44, "role": "KERNEL32 process family (honest minimal semantics; new module)", "owned": ["runtime/include/d2r/kernel32_process_min.h", "runtime/src/kernel32_process_min.c", "tests/glm_wave2/kernel32_process_min_test.c", "docs/fleet/PROCESS_MIN.md", "docs/fleet/status/glm2-process-family-min.md", "docs/fleet/outbox/glm2-process-family-min.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-save-variant-matrix", "wave": 44, "role": "d2s parser variant matrix", "owned": ["tests/glm_wave2/save_variant_matrix_test.c", "docs/fleet/SAVE_VARIANTS.md", "docs/fleet/status/glm2-save-variant-matrix.md", "docs/fleet/outbox/glm2-save-variant-matrix.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"},
    {"agent": "glm2-tls-fidelity", "wave": 44, "role": "TLS fidelity characterization + fix proposal (landed via root)", "owned": ["tests/glm_wave2/tls_fidelity_test.c", "docs/fleet/TLS_FIDELITY.md", "docs/fleet/status/glm2-tls-fidelity.md", "docs/fleet/outbox/glm2-tls-fidelity.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md", "notes": "winshim.c read-only here (w35-thread-membership owner); fix landed at 7524ef4 by root."},
    {"agent": "glm2-dt1-v41", "wave": 44, "role": "classic v4.1 DT1 decoder support", "owned": ["runtime/src/dt1.c", "runtime/src/dt1_test.c", "docs/fleet/DT1_V41.md", "docs/fleet/status/glm2-dt1-v41.md", "docs/fleet/outbox/glm2-dt1-v41.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md", "notes": "Report DONE 2026-10-08; committed at 53f5b64 (301/301, zero v7.6 regressions)."},
    {"agent": "glm2-gameexe-widen2", "wave": 44, "role": "differential selection widening round 2 (rostered, not started)", "owned": ["tests/glm_wave2/gameexe_widen2_test.py", "docs/reversing/GAMEEXE_WIDEN2.md", "docs/fleet/status/glm2-gameexe-widen2.md", "docs/fleet/outbox/glm2-gameexe-widen2.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "supersedes": ["glm2-gameexe-widen"], "source": "docs/FLEET_WAVE44.md", "notes": "Roster Owned line indexed at launch; no file present yet (presence is informational). scale.py edit right sits with glm2-difftest-recover."},
    {"agent": "glm2-dcc-remainder", "wave": 44, "role": "dirs!=1 remainder DCC sweep (rostered, not started)", "owned": ["docs/fleet/DCC_REMAINDER.md", "tests/glm_wave2/dcc_remainder_test.py", "docs/fleet/status/glm2-dcc-remainder.md", "docs/fleet/outbox/glm2-dcc-remainder.md"], "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "notes": "Roster Owned line indexed at launch; no file present yet (presence is informational). Reuses dcc-full-sweep/dirs16 machinery."},
    {"agent": "glm2-tbl-real-verify", "wave": 44, "role": "real-MPQ string-TBL verification of tbl.c", "owned": ["tests/glm_wave2/tbl_real_verify_test.py", "docs/fleet/TBL_REAL_VERIFY.md", "docs/fleet/status/glm2-tbl-real-verify.md", "docs/fleet/outbox/glm2-tbl-real-verify.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md", "notes": "runtime/src/tbl.c stays owned by glm2-text-stack (read-only here); 29 real tables verified, recorded name-hash REFUTED (489124f)."},
    {"agent": "glm2-ship-manifest", "wave": 44, "role": "wave-44 closeout manifest (terminal at close)", "owned": ["docs/fleet/WAVE44_MANIFEST.md", "docs/fleet/status/glm2-ship-manifest.md", "docs/fleet/outbox/glm2-ship-manifest.md"], "task": "bench promotion, docs/FLEET_WAVE44.md (2026-10-08)", "source": "docs/FLEET_WAVE44.md"}
  ],
  "superseded": [
    {"agent": "glm2-apple-shell", "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "superseded_by": "glm2-apple-phase2"},
    {"agent": "glm2-difftest-scale", "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "superseded_by": "glm2-difftest-recover"},
    {"agent": "glm2-gameexe-float-corpus", "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "superseded_by": "glm2-fist-recognizer"},
    {"agent": "glm2-gameexe-widen", "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "superseded_by": "glm2-gameexe-widen2"},
    {"agent": "glm2-celview-spotcheck", "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/FLEET_WAVE44.md", "superseded_by": "glm2-dcc-pixel-tier"}
  ]
}
```

## Block B — FLEET_STATUS wave-44 section DRAFT (for w42-build-integration)

```markdown
## Wave-44 verification snapshot (drafted by glm2-ship-manifest; root
## GLM-flash wave; NOT written by this lane — adopt/edit at will)

Wave 44 ran as root-coordinated GLM-flash workers (52 lanes; consolidated
record: docs/fleet/WAVE44_MANIFEST.md). No boot, no probe; boot/gameplay
stayed solely with w43-xp66-reload. Routine verification stayed
lane-frozen (per the wave-42 discipline): every lane published its own
VERIFY block with real outputs in docs/fleet/outbox/glm2-*.md; **no
aggregate was started, collected or claimed by this wave**, and the latest
frozen aggregate remains build/privatebuild/aggregate/20261007T193307Z-
cvv62sc3 (117 PASS / 0 FAIL / 4 INCOMPLETE) — nothing in it was re-run or
rehashed. The whole tree is not claimed green; make poc test runtime was
reported green by the lanes that ran it (e.g. dt1-v41, asset-sweep-full,
difftest-recover), each binding to its own run.

Headline results (evidence: docs/fleet/status/glm2-*.md):
- Differential track (no boot): gameexe monolith roll-up 128 fns / 118
  verified across 5 sections; widen cut 120 fns / 105 verified incl.
  first non-leaf evidence; 3-module corpus 77/78 with UNTRIAGED-LIVENESS.
- Asset tiers: 25,999-file sweep 99.89% decode, 0 timeouts; DC6/DCC pixel
  tiers byte-identical (300 + 398 frames; exhaustive 679/679); DT1 v4.1
  301/301, PL2 17/17, DS1 2353/2353 — every sweep failure class resolved.
- Adapter surface: import census 70.9% → 84.6% bound; 29 ordinal thunks
  bound; ijl11 rows graduated to verified (catalogue 319/15/0 of 334);
  contract catalogue unchanged at 334 rows.
- Integrity: Game.exe manifest sha256 bookkeeping error corrected after
  forensic re-extraction (ce9e39f); dt1-v41 mid-state transient resolved
  by its DONE report (working-tree files await root commit).

Carry-forward into wave 45 (full list: WAVE44_MANIFEST.md): in-flight
glm2-rsrc-localalloc / glm2-fist-recognizer / glm2-font-raster (land via
their own reports); rostered-not-started real-tier2 / tbl-real-verify /
authenticode-stubs; cine-staging blocked on the gallery owner adopting the
'record stage' kind; wiring proposals pending at the boot/winshim owners.

Non-claims: no boot, gameplay, activation, Apple-device, aggregate or
whole-tree acceptance follows from any wave-44 lane; each lane proves only
its published frozen closure. Dashboard decision (register lane targets,
start an aggregate) belongs to the build owner once wave-44 drift settles.
```

## VERIFY

See docs/fleet/status/glm2-ship-manifest.md for the pasted outputs
(owner-index --check, repo_guard tree, proposal-manifest validation,
lane-count cross-check).
