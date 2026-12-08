# Main-menu path hazard map

Static census of the 1.14b process-entry-to-menu slice for `-w -ns`. This predicts repair candidates ahead of the native probe. It does not claim that every enumerated hazard will execute or that the menu has run.

Reproduce from the repository root:

```sh
python3 tools/recomp/menu_path.py analyze --out build/menu-path-map --facts metadata/boot/menu_path.toml --doc docs/reversing/MENU_PATH.md
python3 tools/recomp/menu_path.py check metadata/boot/menu_path.toml
python3 tools/recomp/menu_path.py selftest
```

The tool reuses `boot_trace.py` read-only: import-thunk decoding, per-op indirect classification, stage declarations and PE reads. It builds a fresh private index, streams the canonical P-code to map exact instruction owners, and follows direct calls, direct tail branches, non-NOP fallthroughs, and recovered jump-table targets. P-code-relative one-past branches are treated as architectural fallthroughs. Function size is not used to guess body membership.

Declared initializer arrays and callback roots are expanded. The video profile selects `[0x72c0d0 + 4*1] = 0x747e00` for the active table at `0x7c0d48`. Modstate 4 uses the launcher getter/release slots at `0x70749c/0x7074a0`, interface `0x7089e8` and run `0x430fc0`. These are reviewed profile assumptions from BOOT.md. Generic table values are recovered from bounded linear expressions, PE data words, constant global writes and small constant-return factories. Same-function code references and referenced contiguous pointer runs add tentative callback/vtable roots. Candidate recovery never removes an unresolved-indirect hazard.

Each primary stage VA is a traversal boundary for other stages. Explicit stop lists and skipped sound are honored. Stages marked `replace` remain included: a proposed native seam is not evidence of an installed override in the frozen probe. Counts describe per-stage reachability, with hazards attributed once to the first stage reaching their owning function. `core` traversal stops the diagnostic helpers declared in boot_path.toml; the full traversal retains their hazards, marked `diagnostic`.

Import binding comes from the frozen probe's parsed `IMPORT` records. Only `state=shim` is bound; declarations, registrar counts and live adapter edits are not substituted. DLL suffixes and ordinal spellings are normalized. The actual current `FuncLifter` is run in memory on all reached bodies to capture static lift traps, without saving translated game code. FPU and FS/SEH dependencies are requirements and fidelity risks, not automatically traps. Historical DT-004/005/006/008/009 bugs documented as fixed are not counted as current failures.

Exported bodies: **13226**. Reached union: **1714**. Frozen probe binding: **260/334**. Non-IAT target recoveries: **57** (including tentative candidates). Unique unbound imported APIs: **50**. Hazard counts below are records per owner/API or transfer site, so the same API can appear more than once.

| Stage | Reach | Core | New | Tentative reach | New hazards |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0: crt_entry | 154 | 153 | 154 | 24 | 84 |
| 1: crt_static_init | 405 | 405 | 287 | 146 | 47 |
| 2: winmain | 1 | 1 | 1 | 0 | 0 |
| 3: service_check | 3 | 3 | 3 | 2 | 0 |
| 4: process_dacl | 4 | 4 | 1 | 0 | 4 |
| 5: d2_main | 125 | 125 | 38 | 15 | 6 |
| 6: version_paths | 132 | 132 | 5 | 14 | 1 |
| 7: fog_init | 355 | 320 | 150 | 26 | 76 |
| 8: cmdline_registry | 141 | 141 | 5 | 14 | 0 |
| 9: registry_install | 18 | 18 | 2 | 0 | 0 |
| 10: modstate_parse | 256 | 202 | 2 | 15 | 0 |
| 11: config_load | 392 | 329 | 89 | 86 | 29 |
| 12: run | 122 | 122 | 11 | 16 | 3 |
| 13: storm_init | 10 | 10 | 6 | 0 | 0 |
| 14: async_init | 258 | 199 | 5 | 15 | 0 |
| 15: mpq_load | 344 | 293 | 78 | 20 | 32 |
| 16: gfx_init | 313 | 253 | 41 | 35 | 6 |
| 17: gdi_driver | 474 | 422 | 141 | 37 | 16 |
| 18: window_create | 315 | 259 | 25 | 41 | 4 |
| 19: gfx_options | 6 | 6 | 1 | 0 | 0 |
| 20: sound_init (excluded) | 0 | 0 | 0 | 0 | 0 |
| 21: modstate_dispatch | 256 | 4 | 3 | 15 | 0 |
| 22: launcher_run | 508 | 455 | 122 | 42 | 45 |
| 23: d2win_ui_init | 379 | 326 | 27 | 28 | 0 |
| 24: strtable_load | 353 | 304 | 10 | 26 | 0 |
| 25: frontend_assets | 346 | 288 | 1 | 26 | 0 |
| 26: comint | 803 | 769 | 303 | 562 | 122 |
| 27: intro | 460 | 407 | 15 | 41 | 1 |
| 28: title_screen | 653 | 601 | 131 | 236 | 49 |
| 29: main_menu | 675 | 625 | 22 | 236 | 3 |
| 30: frame_loop | 515 | 463 | 35 | 41 | 8 |

| Hazard kind | Count |
| --- | ---: |
| cross_function_interior | 9 |
| exception_api | 10 |
| fpu_semantics | 28 |
| lift_trap | 1 |
| missing_control_target | 54 |
| seh_fs_dependence | 31 |
| seh_helper_dependence | 43 |
| thread_creation | 7 |
| unbound_import | 136 |
| unresolved_indirect | 217 |

Predicted first ranked interior transfer: **0x0068c9c9 → 0x0068c9fa**. Measured first blocker: **0x0068c9c9 → 0x0068c9fa**. First-edge match: **True**; measured edge in inventory: **True**.

The first edge is attributed to `crt_entry`: its direct witness is `0x6854f2 → 0x685312 → 0x68e2a7 (__ioinit) → 0x68c945`. This precedes `__cinit`. The probe's `crt_static_init` label comes from first-import stage metadata, not an observed function-entry trace; the source and target addresses agree.

The prediction first excludes transfers in the CRT main body whose intra-body CFG cannot continue to the WinMain call (failure exits and later cleanup). It then ranks unconditional interior transfers in the earliest core stage by shortest root-to-owner witness, then instruction address. The probe is read only for binding and comparison; its blocker does not influence ranking. This is a repair-priority heuristic, not a path-sensitive execution-order proof. Conditional branches, returning fatal helpers, worker schedules and guarded unbound imports can change the actual first blocker.

Machine-readable facts are in `metadata/boot/menu_path.toml`; each hazard records a source address, owning function, stage, evidence, confidence, witness path and suggested fix category. `functions` and `new_functions` list addresses per stage. `[[resolution]]` records preserve non-IAT target recovery, including driver slot addresses, constructor arrays and tentative targets. `complete_under_profile` is conditional on the reviewed bring-up configuration; candidate records always set it false. `build/menu-path-map/report.json` and `reach.json` add per-function indirect recovery and parent-edge evidence. Input SHA-256 values are pinned in the TOML; input drift during a run fails the tool.

Limits: raw exports omit unrecovered instructions, noncontiguous bodies may have gaps, and jump tables may be incomplete. Linear expressions have no CFG join proof or alias analysis; global writes are possibilities without initialization-order proof. Function-pointer references can be destructors, exception filters or later gameplay callbacks. Referenced pointer runs may overreach adjacent tables. Runtime-created control-list callbacks and GetProcAddress results may remain unknown. Every such unresolved site stays listed; no finite target list here proves completeness. Thread starts from code references are candidates pending argument-3 confirmation; the metadata flags sites with additional linear guest-stack evidence. OS/profile branches and fatal/error paths are not interpreted symbolically. There is no native Apple, gameplay or first-menu-frame execution claim.
