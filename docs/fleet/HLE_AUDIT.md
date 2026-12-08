# HLE_AUDIT — the boot_probe PE-host loader vs the strict-HLE registry discipline (2026-10-13)

Audit of the project's own PE-host loader (the boot probe) against the
discipline adopted from d2r-mobile in RESEARCH_D2R_MOBILE.md §"Strict HLE
registry discipline":

1. **Every HLE takeover states a reason.**
2. **An entry registered but referenced by no module aborts at load time.**
3. **Unimplemented imports resolve to named stubs that log `UN_impl <name>`
   and return 0** — with our adoption note: *fail loudly on both unresolved
   AND unused shim entries.*

Research only: no code changes. Every claim below carries a file:line
against this worktree.

## What the loader is

The "PE-host loader" is not one file; it is the boot seam these pieces form:

| Piece | Role |
|---|---|
| `platform/host/boot_probe.c` | the host: loads the real PE via `d2r_pe_load`, registers every adapter lane, preflights the IAT, runs one guest entry, reports the line protocol (LANE / REG / IMPORT / PREFLIGHT / STATS / BLOCKER / …) |
| `runtime/src/pe_image.c` | the PE loader: parses the import directory into synthetic IAT thunks (`parse_imports` :323, `commit_thunks` :540), failing loudly on any malformed import |
| `runtime/src/dispatch.c` | the shim registry (`g_reg`, REG_CAP 1024 :17) + lazy thunk binding (`bind_thunk` :260) validated against the ABI contract catalogue (`contract_pop` :224), and the unresolved-target resolver (:351) |
| `tools/recomp/run_boot.py` | lane discovery and status, `boot_lanes.c` generation, registrar-gap reasons, run report incl. per-stage unbound required imports, `--strict` verdict |
| `tools/recomp/shim_coverage.py` | static PE imports (incl. delay imports and LoadLibrary/GetProcAddress string pairs) vs the winshim header |
| `metadata/win32-import-contracts.json` | 343 evidence-backed ABI contracts (per-symbol `evidence` provenance) |
| `metadata/boot/required_imports.txt` | 192-import static boot slice (176 core / 16 diag) with first-stage classification |
| 23 `runtime/src/*_adapters.c` lanes | the takeovers themselves; stub lanes: `audio_stub_adapters.c`, `socket_stub_adapters.c`, `import_gap_adapters.c` |

## Rule 1 — every takeover states a reason

### Already there

* The probe attributes every registration to its lane at load: `REG <lane>
  DLL!<name|#ord> nargs=<n> conv=<...>` (boot_probe.c:932), via the
  `-Dd2r_register_shim=d2r_boot_traced_register_shim` interposition
  (:40-43, :943-957); `LANE <name> <status> rc=<n> registered=<k>` covers
  absent lanes too (:2090-2104).
* Lane status is derived, not asserted: `absent`, `header-only`,
  `no-register-function`, `unsupported-signature`, `linked`
  (run_boot.py:443-488); any extra `d2r_register_*` a lane declares is
  either explicitly requested (`--call-registrar`) or reported as a gap
  **with a reason string** (run_boot.py:491-521, printed at :1446 and
  carried in report.json).
* Two lanes publish machine-readable gap tables whose rows carry a
  `reason` field: `d2r_kernel32_boot_unavailable()`
  (kernel32_boot_adapters.c:457-473 — e.g. the InterlockedIncrement
  ownership explanation) and `d2r_kernel32_process_gap`
  (kernel32_process_adapters.h:63-69).
* Every binding is checked against an evidence-backed contract, and a
  rejected binding says why, in the trap message: "import X … is cdecl per
  contract but the shim is stdcall" etc. (dispatch.c:224-258, consumed by
  the resolver at :387-396).
* Takeovers that deviate announce themselves: the two probe-local
  workarounds are opt-in, print a WORKAROUND line, and report application
  counts (boot_probe.c:396-411, :2055-2061, :1491-1496). A lane replacing
  another's registration prints `OVERRIDE <lane> replaces <lane> for
  DLL!name` (:908-912).
* Beyond the probe, the discipline exists as prose in the right places:
  BOOT.md §5, adapters/*.md per lane, and the contract catalogue's
  `evidence` provenance for every ABI claim.

### Gaps vs rule 1

* The production registry has no reason/lane field: `shim_entry`
  (dispatch.c:21-29) stores dll/name/ordinal/fn/nargs/conv only. Lane
  attribution lives only in the probe's interposed layer, so any other
  host that registers shims (`platform/host/game_primary*`, the Apple
  binding) has no reason trail at all.
* Whether a reason exists is nowhere validated — a lane like
  `import_gap_adapters.c` registers 22 takeovers whose justification is a
  source comment (:68-69), invisible to the loader and to report.json.
* `OVERRIDE` is reported but tolerated (last-wins, dispatch.c:89); there is
  no declared ownership to check it against. The ownership rule is
  folklore in gap-table prose ("registration belongs to the kernel32_sync
  lane — a second registration here would shadow it").

## Rule 2 — registered-but-unreferenced aborts at load

### Already there

* The reference direction is measured: after lane registration the probe
  walks every IAT thunk and prints `IMPORT DLL!<name>
  <shim|rejected|none> lane=<lane|->` plus `PREFLIGHT imports=N bound=M
  unbound=K` (boot_probe.c:2148-2167). "rejected" = a lane registered it
  but the contract check refused the bind; "none" = nothing registered.
* The runner turns the required-imports slice into a progress metric:
  `unbound_required_by_stage` and `first_stage_with_unbound_core`
  (run_boot.py:802-807), and the run report prints the bound/total line.
* The runtime keeps a counter: `STATS … unresolved=<n>` counts dispatches
  that never bound (boot_probe.c:1510-1513, dispatch.c:381).
* The loader already enforces one registry-order invariant pre-guest and
  fails loudly: real winsock requires set_mode 0, socket_stub registered
  first, then winsock rc=30, else `FAIL … (pre-guest)` exit 1
  (boot_probe.c:2105-2126). That is exactly the shape rule 2 needs.

### Gaps vs rule 2

* The inverse direction — a registration no module references — is never
  computed. The probe's `g_slots` table knows each registration
  (boot_probe.c:168-179); the image's thunk table knows each reference;
  nothing joins them. The end-of-run COUNT loop skips zero-call slots
  (`if (!k) continue;` boot_probe.c:1484-1490), so an unused registration
  surfaces only as a startup REG line and is never reconciled.
* Neither direction aborts. `unbound > 0` proceeds into RUN — by design
  today (run 3 in BOOT_PROGRESS.md booted the main menu with 310/334
  bound) — and `--strict` does not include preflight unbound among its
  failure reasons (run_boot.py:1497-1513 counts only run status,
  preflight rc, changed live inputs, provenance and confinement).
* Dynamic references are not part of any check: GetProcAddress resolves
  only to existing IAT thunks (misc_adapters.c:499-541), so a
  dynamically-looked-up import is a reference the module reference set
  should count, and a registration only it uses would look unused to a
  naive IAT-only join. `shim_coverage.py` already models these dynamic
  pairs statically — the loader does not.

## Rule 3 — unresolved imports → named stubs logging `UN_impl <name>`

### Already there (a deliberate, stricter deviation)

* The project chose fail-fast over return-0: an unresolved import call
  traps with the import and caller named — "import X (thunk 0x…) has no
  registered shim; called from f_…" — and becomes the run's BLOCKER
  (dispatch.c:381-401 → boot_probe.c:1558-1574). For a
  verification-first corpus this is stronger than d2r-mobile's silent-0;
  keep it.
* The "named stub" idea exists as explicit, documented stub lanes rather
  than a catch-all: `audio_stub_adapters.c` (failure stubs with
  diagnostic counters, no fabricated COM objects), `socket_stub`,
  and `import_gap_adapters.c` — "deliberately unavailable, with
  documented failure values and untouched output buffers"
  (import_gap_adapters.c:68-71, e.g. GetThreadContext → LastError 120).
  `OutputDebugStringA` echoes the guest string to stderr
  (kernel32_boot_adapters.c:233-252). BOOT.md §5 scopes where stubs are
  permitted: the 16 diag imports "can begin as explicit logging stubs
  where the bring-up contract permits".

### Gaps vs rule 3

* No uniform machine tag. Stub diagnostics use ad-hoc formats —
  `d2r: OutputDebugString: …` (winshim.c:2647-2648), `[d2r-user32]
  MessageBox …` (user32shim.c:1601), `d2r-user32: StretchBlt without a
  32bpp dst DIB …` (user32shim.c:2540) — so no run can be grepped for
  "every unimplemented takeover that fired".
* No stub/level attribute at registration: a stub is indistinguishable
  from a full implementation in the registry, so "stubs are permitted
  only where the bring-up contract permits" is unchecked folklore, and
  nothing stops a diag-classified import from growing real behaviour
  without reclassification (or vice versa).

## Prioritized changes (no code changed in this commit)

**P1 — the two loud failures the adoption note names (small, loader-local,
data already in the probe):**

1. **Load-time unused-registration abort.** After the LANE loop and before
   PREFLIGHT, join `g_slots` against the image thunk table. Note the
   reference set is IAT-only today — `parse_imports` walks the standard
   import directory only (pe_image.c:323-378); delay imports (directory 13)
   are modeled statically by `shim_coverage.py` but never thunked at load,
   so extending the reference set to them is a prerequisite for a truthful
   join (GetProcAddress policy targets can follow). Every boot_slot with
   no matching reference:
   `UNUSED <lane> DLL!<name>` line, then `FAIL` with the count, exit 1
   (same pre-guest setup-failure class as the winsock ordering checks,
   boot_probe.c:2105-2126). An explicit opt-out (`--allow-unused DLL!name`)
   keeps deliberate speculative registrations honest.
2. **Unbound becomes a policy, not a statistic.** Add
   `--require-bound[=core|all]` to the probe and fold the result into
   run_boot.py's `--strict` reasons (run_boot.py:1497-1513). `core` maps
   naturally onto required_imports.txt's core/diag column; the existing
   `unbound_required_by_stage` computation is the runner-side half.

**P2 — make the reason a first-class, checked field:**

3. **Reason + lane in the registry.** Extend `d2r_register_shim` (or add an
   `..._ex`) with `lane` and `reason`; the REG line and report.json carry
   them; the OVERRIDE line then names both sides' lanes+reasons, and an
   undeclared override can become fatal instead of last-wins.
4. **Uniform `UN_IMPL` tag.** One helper (e.g. `d2r_stub_notice(dll, name)`)
   emitting `UN_IMPL <DLL>!<name>` for every deliberately-unimplemented
   body, alongside each stub's documented return/LastError contract. Runs
   become diffable on "which takeovers fired" without touching the
   fail-fast resolver.

**P3 — ownership and stub levels as artifacts:**

5. **A declared ownership map** (metadata file: lane → DLL!imports it
   owns, with the reason prose the gap tables currently carry in C).
   Checked at registration: OVERRIDE = error unless the map declares the
   takeover. Replaces the two per-lane `*_unavailable()` prose tables with
   one validated artifact other lanes can adopt.
6. **Stub-level attribute required per registration** (`stub | diag | full`),
   cross-checked against required_imports.txt's core/diag classification at
   load: a `stub` on a core import, or a `full` body on a diag import, is a
   loud mismatch — this mechanizes BOOT.md §5's "where the bring-up
   contract permits".

## Verdict

The loader is already stricter than d2r-mobile on the unresolved side
(fail-fast trap vs silent 0) and has the pre-guest enforcement seam the
discipline needs (winsock ordering proves it). What is missing is exactly
the symmetric half: registrations are never reconciled against module
references in either direction, and the "reason" exists as prose in
comments and gap tables rather than as a validated field. P1 items 1-2
deliver both loud failures with data the probe already holds.

## Landed (2026-10-14, follow-up commit to 802a5ff7)

**P1#2 — unbound is a policy.** The probe gained
`--require-bound core|all` (with `--required-imports FILE`,
`metadata/boot/required_imports.txt` by default from the runner):
a required import with no shim prints `UNBOUND <DLL!import> class=…` and
FAILs pre-guest, exit 1, in the UNUSED class. run_boot.py forwards the
flags and its `--strict` re-checks the same evidence
(`policy_reasons`), so `--strict --require-bound core` is honest even
though the probe already failed first. Canonical state: 334/334 bound,
both modes pass.

**P2#3 — the reason is data everywhere.** Every remaining prose-only
takeover reason moved into the registry: every adapter lane's
registration now goes through `d2r_register_shim_ex` with its owning
lane, a reason string that carries the prose the lane headers used to
hold, and a body grade (P3#6 below) — audio_deferred through the
audio_stub ordinal helper it delegates to, and the dsound/ijl11
registrar gaps likewise. `d2r_register_cooperative_shim_ex` gives the
audited ExitProcess/TerminateProcess registrations the same trail, and
the `kernel32_process_min` / bink-smack registrars carry theirs. The
OVERRIDE line names both sides (`OVERRIDE <new> replaces <old> for
DLL!name reason="…" <- "…"`), and `--fail-on-override` (forwarded by the
runner) turns any override into the pre-guest setup failure instead of
last-wins — the enforcement knob the declared-ownership map (P3#5,
still open) will check against. report.json now carries the full
registration trail (lane/import/nargs/conv/level/reason per REG line).

**P2#4 — one uniform tag.** `d2r_stub_notice(dll, name)` (winshim.h,
defined in dispatch.c next to the level semantics) prints
`UN_IMPL <DLL>!<name>` once per import, and the dispatcher fires it for
every dispatch of a non-full-level entry, so a run's stderr is diffable
on which unimplemented takeovers fired without touching the fail-fast
resolver. The runner collects `UN_IMPL` into report.json (`un_impl`) and
the summary. Refusal paths inside otherwise-full bodies (user32shim's
MessageBox/StretchBlt messages) keep their ad-hoc diagnostics alongside;
if they are ever classed non-full, the tag comes free from the level
attribute.

**P3#6 — the stub level is declared.** `shim_entry`/`d2r_shim_view`
carry `level` (`full|diag|stub`), declared per `_ex` registration: the
stub families (audio_stub, socket_stub, ijl11, bink/smack, the two
import_gap failure rows) are `stub`; kernel32_diag is `diag`; everything
else `full`. With the required slice loaded, the probe cross-checks the
grade against the core/diag classes at load: a stub on a core import or
a full body on a diag import prints `LEVEL-MISMATCH …` (loud always;
fatal under `--require-levels`). Current canonical state: 14 loud rows,
all `full` bodies on `diag`-classed imports (the WS2_32 fog-stage
ordinals, VirtualQuery, GetCurrentThread, GetThreadPriority,
GetEnvironmentVariableA, GetUserNameA) — a reclassification list, not a
defect; `--require-levels` stays opt-in until the boot owner rules on
them.

**Still open (P3#5).** The declared ownership map (metadata artifact:
lane → DLL!imports, checked at registration) is not landed; until it is,
ownership is auditable from the registry view/report but not
pre-declared, and `--fail-on-override` is the blunt fatal mode. The two
per-lane `*_unavailable()` prose tables keep their runtime role (they
describe imports NO lane registers) — their reasons are unchanged
inputs to the future artifact.
