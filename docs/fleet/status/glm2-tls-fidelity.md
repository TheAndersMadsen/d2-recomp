# status — glm2-tls-fidelity (wave 44)

Date: 2026-10-08. Lane: characterize the TLS fidelity gap behind the
64-run TlsGetValue stall rings; evidence + proposals only (winshim.c is
read-only here, owned by w35-thread-membership). No boot, no git writes.

## Done

- `tests/glm_wave2/tls_fidelity_test.c` — 17-row characterization harness
  linking ONLY shipped `runtime/src/winshim.c` + `runtime/src/address_space.c`
  (+ local `d2r_thread_entry_hook` stub, same convention as
  `winshim_layout_test.c`/`virtualalloc_reserve_test.c`). Pins shipped
  behavior against the documented Win32 contract row by row: alloc/zero/
  reuse/exhaustion (R01, R10, R13, R13b, R14), the boot-ring sentinel
  round-trip class (R02), the documented clear-on-success last-error
  contract incl. the MSDN-sample `!v && GetLastError()` pattern (R03, R04),
  out-of-range + range-only-validation + TlsFree quirks (R05-R08), TEB-mode
  cross-thread FS:[0xE10] stores through the arena guard with a live
  foreign thread (R12), per-thread isolation of slots and last error
  (R11, R16), expansion-slot latency (R15). Writes per-run JSON under
  unique `build/glm2-tls-fidelity/tls-fidelity-<pid>/` dirs. Exit 0 only
  at 17/17 (today 1 — intentional acceptance gate for the fix lane).
- `docs/fleet/TLS_FIDELITY.md` — 110 lines: contract citations (MSDN
  TlsGetValue clear-on-success + range-only validation; TlsAlloc
  TLS_MINIMUM_AVAILABLE/expansion; TlsFree quirks), the full fidelity
  table (14 PASS / 3 MISMATCH), six root-cause hypotheses with
  test-linked verdicts, and two exact fenced diffs for winshim.c.
- Root cause: the frozen ring (`build/claude-wave4/boot_runner/report.json`
  `runs[1].parsed.last` seq 17-57) shows the sentinel 0xfff008e0
  round-tripping CORRECTLY — winshim slot storage is exonerated
  (H1/H4/H5 REFUTED by R02/R11/R12/R14). Confirmed real divergences:
  TlsGetValue does not set NO_ERROR on success (R03/R04) and no
  expansion slots past 64 (R15, latent). The spin itself is most
  consistent with the failing GetModuleHandleA/GetProcAddress probes
  interleaved between reads (H3, UNPROVEN — boot lane's to confirm).

## Evidence (exact commands in outbox)

gcc + clang `-std=c11 -Wall -Wextra -Werror` builds clean; both produce
byte-identical tables: `14/17 rows match the real Win32 contract;
3 mismatch(es)` (R03, R04, R15). `make poc test runtime` exit 0.
`python3 tools/repo_guard.py tree` clean.

## Limits

Static characterization only — no boot was run, so hypothesis H3 (probe-
driven spin) stays UNPROVEN; the sentinel 0xfff008e0's guest-side meaning
(CRT/Storm cookie) was not decoded. R15's expansion-slot divergence is
latent: ring evidence shows only indexes 0-1 in use.
