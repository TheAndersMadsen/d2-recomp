# outbox — glm2-rea-integration (wave 44, bench #30, r2)

FILES:
- docs/fleet/REA_INTEGRATION.md (owned, new; 70 lines — verdict, measured
  comparison table, re-evaluation recipe)
- docs/fleet/status/glm2-rea-integration.md (owned, new)
- tests/glm_wave2/rea_integration_test.py (owned, new; 6 tests, thin per
  contract: vendored clone identity, probe-artifact shape checks with
  SKIP-not-fail, patch-recipe reproducibility)
- this outbox
- untracked scratch under build/glm2-rea-integration/: sandbox/Game.exe
  reflink (sha256 `631066c1649c…` == priv/game/1.14d/Game.exe), npm-prefix/
  (local rea-agents 6.0.0 install + one-line arm64 allowlist patch,
  `GhidraInstallation.js.fleet-arm64-backup` kept), out/ probe artifacts:
  probe_ashipped_analyze.json (as-shipped provider_unavailable rejection),
  doctor_ashipped.json (global install, healthy=false, single
  ghidra-architecture failure), doctor_patched.json (healthy=true),
  probe_analyze.json + probe_analyze_cached.json (91 s cold / 1 s cached,
  identical evidence_id), probe_function.json (dossier: 498 instrs, 86
  basic blocks, 445 def-use edges, 18 callees, value-flow with honest
  truncation bounds), probe_decompile.json (6,660-char pseudocode),
  probe_xrefs.json (["0x6e3688"]), probe_fn.timing, probe_analyze.timing,
  rea_decompile_608540.c, game_snapshot.json
- NO shared files touched; no git writes; no third-party code or game
  bytes in tracked files; REA's MCP server never registered into the
  harness (CLI-only surface, per brief)

VERIFY:
- python3 tests/glm_wave2/rea_integration_test.py
  -> Ran 6 tests in 0.005s — OK (green with scratch present; SKIPs degrade
  to absent-scratch hosts)
- python3 tools/repo_guard.py tree
  -> "repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)"
- make poc test runtime
  -> exit=0 (102 PASS lines; runtime suites green)
- probe sequence (documented in REA_INTEGRATION.md, timings real):
  as-shipped `rea analyze sandbox/Game.exe --provider ghidra --json`
  -> rc=1 provider_unavailable/unsupported_host (architecture arm64)
  patched `rea doctor --provider ghidra --json` -> healthy=true
  patched analyze/function/decompile/xrefs -> rc=0, 91/90/87/129 s
  cache re-verify (r2 session): identical analyze rerun 0.74 s,
  identical evidence_id ev_c0a6fe7714bed120…

STATUS: done — honest NEGATIVE with working evidence. REA is
well-engineered (evidence envelopes, sha256 pinning, structured CLI,
snapshot dedup) but cannot beat the warm Ghidra MCP service here: linux/
arm64 is outside its declared support matrix (one-line patch required),
every distinct CLI query pays a full cold re-analysis (~90 s vs 115 ms
warm MCP), and CLI annotations are ephemeral so the fleet's accumulate-
and-retype RE loop cannot live in it. Cross-validation on 0x608540
agreed with the MCP baseline on every comparable fact (xref, body range,
pseudocode structure), which also validates our incumbent's persisted
annotations as the differentiator.

PROPOSALS:
1. docs/FLEET.md or REA_INTEGRATION.md linking (root's call): add REA to
   the "revisit when" list — triggers: upstream linux/arm64 support,
   persistent CLI sessions, or an x64 host. No lane should install or
   patch REA for production use before then.
2. Upstream contribution (outside fleet scope, needs a GitHub account):
   file an issue with the one-line allowlist relaxation precedent (their
   darwin arm64 path proves the linux arch check is policy, not physics)
   plus our working arm64 evidence (Ghidra 12.1.4 + Temurin 21 arm64 +
   locally built decompiler, full probe green).
3. Borrow REA's Evidence-envelope discipline for our manifests (we
   already pin sha256s; adding observed/derived/unknown separation to
   lane reports would cost nothing and match what REA does well).

NEXT: none for this lane — terminal as a scout. If root wants the
upstream issue filed or the patch upstreamed as a PR, that is a
delegated follow-up (build/ext/rea is a shallow clone; a proper PR
needs a full fork).
