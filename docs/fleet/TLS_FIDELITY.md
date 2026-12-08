# TLS fidelity — winshim TlsAlloc/GetValue/SetValue/Free vs real Win32

Owner: `glm2-tls-fidelity` (wave 44). Evidence harness: `tests/glm_wave2/
tls_fidelity_test.c` (links shipped `winshim.c` + `address_space.c` only;
JSON under `build/glm2-tls-fidelity/`). **winshim.c was not edited** — diffs
below are PROPOSALS for w35-thread-membership. Verdict: **14 PASS / 3 MISMATCH**.

## Stall evidence characterized (frozen reports, never re-run)

`KERNEL32!TlsGetValue` closes the last-calls ring of 64 runs (1958 hits,
28 waves — ADAPTER_DEBT.md). Canonical ring (`build/claude-wave4/boot_runner/
report.json`, `runs[1].parsed.last`):

```
17 TlsAlloc -> 0 ; 18 TlsSetValue(0, 0xfff008e0) -> 1 ; 19 TlsGetValue(0) -> 0xfff008e0
20 GetModuleHandleA(..) -> 0x7c000000 ; 21 GetModuleHandleA(NULL) -> 0x00400000 ; 22 GetProcAddress(..) -> 0
23 TlsGetValue(0) -> 0xfff008e0    (19-22 repeat 8+ times, through seq 57)
```

The sentinel **round-trips exactly** — slot storage works; the loop
alternates TLS reads with failing module/proc probes (R02 reproduces the
class: PASS).

## Real contract (Microsoft Learn / Win32 refs)

- **TlsGetValue** (`processthreadsapi/nf-processthreadsapi-tlsgetvalue`;
  desktop wording on Compact-2013 mirror `ee488590`): *"For Windows
  desktop-based platforms, TlsGetValue sets the last error to NO_ERROR for
  any success, regardless of the return value."* Remarks: minimal validation —
  *"succeeds if dwTlsIndex is in the range 0 through (TLS_MINIMUM_AVAILABLE-1)"*,
  no allocation check. Official sample (`procthread/using-thread-local-storage`)
  keys `if ((lpvData == 0) && (GetLastError() != ERROR_SUCCESS))` off this.
- **TlsSetValue** (`nf-processthreadsapi-tlssetvalue`): stores into the
  *calling thread's* slot; same range-only validation; 0 on failure.
- **TlsAlloc** (`previous-versions/aa908741`): slot NULL for every thread;
  `TLS_OUT_OF_INDEXES` (0xFFFFFFFF) on exhaustion; `TLS_MINIMUM_AVAILABLE`
  ≥ 64; beyond 64 via TEB expansion slots (`winternl.h` x86: `TlsSlots[64]`
  @ 0x0E10, `TlsExpansionSlots` @ 0xF94; 1024 total).
- **TlsFree** (Win32 ref): releases the index for reuse; *"does not free any
  dynamic storage"*; failure code undocumented (kernel32/ReactOS convention:
  `ERROR_INVALID_PARAMETER`).

## Fidelity table (row = harness row; verdict = shipped vs real)

| row | semantic | real Win32 | shipped | verdict |
|---|---|---|---|---|
| R01 | TlsAlloc grants lowest free; fresh slot NULL | yes | grants 0,1; NULL | PASS |
| R02 | boot-ring sentinel round-trip (set 0xFFF008E0, read 3×, TEB word) | returned every read | round-trips | PASS |
| R03 | NULL success ⇒ GetLastError()==NO_ERROR | clear-on-success | stale error survives | **MISMATCH** |
| R04 | non-NULL success ⇒ NO_ERROR | clear-on-success | stale 126 survives | **MISMATCH** |
| R05 | TlsGetValue idx≥64 / 0xFFFFFFFF | NULL | NULL + err 87 | PASS |
| R06 | TlsSetValue idx≥64 | 0 | 0 | PASS |
| R07 | in-range never-allocated index works (range-only validation) | succeeds | succeeds | PASS |
| R08 | TlsFree out-of-range / double-free | 0 | 0 | PASS |
| R09 | TlsFree leaves OTHER threads' slots stale | stale until re-alloc | stale | PASS |
| R10 | freed slot reused lowest-first, re-zeroed | yes | reuse 1; NULL | PASS |
| R11 | per-thread slot isolation (pthread, fresh TEB) | own slot per thread | worker reads NULL | PASS |
| R12 | guest FS:[0xE10] store into ANOTHER thread's (arena) TEB visible to owner | visible | sentinel visible | PASS |
| R13 | TlsAlloc zeroes slot for all existing threads (arena + installed TEBs) | yes | zeroed | PASS |
| R14 | exhaustion at 64 ⇒ TLS_OUT_OF_INDEXES | 0xFFFFFFFF | 0xFFFFFFFF | PASS |
| R15 | grants beyond 64 via expansion slots (1024) | grants 64+ | OUT_OF_INDEXES at 64 | **MISMATCH** (latent) |
| R16 | last error is per-thread (TEB) | isolated | isolated | PASS |

## Root-cause hypotheses for the 64-ring TlsGetValue dominance

| hypothesis | verdict (test-linked, no boot) |
|---|---|
| H1 slot storage broken (wrong/shared TEB) | REFUTED — R02/R11/R12 faithful |
| H2 last-error clear-on-success missing | CONFIRMED divergence (R03/R04); UNPROVEN as spin driver — ring reads return non-NULL, so the `!v && GetLastError()` pattern is not what loops there |
| H3 spin exit depends on the failing GetModuleHandleA/GetProcAddress probes interleaved between reads (Fls*/mscoree class), not on TLS | UNPROVEN (boot lane's to confirm); consistent with the ring: TlsGetValue is faithful every iteration (R02) |
| H4 slot exhaustion | REFUTED — R14; ring uses indexes 0-1 only |
| H5 cross-thread TEB visibility broken | REFUTED — R12/R13 match FS:[0xE10] expectations |
| H6 no expansion slots beyond 64 | CONFIRMED divergence (R15), latent-only |

## Proposed diffs for winshim.c (NOT applied — owner reviews)

P1 — restores the documented NULL-vs-bad-index discriminator (R03/R04 flip
to PASS; `D2R_ERROR_SUCCESS` exists in winshim.h):

```c
--- a/runtime/src/winshim.c  (d2r_TlsGetValue)
 void *d2r_TlsGetValue(uint32_t idx) {
     if (idx >= D2R_TEB_TLS_SLOT_COUNT) {
         d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
         return NULL;
     }
+    /* Win32: "sets the last error to NO_ERROR for any success, regardless
+     * of the return value" (TlsGetValue, processthreadsapi; the MSDN TLS
+     * sample keys (NULL && GetLastError()!=ERROR_SUCCESS) off this). */
+    d2r_SetLastError(D2R_ERROR_SUCCESS);
     shim_lock();
     uint32_t value = teb_current_locked()->tls_slots[idx];
     shim_unlock();
     return (void *)(uintptr_t)value;
 }
```

P2 (low) — conventional failure code on TlsFree (R08's noted gap):

```c
--- a/runtime/src/winshim.c  (d2r_TlsFree)
     shim_unlock();
-    return rc;
+    if (!rc) d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
+    return rc;
```

Not proposed: expansion slots (R15) — zero ring evidence; revisit only if a
guest grants >64. Acceptance: `tls_fidelity_test` exits 0 (17/17 rows). The
added `d2r_SetLastError` is outside the shim lock (`_Thread_local` TEB).
