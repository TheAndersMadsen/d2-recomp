# REA integration scout — verdict (wave 44, bench #30)

REA (github.com/morluto/rea, MIT; npm `rea-agents` 6.0.0) evaluated as a
fleet native-RE driver against our incumbent Ghidra MCP service, on the
sandboxed 1.14d Game.exe (sha256 `631066c1649c…` == priv, reflink under
`build/glm2-rea-integration/sandbox/`); probe function `0x608540`, the
cel-blit leaf with ground truth from render-lane-compare.

## VERDICT: NEGATIVE for adoption as a fleet RE driver

Three independent blockers, any one sufficient:

1. **Unsupported host.** REA's Ghidra provider hard-codes the host
   allowlist `linux && arch == "x64"`; this host is linux/arm64. As
   shipped, every native command fails `provider_unavailable`
   (`unsupported_host`). The check is not env-overridable (`options.architecture`
   is an internal test seam; only `GHIDRA_INSTALL_DIR`/`JAVA_HOME` exist).
   Upstream declares "Ghidra is supported on Linux x64 and macOS x64/arm64".
2. **Ephemeral per-process sessions.** Each CLI invocation launches its own
   `analyzeHeadless` with an ephemeral project, deleted on close: every
   distinct query pays full import+auto-analysis. Measured: analyze 91 s,
   function 90 s, decompile 87 s, xrefs 129 s; only byte-identical repeats
   hit the snapshot cache (1 s, same evidence_id). There is no warm
   session, and CLI annotations do not survive the process.
3. **Annotations cannot accumulate** — the core of our RE loop (decompile →
   rename → retype → comment → re-decompile) lives in the persistent
   project our MCP service owns; REA's CLI discards it per run. MCP
   sessions would fix this but fleet rules forbid harness MCP registration.

## What worked (probe evidence, after a documented patch)

One-line patch on a LOCAL prefix install under `build/glm2-rea-integration/npm-prefix/`
(backup `GhidraInstallation.js.fleet-arm64-backup`; global install untouched):
admit `platform === "linux" && architecture === "arm64"` in the
`architecture` installation check. Post-patch doctor: healthy. The probe
then proved the underlying stack (arm64 Temurin 21 + locally-built
`Decompiler/build/os/linux_arm_64/decompile` + REA's Java bridge) works.

Cross-validation vs the warm Ghidra MCP service, same function:

| fact | REA (cold pipeline) | MCP (warm, fleet-annotated) |
| --- | --- | --- |
| incoming refs | 1: DATA `0x6e3688 → 0x608540` | 1: DATA `006e3688` (agree) |
| body | `0x608540–0x6089e9`, 1194 B | same function (agree) |
| pseudocode | 6,660 chars, all structural markers | equivalent + fleet prototype |
| signature | `undefined FUN_00608540()` (raw) | `void __fastcall …(11 params)` |
| extras | 498 instrs, 86 basic blocks, 445 def-use edges, 18 callees w/ bodies | asm/xrefs/callees via separate calls |

Evidence quality is genuinely good: sha256-pinned subject identity,
observed/derived/inferred separation, limitations on every result
(including honest truncation bounds in the value-flow section). The raw
auto-analysis signature vs our recovered 11-parameter prototype is the
whole story: our incumbent's advantage is the fleet's accumulated
annotations in a persistent project, not the engine.

## If this is ever revisited

Re-evaluate when ANY of: (a) upstream ships linux/arm64 support (issue
them the one-liner — their darwin arm64 path shows the check is policy,
not physics); (b) REA CLI gains persistent project/session reuse; (c) the
fleet runs an x64 host. Recipe then: `npm install --prefix <lane>/npm-prefix
rea-agents`; `GHIDRA_INSTALL_DIR` + `JAVA_HOME` (= ghidra-agent JDK) set;
`rea doctor --provider ghidra --json` first, then `rea
analyze|function|decompile|instructions|xrefs|search <bin> <addr>
--provider ghidra --json --snapshot <out>/snapshot.json`. Scratch and
artifacts stay under `build/glm2-rea-integration/`; never register the
MCP server into the harness (CLI is the only surface).

Scratch: all probe artifacts (as-shipped rejection, both doctors, per-op
probes, timings, decompile C, snapshot) sit under `build/glm2-rea-integration/out/`.
