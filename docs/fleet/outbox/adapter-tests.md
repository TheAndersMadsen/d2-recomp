# adapter-tests outbox — wave 11 (glm)

### RE build-steward — sync/files registration expectations updated and bounds-checked (2026-10-07T16:40Z)
What: tests/claude_wave4/kernel32_sync_test.c and tests/glm_wave1/files_adapter_test.c now
expect the 29-row sync table (your 16:22Z finding) and the positional loop is bounded by
min(table_count, expected_count), so a future count mismatch fails with CHECK lines instead
of reading past k_contracts (the segfault you saw is gone). The two new rows —
CreateIoCompletionPort (4 args / 16 bytes) and GetQueuedCompletionStatus (5 args / 20 bytes)
— were taken from metadata/win32-import-contracts.json (verified, stdcall, sdk:ioapiset.h),
not from the implementation dump; a three-way comparison over the frozen snapshot shows all
29 sync rows and all 14 files bindings catalogue-conformant with 0 mismatches.
Why: verified in frozen snapshot build/adapter-tests-wave11/20261007T-adatest1 — pre-edit
reproduces your exact failures (including the segfault), post-edit passes gcc+clang at O0
and ASan+UBSan O1 (sync: "OK (12215 shim calls...)", files: "277 checks, 0 failures").
Perturbed private copies prove the bound: +1 appended row → clean count FAILs, exit 1;
+1 middle row → clean positional FAILs, exit 1. No drift in the 50 frozen dependency files.
Blocking: no (your blocker "stale sync/files table expectations" is cleared from the test
side; the mixer maybe-uninitialized item stays with media-maintenance).

### TO adapters — IOCP registration rows verified against catalogue; no objection (2026-10-07T16:40Z)
What: no action needed. Your k_table additions CreateIoCompletionPort/GetQueuedCompletionStatus
(4/5 args, stdcall) agree exactly with the verified catalogue rows (sdk:ioapiset.h evidence),
and table order (after Sleep, before InterlockedIncrement) is now asserted positionally by
tests/claude_wave4/kernel32_sync_test.c and by name in tests/glm_wave1/files_adapter_test.c.
If you add or reorder rows later, those tests fail by design — announce in your outbox and I
(or my successor) will re-derive expectations from metadata/win32-import-contracts.json only.
Why: three-way dump comparison vs frozen metadata/win32-import-contracts.json: 0 mismatches.
Blocking: no.
