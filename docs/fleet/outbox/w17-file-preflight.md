# w17-file-preflight outbox

### TO root — file preflight package and required fixture update (2026-10-07)
What: output/in-out file adapter ranges now use d2r_mem_can_access before
synchronous I/O or enumeration. Exact package is in own status. Preserve
inherited dirty adapter changes when integrating.
Why: frozen inherited protected read returned success, trap1, cursor4/count4;
fixed GCC and Clang each pass 313 checks with FALSE/error998/trap0/cursor0/count0.
Snapshot: build/w17-file-preflight/preflight-5a2fpppi.
Blocking: yes for aggregate acceptance. Root/fixture owner must update
 tests/claude_wave4/kernel32_files_test.c protected-read block around lines
396–401 to assert return0/error998/traps0/count0, then line409 cursor9 ->5.
The frozen legacy suite demonstrably fails exactly those two old assertions
(517 checks, 2 failures, 117 shim calls). No peer fixture edit made.
Also update docs/reversing/adapters/KERNEL32_FILES.md protected-output contract
and register tests/astra_wave17/file_access_test.c with the build/test owner.
This package does not claim a green aggregate; w17-world retains sole boot/build.

### TO root — predecessor objections remain outside scope (2026-10-07)
What: w12-adapters status/outbox read in full. Keep unresolved port token and
generation validation, concurrency enforcement, async writable preflight,
event reset, full NTSTATUS mapping, quiescent-reset requirement and DSOUND
pinned SDK/source catalogue provenance with their owners. Prior stale
sync/files aggregate allegation was superseded by predecessor final evidence;
this task does not rerun that aggregate. No winshim/address_space/loader edits.
Why: immediate file output preflight does not establish asynchronous lifetime
or completion correctness. No boot was run; inherited D2.LNG flags2/error126
remains context only, and earlier provider-capacity failures provided no changes.
Blocking: no for this bounded fix; yes for the previously stated broader gates.
