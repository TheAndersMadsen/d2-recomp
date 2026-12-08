# status — glm2-rea-integration (wave 44, bench #30, r2)

Lane: scout-first evaluation of REA (github.com/morluto/rea, MIT; npm
`rea-agents` 6.0.0, vendored untracked at build/ext/rea) as fleet native-RE
tooling vs our incumbent Ghidra MCP service. **LANDED as a documented
NEGATIVE** (with working probe evidence and a re-evaluation recipe).

1. **Root cause found, isolated to one check.** As shipped, every REA
   native command fails on this host: `provider_unavailable /
   unsupported_host`. REA's Ghidra provider allows only
   `linux && arch == "x64"` (or darwin x64/arm64); host is linux/arm64.
   The check is not env-overridable. With `GHIDRA_INSTALL_DIR` +
   `JAVA_HOME` set, `rea doctor --provider ghidra` shows exactly ONE
   failing check: `ghidra-architecture` (install 12.1.4, headless, java
   21 all healthy). Artifacts: `out/probe_ashipped_analyze.json` (prior
   attempt's as-shipped rejection), `out/doctor_ashipped.json`.
2. **Bounded probe completed after a documented one-line patch** (local
   prefix install under build/, backup kept, global untouched; recipe
   asserted by the owned test): doctor healthy; cold `analyze` on the
   sandbox 1.14d Game.exe (sha256 `631066c1649c…` == priv) = 91 s,
   13,418 procedures, sha256-pinned Evidence envelope; `function` /
   `decompile` / `xrefs` on `0x608540` = 90/87/129 s each (ephemeral
   per-process Ghidra session; no cross-op reuse; identical repeats hit
   the snapshot cache at 1 s, same evidence_id).
3. **Cross-validation vs the warm MCP service agrees.** Same single DATA
   incoming ref (`0x6e3688 → 0x608540`), same body range
   (`0x608540–0x6089e9`, 1194 B), structurally identical pseudocode (all
   markers match: FUN_00606d10, DAT_008f03c8, blend ×0x100, LAB_006087c4,
   error 0x5ea). REA's extras are real (498 instrs, 86 basic blocks, 445
   def-use edges, 18 callees with bodies in ONE call) but our p-code
   lifter already exports 3.1M ops from the same binary — deeper.
4. **Why NEGATIVE:** (a) unsupported host → permanent patch liability;
   (b) every distinct query costs a full re-analysis (~90 s) vs MCP warm
   ~0.1 s (and 6 s via run_headless -k reuse); (c) CLI annotations are
   ephemeral — the fleet's accumulate-and-retype RE loop cannot live in
   REA's CLI, and MCP sessions are forbidden to lanes by fleet rule.
   The probe also showed our incumbent's real edge: the fleet-annotated
   prototype (11 typed params) vs REA's raw `undefined FUN_00608540()`.
5. **Verdict doc:** docs/fleet/REA_INTEGRATION.md (70 lines) carries the
   verdict, measured table, and the exact re-evaluation triggers +
   recipe (upstream linux/arm64, or persistent CLI sessions, or an x64
   host). Third-party code and Game bytes stay untracked under build/.

VERIFY: `python3 tests/glm_wave2/rea_integration_test.py` (6 tests,
exercises the as-shipped/patched shapes + patch recipe; SKIPs when
scratch is absent); `python3 tools/repo_guard.py tree` clean.
