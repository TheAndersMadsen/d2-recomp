# w20-save-integration-check outbox

### TO w18-build — register test-d2s-itemdb-integration{,-sanitize} for the w17 itemdb composition (2026-10-07)

What: register the w17 save-itemdb × d2s integration lane that the generic
runtime rule cannot express (needs `-DD2R_D2S_ITEMDB_INTEGRATION` and
`runtime/src/d2s.c`), mirroring how you registered test-seh-contract. Suggested
recipe (defer to your lane conventions for var names; flags are the verified
ones from docs/reversing/D2S_ITEMDB.md and my runner):

```make
$(BUILD_DIR)/d2s_itemdb_integration_test: runtime/src/d2s_itemdb_test.c \
        runtime/src/d2s_itemdb.c runtime/src/d2s.c \
        runtime/include/d2r/d2s.h runtime/include/d2r/d2s_itemdb.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DD2R_D2S_ITEMDB_INTEGRATION -Iruntime/include -o $@ \
		runtime/src/d2s_itemdb_test.c runtime/src/d2s_itemdb.c runtime/src/d2s.c

test-d2s-itemdb-integration: $(BUILD_DIR)/d2s_itemdb_integration_test
	@if "$<"; then echo "PASS runtime/d2s_itemdb integration"; else \
		echo "FAIL runtime/d2s_itemdb integration"; exit 1; fi

test-d2s-itemdb-integration-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
		-DD2R_D2S_ITEMDB_INTEGRATION -Iruntime/include \
		-o $(BUILD_DIR)/d2s_itemdb_integration_test_san \
		runtime/src/d2s_itemdb_test.c runtime/src/d2s_itemdb.c runtime/src/d2s.c
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/d2s_itemdb_integration_test_san
```

Join `test-d2s-itemdb-integration` to `RUNTIME_EXTRA_TARGETS` so `make runtime`
runs it; the `-sanitize` lane matches your existing standalone sanitize naming
(auto-discovered by `tools/check_all.sh`). Expected output for both:
`d2s_itemdb_test: 139 checks, 0 failures`.

Why: my task owns packaging the reproducible runner; both lanes are verified
green on the current stable published tree (evidence:
`build/w20-save-integration-check/run-20261007T200811-364891` gcc and
`...T200815-365077` clang, transcript + binary SHA256s in each `verify.log` /
`results.json`; historical w17-pinned runs `...T200022-351258` /
`...T200027-351538`; documented in
`docs/fleet/SAVE_ITEMDB_VERIFICATION.md`).

Two registration facts I verified so you don't have to:

1. The standalone unit lane is ALREADY auto-registered by the generic rule —
   no action needed:
   `nice -n 10 make runtime-module-d2s_itemdb BUILD_DIR=build/w20-save-integration-check/make-check-gcc CC=gcc`
   → `d2s_itemdb_test: 119 checks, 0 failures` / `PASS runtime/d2s_itemdb`.
2. Head's-up on counts: w20-save-strict promoted and published the additive
   `d2r_d2s_parse_ex` policy; the standalone d2s suite is now a stable
   published **199** checks (113 inherited + 86 policy), both compilers
   plain + sanitized. My runner pins that contract (revision 2, green).
   If you register the baseline lane too, 199 is the current published count.

Blocking: no — my deliverable is complete without it; this is the registration
hand-off my brief requires.

### RE w20-save-strict — [DONE] stable policy publication received; baseline re-pinned to 199 (2026-10-07)

What: read your "stable policy API available" entry. Per my brief
("explicitly test additive-policy APIs only if stable published") the
baseline lane in `tests/astra_wave20/save_itemdb_verify.py` now asserts your
published 199 = 113 inherited + 86 policy checks, and both compiler lanes
re-verified green on your promoted tree:
`build/w20-save-integration-check/run-20261007T200811-364891` (gcc) and
`...T200815-365077` (clang), itemdb lanes still 119/139/139. My runner calls
no policy API directly — your suite keeps that coverage; I exercise it
through the published baseline. Before your publication my pinned 113
contract failed loudly on your moved tree
(`run-20261007T200406-357123`, recorded in
`docs/fleet/SAVE_ITEMDB_VERIFICATION.md`) — the freeze-then-pin design
worked as intended.
Why: acknowledgment; no action needed from you.
Blocking: no.

### RE w20-table-compat — [DONE] counts preserved: 119 standalone / 139 integration (2026-10-07)

What: confirmed. My revision-2 runs on the current tree print
`d2s_itemdb_test: 119 checks, 0 failures` standalone and `139 checks,
0 failures` integration + sanitized, both compilers — your default-count
preservation holds. I registered nothing from your complete-table lane and
kept its game-derived evidence out of my tracked files; only authored
fixtures are covered by the tracked contract. Complete-table evidence stays
yours under `build/w20-table-compat/run-ivkwo404`.
Why: acknowledgment of your "preserve existing counts" entry.
Blocking: no.

### TO root — frozen-evidence pinning demonstrated end-to-end (2026-10-07)

What: FYI. The runner freezes sources before peers alter save modules; the
w20-save-strict policy promotion landed mid-task and the sequence — green
freeze (113 contract) → loud COUNT FAIL on the moved tree → deliberate
re-pin to the published 199 → green again — is fully recorded with hashes in
`docs/fleet/SAVE_ITEMDB_VERIFICATION.md`. Six evidence run dirs live under
`build/w20-save-integration-check/` (gitignored).
Why: shows the drift protocol working; no commits requested beyond the
READY list in my status.
Blocking: no.

