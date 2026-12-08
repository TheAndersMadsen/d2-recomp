# GETPROCADDRESS_FIDELITY.md — GetModuleHandleA + GetProcAddress vs real Win32

Owner: `glm2-getprocaddress-fidelity` (wave 44). Harness:
`tests/glm_wave2/getprocaddress_fidelity_test.c` — drives the SHIPPED pair the
only guest-faithful way: a synthetic PE imports
`KERNEL32!GetModuleHandleA/!GetProcAddress/!GetTickCount/!#5`, the dispatcher
binds the registered `misc_adapters.c` shims through real IAT thunks, and the
test reads EAX + the guest TEB last-error word (FS:[0x34]). JSON under
`build/glm2-getprocaddress/getprocaddress-fidelity-<pid>/`. Link set = the
misc lane's (MISC.md): misc_adapters + winshim + user32shim + dispatch + cpu
+ pe_image + address_space. Verdict: **8/8 PASS on the current tree — the
pair is already Win32-faithful on every CRT-critical row. Both prime suspects
of the Fls-lane handback are REFUTED; no production diff is owed.**

## 1. Why this pair matters

The frozen stall ring (`build/claude-wave4/boot_runner/report.json`
`runs[1].parsed.last`, FLS_FAMILY.md §3) is the static CRT's Fls/EncodePointer
detection block: `GetModuleHandleA("KERNEL32.DLL") -> 0x7c000000`,
`GetModuleHandleA(NULL) -> 0x00400000`,
`GetProcAddress(k32, "FlsAlloc"/.../"EncodePointer") -> 0`, forever. The
hypothesis under test: the probe outcome misleads the CRT because our failing
`GetProcAddress` leaves a stale/zero last error (vs XP's 127) or our
`GetModuleHandleA` handles are inconsistent with real truthiness.

## 2. Real contract (Microsoft Learn, libloaderapi + errhandlingapi)

- **GetProcAddress**: NULL on failure; "To get extended error information,
  call GetLastError." The observed NT-family failure code is
  `ERROR_PROC_NOT_FOUND` (127, System Error Codes; ReactOS kernel32
  loader.c maps STATUS_PROCEDURE_NOT_FOUND → 127). Ordinals: "must be in
  the low-order word; the high-order word must be zero."
- **GetModuleHandleA**: "returns a handle to a mapped module without
  incrementing its reference count"; NULL on failure + extended error —
  `ERROR_MOD_NOT_FOUND` (126). MSDN warns: never FreeLibrary such a handle.
- **GetLastError remarks** (the discriminator law): functions NOT documented
  to set the last-error code leave "simply the most recent last-error code
  to have been set". So stale-surviving errors on SUCCESS are faithful, and
  the CRT pattern (`pfn = GetProcAddress(...); if (!pfn && ...)`) only
  discriminates correctly when FAILING paths deterministically overwrite
  with 126/127.
- **CRT probe block** (VC9/VC10-era static CRT, high-confidence knowledge —
  FLS_FAMILY §3): `h = GetModuleHandleA("KERNEL32.DLL")`; probe
  FlsAlloc/FlsGetValue/FlsSetValue/FlsFree/EncodePointer; on any NULL take
  the XP-era fallback (emulated FLS over TlsAlloc + XOR cookie for
  EncodePointer). Our deny policy (`policy_denied`, misc_adapters.c) makes
  the fallback engage by design — the game must NOT get native Fls*/EncodePointer.

## 3. Fidelity table (rows = harness rows, current shipped tree)

| row | semantic | real Win32 | shipped | verdict |
|---|---|---|---|---|
| R01 | GMHA known module: nonzero, stable, case/path-insensitive; LE on success | nonzero stable handle; LE untouched (not documented to set) | stable 0x7C.. handle; poisoned 126 survives | PASS |
| R02 | GMHA(NULL) / "Game.exe": process-image handle truthiness | nonzero, never a DLL pseudo base | 0x00400000 = D2R_MODULE_HANDLE (ring seq-21 parity) | PASS |
| R03 | GMHA unknown ("mscoree.dll" class) | NULL + 126 | 0 + 126, deterministic across repeats | PASS |
| R04 | GPA present export (registered surface) | address; LE untouched on success; callable | own IAT thunk; stale 127 survives; guest-callable | PASS |
| R05 | GPA probe absent: FlsAlloc/GetValue/SetValue/Free/EncodePointer | NULL + 127 every time | 0 + 127 for all five, from a poisoned-0 start | PASS |
| R06 | GPA ordinal surface: present #5 / absent #4242 / #0 | address / 0+127 / 0+127 | thunk / 0+127 / 0+127 | PASS |
| R07 | the ring interleave ×3: TlsGetValue(0)→GMHA(k32)→GMHA(NULL)→5 probes | every failing probe leaves exactly 127 | 3 rounds, deterministic 127 (TlsGetValue clears to 0 — TLS P1) | PASS |
| R08 | GPA non-module handle: presence-check ordering | NULL (code undocumented; module-not-found convention) | 0 + 126 — module presence checked before proc lookup | PASS |

## 4. Root cause — verdicts (test-linked)

| hypothesis | verdict |
|---|---|
| H-A failing GetProcAddress leaves stale/0 last error, spinning the CRT's retry | **REFUTED** for the current tree — R05/R07: deterministic 127 from any poisoned start |
| H-B GetModuleHandleA nonzero-handle inconsistency vs real Win32 | **REFUTED** — R01/R02: stable nonzero handles, values ring-identical (0x7c000000 / 0x00400000) |
| H-C pseudo-handle provenance drift (FLS_FAMILY §5 item 3: "live tree may answer differently") | **REFUTED** — the live pair answers the frozen ring exactly; no drift since the ring was captured |
| H-D the probe pair is the spin driver at all | **WEAKENED, UNPROVEN**: with 126/127 discipline confirmed AND TlsGetValue clear-on-success applied (TLS P1), every CRT discriminator sees XP-consistent values. Remaining candidates are FLS_FAMILY §5 items 1–2 (EncodePointer XOR-emulation state; the emulated-FLS slot-0 contract holding a function pointer) — boot lane's to confirm |
| H-E forwarder-export gap in k32_GetProcAddress (real GPA resolves forwarders; ours returns 0+127) | LATENT, not owed — pe.py census: 24 exports in 1.14d / 23 in 1.14b Game.exe, **0 forwarders** in both |
| H-F deny-policy bypass via KERNEL32 ordinal (name policy checked only on the by-name path) | LATENT, not owed — KERNEL32 carries zero ordinal thunks in both shipped images (FLS_FAMILY §1) |

## 5. Diffs owed: NONE — acceptance gate is the deliverable

Characterization found both named suspects already fixed in the live tree:
the failing paths set exactly 126/127 (misc_adapters.c `module_fail` /
`proc_result`, lines 210-216 / 453-460: `if (!addr) d2r_SetLastError(err)`)
and presence is checked before procedure lookup (`module_of_handle_locked`
before `find_thunk_locked`, lines 496-512). Success paths leave the last
error stale — which is the documented Win32 behavior for these two APIs, so
no clear-on-success diff is owed either (contrast TLS_FIDELITY.md P1, which
was owed and is applied in winshim.c).

**Gate semantics** (mirrors tls-fidelity, plus skip-tolerance):
- exit 0 + `8/8 rows match` = pair faithful (current tree: green);
- exit 1 + MISMATCH rows = a regression against the contract — the diff to
  restore lives in misc_adapters.c (terminal-owned: exact patch in this doc
  on request) or winshim.c (w35-thread-membership);
- exit 0 + `SKIP ...` = surface unreachable in the current build (load,
  registration, inventory, or thunk-resolution failure; reason printed and
  written as `"skip"` in report.json — proven by runs
  getprocaddress-fidelity-930592/-931249 during bring-up).

## 6. Evidence index

- `tests/glm_wave2/getprocaddress_fidelity_test.c` — gcc and clang builds
  `-Wall -Wextra -Werror` clean; row tables byte-identical; 8/8 PASS, exit 0.
- Frozen ring: `build/claude-wave4/boot_runner/report.json`
  `runs[1].parsed.last`; string block 1.14b 0x006F3EBC..0x006F3F0C
  (names only, no Blizzard bytes).
- Forwarder/ordinal census: `tools/recomp/pe.py` `exports()`/`imports()` on
  the two private images (counts only).
- Cross-refs: docs/fleet/FLS_FAMILY.md (§5 handback items 1/3 resolved
  here), docs/fleet/TLS_FIDELITY.md (P1 applied; R07 pins the interleave),
  docs/fleet/ADAPTER_DEBT.md (GetModuleHandleA hotspot row: the mscoree→NULL
  126 path is faithful per R03; the LoadLibraryExA("D2.LNG") side belongs to
  the exit-boundary lane).
