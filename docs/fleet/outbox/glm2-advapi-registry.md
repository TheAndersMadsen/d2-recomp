# outbox — glm2-advapi-registry (wave 44)

FILES:
- runtime/src/advapi_adapters.c — tier-2 (real-semantics) registry surface
  on a shadow index of the winshim tree; tier-1 bodies behaviorally
  unchanged (invisible index bookkeeping only).
- runtime/include/d2r/advapi_adapters.h — d2r_advapi_ext_register /
  d2r_advapi_ext_entries / d2r_advapi_set_persist / d2r_advapi_import,
  D2R_ADVAPI_EXT_SHIM_COUNT 20, D2R_ERROR_KEY_HAS_CHILDREN 1010,
  D2R_ADVAPI_FAKE_SID.
- tests/glm_wave2/advapi_adapters_test.c — guest-ABI test, phase A
  (tier-1 pins) + phase B (real surface).
- docs/fleet/ADVAPI_ADAPTERS.md — contracts, fidelity rules, coverage.
- docs/fleet/status/glm2-advapi-registry.md, this outbox.
- artifacts (gitignored): build/glm2-advapi-registry/.

VERIFY:
- gcc and clang -std=c11 -Wall -Wextra -Werror, unique dir
  build/glm2-advapi-registry/:
  `advapi tier2: PASS (133 shim calls, 19+20 imports bound)` (both);
  ASan/UBSan/LSan run clean.
- make test-advapi → `advapi adapters: PASS (149 shim calls, 19 imports
  bound)` (existing tier-1 lane, no regression).
- make poc test runtime → exit 0; runtime tail `PASS runtime/winshim`.
- python3 tools/import_census.py → `ADVAPI32.dll imported 21 bound 21
  stub 0 missing 0` (was 5/21 with 16 missing).
- python3 tools/repo_guard.py tree → clean (0 violations).

STATUS: done. All 16 census-missing ADVAPI32 names bound (14 were already
in the committed tier-1 table; +AllocateAndInitializeSid,
+CheckTokenMembership). Enumeration, info-key, deletes, flush
notifications and W parity are real in tier 2; tier-1 legacy behavior is
pinned and unchanged (tests/claude_wave4/advapi_test.c is not mine and
pins delete→ACCESS_DENIED / enum→NO_MORE_ITEMS, so the real surface is an
opt-in second registration, last-wins per d2r_register_shim).

PROPOSALS (files I do not own; exact diffs where small):
1. Makefile — lane for the new test (after the existing test-advapi block,
   ~line 180):
   ```make
   $(BUILD_DIR)/advapi_adapters_test: tests/glm_wave2/advapi_adapters_test.c runtime/src/advapi_adapters.c \
                            $(WINSHIM_SEMANTICS_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
   	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ \
   		tests/glm_wave2/advapi_adapters_test.c runtime/src/advapi_adapters.c \
   		$(WINSHIM_SEMANTICS_SRC) -pthread -lm

   test-advapi-adapters: $(BUILD_DIR)/advapi_adapters_test
   	$(BUILD_DIR)/advapi_adapters_test
   ```
   (and add `test-advapi-adapters` to the aggregate target that runs the
   adapter lanes).
2. docs/reversing/adapters/ADVAPI.md — note under RegDeleteKeyA/
   RegDeleteValueA/RegEnumValueA/RegFlushKey: "legacy pinned bodies;
   d2r_advapi_ext_register() re-registers these names with real semantics
   — see docs/fleet/ADVAPI_ADAPTERS.md".
3. Flip the default to the real surface (orchestrator decision, one
   commit): in runtime/src/advapi_adapters.c point the tier-1 ADV_ROWS
   entries for RegEnumValueA/RegDeleteKeyA/RegDeleteValueA/RegFlushKey at
   the _ext bodies, bump expectations in tests/claude_wave4/advapi_test.c
   (delete-of-existing → ERROR_SUCCESS + gone; enum → real list; delete
   with mirror-known subkeys → 1010), and drop the two-tier split.
4. Platform shell (when it lands): install persistence via
   d2r_advapi_set_persist() and replay boot state via d2r_advapi_import()
   so enumeration sees imported values; raw d2r_registry_import seeding
   stays queryable but is enumeration-invisible (tested, documented).
5. Structural (later): a winshim enumeration primitive
   (d2r_registry_first/next per key) would let the adapter delete the
   shadow index entirely — happy to write the exact diff on request.

NEXT: the shell lane adopting proposals 1+4, or proposal 3 to make the
real registry surface the default everywhere.
