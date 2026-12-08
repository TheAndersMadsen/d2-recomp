# status — glm2-getprocaddress-fidelity (wave 44)

Date: 2026-10-08. Lane: TLS_FIDELITY-style characterization of the
module-resolution pair (GetModuleHandleA + GetProcAddress) behind the CRT
Fls/EncodePointer probe ring. misc_adapters.c is terminal-owned (exact-diff
rights, none needed); winshim.c is w35-thread-membership (proposals only).
No boot, no git writes, production sources untouched.

## Done

- `tests/glm_wave2/getprocaddress_fidelity_test.c` — 8-row characterization
  harness linking ONLY shipped sources (the misc-lane link set from
  docs/reversing/adapters/MISC.md). Drives the pair the guest-faithful way:
  synthetic PE imports KERNEL32!GetModuleHandleA/!GetProcAddress/!GetTickCount
  /!#5; dispatcher binds the registered misc adapters through real IAT
  thunks; rows inspect EAX and the guest TEB last-error word. Unique
  evidence dirs build/glm2-getprocaddress/getprocaddress-fidelity-<pid>/.
  Skip-tolerant: unreachable surface → SKIP + exit 0 with evidence (two
  such runs happened organically during bring-up and are on disk).
- `docs/fleet/GETPROCADDRESS_FIDELITY.md` — 107 lines: MSDN citations
  (GetProcAddress NULL+127 convention, GetModuleHandleA uncounted nonzero
  handle + 126, the GetLastError remarks law), fidelity table, six
  test-linked verdicts.
- Verdict: **8/8 PASS today — no production diff is owed.** H-A (stale/0
  last error on failing GetProcAddress) and H-B (handle inconsistency) are
  REFUTED for the current tree: failing paths set deterministic 126/127,
  success paths preserve stale errors exactly like real Win32, presence is
  checked before procedure lookup, and the live answers to the frozen ring
  are ring-identical (0x7c000000 / 0x00400000). This also closes
  FLS_FAMILY.md §5 item 3 (pseudo-handle provenance drift: none).

## Evidence (exact commands in outbox)

gcc + clang `-std=c11 -Wall -Wextra -Werror` clean; row tables
byte-identical; `getprocaddress-fidelity: 8/8 rows match the real Win32
contract; 0 mismatch(es)`, exit 0. `make poc test runtime` exit 0 (all
`PASS runtime/*`; the three pre-existing `tbl_test.c:141` FAIL lines are
inside the passing tbl suite, untouched by this lane — its files are not in
any link set this lane builds).
`python3 tools/repo_guard.py tree` → clean, 0 violations.

## Handback

The boot lane should re-run the canonical ring on the CURRENT tree before
designing a spin fix: both module-pair suspects are now refuted
(test-linked), and TlsGetValue clear-on-success (TLS P1) is applied, so the
remaining spin candidates are FLS_FAMILY §5 items 1–2 (EncodePointer
XOR-emulation state; emulated-FLS slot-0 function-pointer contract).
