# REPOINT_114D_SANDBOX — the phase-0 1.14d preparation sandbox

Companion to [REPOINT_114D_PLAN.md](REPOINT_114D_PLAN.md) (phase 0,
step 2). Built 2026-10-15 by `tools/fleet/scratch_114d_sandbox.py`
(exit 0, every check PASS); the build directory is the gitignored
`build/scratch-114d/` — this document carries the committed summary.

## What was built

`build/scratch-114d/` — a 1.14d preparation COPY (nothing booted; the
lift is still 1.14b, so a boot here is a layer-only smoke per plan step
13 and would fail exactly at the shifted pins until phases 1-2 land):

- `sandbox/` — reflink clone of the 1.14b template
  `build/impl-walkfix/run1/sandbox/entry` (READ-ONLY source; the copy's
  modes were relaxed `u+w`, the template untouched).
- `sandbox/Diablo II/patch_d2.mpq` — REPLACED with the assembled proven
  1.14d layer (below). The template's 1.14b layer (`81470b76…`) is
  verified before the swap.
- `sandbox/Diablo II/Game.exe` + `Game.exe` — the 1.14d candidate,
  reflinked from `priv/game/1.14d/Game.exe`.
- `patch_d2_114d_proven.mpq` — the assembled layer, kept outside the
  sandbox for hash reference.
- `BUILD_MANIFEST.json` — full check list + per-MPQ sha256.

## The assembled proven patch layer

- Base: `priv/game/1.14d/reextract-2026-10-15/patch_d2.mpq` (the G1
  fresh re-extraction; its named members carry the proven 1.14d full
  payloads).
- Overlays: the 4 G2-healed members from
  `priv/game/1.14d/delta-2026-10-15/decoded/` (the healed set is read
  from `G2_DELTA_REPORT.json` per-target pins, not hard-coded):
  - `data\global\items\invscl.DC6`
  - `data\global\monsters\3d\cof\3dnuhth.cof`
  - `data\global\objects\GA\cof\GAONHTH.COF`
  - `data\global\ui\FrontEnd\OpenBetaLogo.dc6`
- Writer: `tools/mpq.build_mpq` — the same writer `tools/intake.py`
  used for the fresh archive, so the container shape matches the
  already-proven base archive (stored single-unit members).
- **SHA256 `551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9`**
  (21,868,019 B, 1,190 members).
- Honesty label: the BYTES are proven (G1 payloads + G2 delta decode,
  112/112 pair validation); the CONTAINER is ours — NOT a retail
  artifact. G3 (independent retail reference) stays open.

## Verification (all PASS, exit 0)

| check | result |
|---|---|
| 1.14d image sha256 | `631066c1649c…` == RECOMP_STATE pin |
| template patch is the 1.14b layer | `81470b76…` verified before swap |
| G2 report clean | 1,232 targets, 0 unresolved, 0 delta failures |
| healed set == decoded/ set | 4/4, no unpinned divergence |
| assembled member count | 1,190 == source named members |
| every assembled member vs its G2 sha256 pin | 0 mismatches (1,186 pin-covered + 4 healed-by-construction) |
| sandbox base MPQs | d2char `8b6a08d3…`, d2data `99e53768…`, d2exp `04e35bff…` — byte-identical to the PROVENANCE_114D §V3-verified set |

Reproduce:
`python3 tools/fleet/scratch_114d_sandbox.py --force`

## What this sandbox is NOT

- Not booted, not bootable-as-1.14d yet: the lifted archive
  (`libgame114b.a`/targets.o), the boot entry pin and every gamectl
  address remain 1.14b-keyed (plan phases 1-2).
- Not a replacement for the retained corrupt
  `priv/game/1.14d/patch_d2.mpq` (`918ab736…`) — that archive must
  never boot; this layer supersedes it for all 1.14d lane work.
- Not a lane workspace: `build/w82-run3` and
  `build/impl-walkfix/run1` were only ever read.

## Worktree re-verification (stage-2 lane, 2026-10-15)

Re-run in the stage-2 worktree before the candidate address-table work
(REPOINT_114D_PLAN.md §3 step 1 re-check; no rebuild — the tree on disk
is the adopted phase-0 build, `--force` rebuilds stay unsupported):

| check | result |
|---|---|
| `scratch_114d.py` verify (default mode) | OK — 17 files, hashes match MANIFEST.json (adopted 2026-10-15T13:40:49Z), exit 0 |
| `sha256sum -c MANIFEST.sha256` | clean, 17/17 |
| V1 image identity | `priv/game/1.14d/Game.exe` == round-root `Game.exe` == `sandbox/Diablo II/Game.exe` == `631066c1649c…` (the RECOMP_STATE pin) |
| template pins intact | template `sandbox/entry/Diablo II/Game.exe` still `0680e266…` (1.14b) and template `patch_d2.mpq` still `81470b76…` (the 1.14b layer) — the frozen template was never mutated |
| assembled proven layer | round-root `patch_d2_114d_proven.mpq` == sandbox `patch_d2.mpq` == `55174040…` |

Nothing was written outside `build/scratch-114d/` by this round; the
sandbox remains unbooted (boot is plan step 5, a later stage).
