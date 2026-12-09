# d2-recomp — build & test driver
#
# Convention: production code in runtime/src/*.c (no main), standalone tests
# in runtime/src/*_test.c (each has main). `make runtime` builds and runs all
# of them automatically — new tests are picked up with no Makefile changes.
PYTHON ?= python3
CC     ?= cc
CFLAGS ?= -std=c11 -O0 -g -Wall -Wextra -Werror
BUILD_DIR ?= build
export CC CFLAGS BUILD_DIR
# Python helpers may still use build/: check_all.sh runs them in private snapshots.

RUNTIME_TEST_SRC := $(wildcard runtime/src/*_test.c)
RUNTIME_MODULES := $(sort address_space $(patsubst runtime/src/%_test.c,%,$(RUNTIME_TEST_SRC)))
RUNTIME_MODULE_TARGETS := $(addprefix runtime-module-,$(RUNTIME_MODULES))

.PHONY: all poc test test-recomp test-shift test-threads test-x87 test-asset-io test-asset-io-sanitize test-menu-native test-winshim-layout test-winshim-semantics test-winshim-semantics-sanitize test-advapi test-kernel32-text test-kernel32-text-sanitize test-kernel32-sync test-kernel32-sync-sanitize test-kernel32-sync-tsan test-kernel32-files test-kernel32-files-sanitize test-gdi32 test-gdi32-sanitize test-boot-tools test-dispatch-contracts test-dispatch-contracts-sanitize test-integer-flags test-integer-flags-unicorn game game-proof runtime host clean

# Group targets below recurse with -k so one failing member cannot hide its
# siblings' results; the aggregate still exits nonzero after everything ran.
all:
	+@$(MAKE) --no-print-directory -k poc test runtime host

.PHONY: test-sockets test-sockets-sanitize test-fp80 test-fp80-sanitize
.PHONY: test-memory-lifecycle test-memory-lifecycle-sanitize
.PHONY: test-kernel32-boot test-kernel32-boot-sanitize
.PHONY: test-virtualalloc-reserve test-virtualalloc-reserve-sanitize
.PHONY: test-audio-stubs test-audio-stubs-sanitize

## M0 spike: hand-assembled x86 → lifted C → native binary → fib(10)=55
poc:
	$(PYTHON) tools/recomp/lift_poc.py --self-test

## PE32 parser self-test (synthetic in-memory PE); every member runs even if
## an earlier one fails, and any failure fails the aggregate.
test:
	@failed=0; $(PYTHON) tools/recomp/test_pe.py || failed=1; \
	$(PYTHON) tools/recomp/test_import_contracts.py || failed=1; \
	$(PYTHON) tests/glm_wave1/abi_contract_test.py || failed=1; \
	$(PYTHON) tools/recomp/test_boot_trace.py || failed=1; \
	$(PYTHON) tools/test_mpq.py || failed=1; \
	$(PYTHON) tools/test_intake.py || failed=1; \
	$(PYTHON) -m unittest tests.test_third_party || failed=1; \
	D2R_RESTORE_TEST_DIR=$(BUILD_DIR)/restore-game-data-tests $(PYTHON) tools/first_run/restore_game_data_test.py || failed=1; \
	$(PYTHON) tools/fleet/test_game_control_addrs.py || failed=1; \
	$(PYTHON) tests/w95/cdkey_test.py || failed=1; \
	$(PYTHON) tests/w95/mpq_write_test.py || failed=1; \
	D2R_READLOG_TEST_DIR=$(BUILD_DIR)/read-log-tests $(PYTHON) tests/w95/read_log_test.py || failed=1; \
	$(MAKE) --no-print-directory -k test-boot-tools || failed=1; \
	exit $$failed

## Synthetic lifter semantics + independent native-behavior regressions
test-recomp: | $(BUILD_DIR)
	$(PYTHON) tools/recomp/test_pcodelift.py
	$(PYTHON) tools/recomp/test_pcodelift_regressions.py
	$(PYTHON) tools/recomp/test_shift_flags.py
	$(PYTHON) tools/recomp/test_build_game.py
	$(PYTHON) tools/recomp/difftest/repros.py
	$(PYTHON) tools/recomp/difftest/test_difftest.py
	$(PYTHON) tools/recomp/test_x87_regressions.py --ubsan on

## Defined x86 shift flags against actual instructions in Unicorn
test-shift: | $(BUILD_DIR)
	$(BUILD_DIR)/venv/bin/python tools/recomp/test_shift_flags.py --unicorn

## Supported x87 bridge behavior; prints the retained approximation gaps
test-x87: | $(BUILD_DIR)
	$(PYTHON) tools/recomp/test_x87_regressions.py --ubsan on

## Optional real-game build (requires the user's private PE and Ghidra export)
game: | $(BUILD_DIR)
	$(PYTHON) tools/recomp/build_game.py

## Compare selected existing-library chains against Unicorn with import doubles
game-proof: | $(BUILD_DIR)
	$(PYTHON) tools/recomp/build_game.py --proof-only

## Build & run every runtime self-test
RUNTIME_EXTRA_TARGETS := test-threads test-asset-io test-winshim-layout test-winshim-semantics test-virtualalloc-reserve test-advapi test-kernel32-text test-kernel32-boot test-kernel32-sync test-kernel32-files test-file-access test-gdi32 test-sockets test-winsock test-fp80 test-audio-stubs test-dispatch-contracts test-memory-lifecycle test-memory-access test-seh-contract test-storm-harness test-network-policy test-retail-time test-translated-module test-trust-env
.PHONY: $(RUNTIME_MODULE_TARGETS) runtime-sanitize
runtime:
	+@$(MAKE) --no-print-directory -k $(RUNTIME_EXTRA_TARGETS) $(RUNTIME_MODULE_TARGETS)

# Build and execute separately per module. A compile failure cannot prevent
# healthy modules from running, and any failure still fails the aggregate.
$(RUNTIME_MODULE_TARGETS): runtime-module-%: $(BUILD_DIR)/%_test
	@if "$<"; then \
		echo "PASS runtime/$*"; else echo "FAIL runtime/$*"; exit 1; fi

SANITIZE_FLAGS := -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
runtime-sanitize:
	+@ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(MAKE) --no-print-directory -k $(RUNTIME_MODULE_TARGETS) \
		BUILD_DIR="$(BUILD_DIR)/sanitize" CFLAGS="$(CFLAGS) $(SANITIZE_FLAGS)"

## Guest thread return/ExitThread cleanup, callbacks and deferred cancellation
test-threads: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -fno-strict-aliasing -Iruntime/include -o $(BUILD_DIR)/thread_cleanup_test \
		tests/glm_wave1/thread_cleanup_test.c runtime/src/dispatch.c runtime/src/cpu.c \
		runtime/src/address_space.c runtime/src/pe_image.c runtime/src/winshim.c -pthread -lm
	$(BUILD_DIR)/thread_cleanup_test

## Native archive overlay: authored MPQ fixtures, handles and concurrent reads
ASSET_IO_TEST_SRC := tests/claude_wave4/asset_io_test.c runtime/src/asset_io.c runtime/src/mpq.c
ASSET_IO_TEST_HDRS := runtime/include/d2r/asset_io.h runtime/include/d2r/mpq.h

$(BUILD_DIR)/asset_io_test: $(ASSET_IO_TEST_SRC) $(ASSET_IO_TEST_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -pedantic -Iruntime/include -o $@ $(ASSET_IO_TEST_SRC) -lz -lbz2 -pthread

test-asset-io: $(BUILD_DIR)/asset_io_test
	$(BUILD_DIR)/asset_io_test $(BUILD_DIR)/asset_io_fixtures

test-asset-io-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -pedantic -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include \
		-o $(BUILD_DIR)/asset_io_test_san $(ASSET_IO_TEST_SRC) -lz -lbz2 -pthread
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/asset_io_test_san $(BUILD_DIR)/asset_io_san_fixtures

## Optional SDL3 viewer test with synthetic archives and independent pixels
test-menu-native: | $(BUILD_DIR)
	$(PYTHON) -I tests/claude_wave4/menu_native_archive_test.py --no-real --out $(BUILD_DIR)/menu_native_archive

## Win32 structure extents and allocation boundaries; exit 77 is not a pass
$(BUILD_DIR)/winshim_layout_test: tests/glm_wave1/winshim_layout_test.c runtime/src/winshim.c \
                         runtime/src/address_space.c runtime/include/d2r/winshim.h \
                         runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -pedantic -Iruntime/include -o $@ $(filter %.c,$^) -pthread -lm

test-winshim-layout: $(BUILD_DIR)/winshim_layout_test
	$(BUILD_DIR)/winshim_layout_test

## Allocation, registry, direct-FS TLS reuse and raw-file regression checks
WINSHIM_SEMANTICS_SRC := runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
                         runtime/src/pe_image.c runtime/src/address_space.c
WINSHIM_SEMANTICS_HDRS := $(wildcard runtime/include/d2r/*.h)

$(BUILD_DIR)/winshim_semantics_test: tests/astra_wave2/winshim_semantics_test.c \
                             $(WINSHIM_SEMANTICS_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ \
		tests/astra_wave2/winshim_semantics_test.c $(WINSHIM_SEMANTICS_SRC) -pthread -lm

test-winshim-semantics: $(BUILD_DIR)/winshim_semantics_test
	mkdir -p $(BUILD_DIR)/winshim_semantics_fixtures
	$(BUILD_DIR)/winshim_semantics_test $(BUILD_DIR)/winshim_semantics_fixtures

test-winshim-semantics-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include \
		-o $(BUILD_DIR)/winshim_semantics_test_san tests/astra_wave2/winshim_semantics_test.c \
		$(WINSHIM_SEMANTICS_SRC) -pthread -lm
	mkdir -p $(BUILD_DIR)/winshim_semantics_san_fixtures
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/winshim_semantics_test_san $(BUILD_DIR)/winshim_semantics_san_fixtures

## Metadata-only reservations, bounded commits and retained failure ownership
VIRTUALALLOC_RESERVE_SRC := tests/astra_wave5/virtualalloc_reserve_test.c runtime/src/winshim.c runtime/src/address_space.c
VIRTUALALLOC_RESERVE_WRAPS := $(foreach fn,malloc realloc sysconf mmap madvise mprotect d2r_mem_map d2r_mem_protect d2r_mem_unmap,-Wl,--wrap=$(fn))
# Exercise native pages and the other grouping through the authored shadow model.
VIRTUALALLOC_MODEL_PAGE ?= $(shell $(PYTHON) -c 'import os; print(16384 if os.sysconf("SC_PAGE_SIZE") == 4096 else 4096)')

$(BUILD_DIR)/virtualalloc_reserve_test: $(VIRTUALALLOC_RESERVE_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -Iruntime/include -o $@ $(VIRTUALALLOC_RESERVE_SRC) $(VIRTUALALLOC_RESERVE_WRAPS) -pthread

test-virtualalloc-reserve: $(BUILD_DIR)/virtualalloc_reserve_test
	$(BUILD_DIR)/virtualalloc_reserve_test
	$(BUILD_DIR)/virtualalloc_reserve_test $(VIRTUALALLOC_MODEL_PAGE)

test-virtualalloc-reserve-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include \
		-o $(BUILD_DIR)/virtualalloc_reserve_test_san $(VIRTUALALLOC_RESERVE_SRC) $(VIRTUALALLOC_RESERVE_WRAPS) -pthread
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/virtualalloc_reserve_test_san
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/virtualalloc_reserve_test_san $(VIRTUALALLOC_MODEL_PAGE)

$(BUILD_DIR)/advapi_adapter_test: tests/claude_wave4/advapi_test.c runtime/src/advapi_adapters.c \
                         $(WINSHIM_SEMANTICS_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ \
		tests/claude_wave4/advapi_test.c runtime/src/advapi_adapters.c \
		$(WINSHIM_SEMANTICS_SRC) -pthread -lm

test-advapi: $(BUILD_DIR)/advapi_adapter_test
	$(BUILD_DIR)/advapi_adapter_test

## Guest text imports: baseline behavior, repaired semantics and exact ABI rows
KERNEL32_TEXT_TEST_SRC := runtime/src/kernel32_text_adapters.c runtime/src/winshim.c \
                          runtime/src/dispatch.c runtime/src/cpu.c \
                          runtime/src/pe_image.c runtime/src/address_space.c
KERNEL32_TEXT_TEST_HDRS := $(wildcard runtime/include/d2r/*.h)

$(BUILD_DIR)/kernel32_text_adapter_test: tests/claude_wave4/kernel32_text_test.c \
                                $(KERNEL32_TEXT_TEST_SRC) $(KERNEL32_TEXT_TEST_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ \
		tests/claude_wave4/kernel32_text_test.c $(KERNEL32_TEXT_TEST_SRC) -pthread -lm

$(BUILD_DIR)/kernel32_text_semantics_test: tests/astra_wave2/text_semantics_test.c \
                                  tests/claude_wave4/kernel32_text_test.c \
                                  $(KERNEL32_TEXT_TEST_SRC) $(KERNEL32_TEXT_TEST_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ \
		tests/astra_wave2/text_semantics_test.c $(KERNEL32_TEXT_TEST_SRC) -pthread -lm

.PHONY: runtime-extra-text-basic runtime-extra-text-semantics
test-kernel32-text:
	+@$(MAKE) --no-print-directory -k runtime-extra-text-basic runtime-extra-text-semantics

runtime-extra-text-basic: $(BUILD_DIR)/kernel32_text_adapter_test
	@failed=0; $(BUILD_DIR)/kernel32_text_adapter_test || failed=1; \
		$(PYTHON) -I tests/claude_wave4/kernel32_text_contract_check.py $(BUILD_DIR)/kernel32_text_adapter_test || failed=1; exit $$failed

runtime-extra-text-semantics: $(BUILD_DIR)/kernel32_text_semantics_test
	@failed=0; $(BUILD_DIR)/kernel32_text_semantics_test || failed=1; \
		$(PYTHON) -I tests/claude_wave4/kernel32_text_contract_check.py $(BUILD_DIR)/kernel32_text_semantics_test || failed=1; exit $$failed

test-kernel32-text-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include \
		-o $(BUILD_DIR)/kernel32_text_semantics_test_san tests/astra_wave2/text_semantics_test.c \
		$(KERNEL32_TEXT_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/kernel32_text_semantics_test_san
	$(PYTHON) -I tests/claude_wave4/kernel32_text_contract_check.py $(BUILD_DIR)/kernel32_text_semantics_test_san

## Verified console, diagnostic and exception-policy imports needed during boot
KERNEL32_BOOT_TEST_SRC := tests/glm_wave1/boot_import_test.c runtime/src/kernel32_boot_adapters.c $(WINSHIM_SEMANTICS_SRC)

$(BUILD_DIR)/kernel32_boot_adapter_test: $(KERNEL32_BOOT_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ $(KERNEL32_BOOT_TEST_SRC) -pthread -lm

test-kernel32-boot: $(BUILD_DIR)/kernel32_boot_adapter_test
	$(BUILD_DIR)/kernel32_boot_adapter_test
	$(BUILD_DIR)/kernel32_boot_adapter_test --dump > $(BUILD_DIR)/kernel32_boot_registrations.txt
	$(PYTHON) -I -c "import json; rows=[line.split() for line in open('$(BUILD_DIR)/kernel32_boot_registrations.txt')]; catalogue={(c['dll'].lower(), c['symbol']):c for c in json.load(open('metadata/win32-import-contracts.json'))['contracts'] if c.get('ordinal',0)==0}; assert len(rows)==14 and len({(dll.lower(),name) for dll,name,size,conv in rows})==14; assert all(catalogue[dll.lower(),name]['status']=='verified' and catalogue[dll.lower(),name]['calling_convention']==conv=='stdcall' and catalogue[dll.lower(),name]['stack_bytes']==int(size) for dll,name,size,conv in rows); print('kernel32_boot: 14/14 verified catalogue rows agree')"

test-kernel32-boot-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/kernel32_boot_adapter_test_san $(KERNEL32_BOOT_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/kernel32_boot_adapter_test_san

## Authored boot-runner fixtures; requires no private game input
test-boot-tools: | $(BUILD_DIR)
	$(PYTHON) -B tests/claude_wave4/boot_runner_test.py
	$(PYTHON) -B tests/glm_wave1/boot_probe_test.py

## Event coordination, verified Interlocked registrations and shared LOCK
KERNEL32_SYNC_TEST_SRC := tests/claude_wave4/kernel32_sync_test.c runtime/src/kernel32_sync_adapters.c $(WINSHIM_SEMANTICS_SRC)
KERNEL32_SYNC_RACE_SRC := tests/glm_wave1/sync_adapter_test.c $(WINSHIM_SEMANTICS_SRC)

$(BUILD_DIR)/kernel32_sync_adapter_test: $(KERNEL32_SYNC_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ $(KERNEL32_SYNC_TEST_SRC) -pthread -lm

# The race test includes the implementation; keep it a dependency, not a second object.
$(BUILD_DIR)/kernel32_sync_race_test: $(KERNEL32_SYNC_RACE_SRC) runtime/src/kernel32_sync_adapters.c $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ $(KERNEL32_SYNC_RACE_SRC) -pthread -lm

.PHONY: runtime-extra-sync-basic runtime-extra-sync-race
test-kernel32-sync:
	+@$(MAKE) --no-print-directory -k runtime-extra-sync-basic runtime-extra-sync-race

runtime-extra-sync-basic: $(BUILD_DIR)/kernel32_sync_adapter_test
	$(BUILD_DIR)/kernel32_sync_adapter_test

runtime-extra-sync-race: $(BUILD_DIR)/kernel32_sync_race_test
	$(BUILD_DIR)/kernel32_sync_race_test

test-kernel32-sync-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/kernel32_sync_adapter_test_san $(KERNEL32_SYNC_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/kernel32_sync_adapter_test_san
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/kernel32_sync_race_test_san $(KERNEL32_SYNC_RACE_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/kernel32_sync_race_test_san

# Targeted race proof only; broad TSan Interlocked stress has unresolved timeouts.
test-kernel32-sync-tsan: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=thread -Iruntime/include -o $(BUILD_DIR)/kernel32_sync_race_test_tsan $(KERNEL32_SYNC_RACE_SRC) -pthread -lm
	TSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/kernel32_sync_race_test_tsan

## File offset/EOF regressions and CloseHandle cooperation with sync handles
KERNEL32_FILES_TEST_SRC := tests/claude_wave4/kernel32_files_test.c runtime/src/kernel32_files_adapters.c $(WINSHIM_SEMANTICS_SRC)
KERNEL32_FILES_COMBINED_SRC := tests/glm_wave1/files_adapter_test.c runtime/src/kernel32_files_adapters.c runtime/src/kernel32_sync_adapters.c $(WINSHIM_SEMANTICS_SRC)

$(BUILD_DIR)/kernel32_files_adapter_test: $(KERNEL32_FILES_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ $(KERNEL32_FILES_TEST_SRC) -pthread -lm

$(BUILD_DIR)/kernel32_files_combined_test: $(KERNEL32_FILES_COMBINED_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ $(KERNEL32_FILES_COMBINED_SRC) -pthread -lm

.PHONY: runtime-extra-files-basic runtime-extra-files-combined
test-kernel32-files:
	+@$(MAKE) --no-print-directory -k runtime-extra-files-basic runtime-extra-files-combined

runtime-extra-files-basic: $(BUILD_DIR)/kernel32_files_adapter_test
	mkdir -p $(BUILD_DIR)/files-basic_fixtures
	$(BUILD_DIR)/kernel32_files_adapter_test $(BUILD_DIR)/files-basic_fixtures

runtime-extra-files-combined: $(BUILD_DIR)/kernel32_files_combined_test
	mkdir -p $(BUILD_DIR)/files-combined_fixtures
	$(BUILD_DIR)/kernel32_files_combined_test $(BUILD_DIR)/files-combined_fixtures

test-kernel32-files-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/kernel32_files_adapter_test_san $(KERNEL32_FILES_TEST_SRC) -pthread -lm
	mkdir -p $(BUILD_DIR)/kernel32_files_san_fixtures
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/kernel32_files_adapter_test_san $(BUILD_DIR)/kernel32_files_san_fixtures
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/kernel32_files_combined_test_san $(KERNEL32_FILES_COMBINED_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/kernel32_files_combined_test_san $(BUILD_DIR)/kernel32_files_san_fixtures

## Corrected invalid-buffer/protected-page file expectations (w18-file-fixture;
## authored regression reusing the kernel32_files fixture main as a library)
.PHONY: test-file-access test-file-access-sanitize runtime-extra-file-access
FILE_ACCESS_TEST_SRC := tests/astra_wave17/file_access_test.c \
                        runtime/src/kernel32_files_adapters.c $(WINSHIM_SEMANTICS_SRC)

$(BUILD_DIR)/file_access_test: $(FILE_ACCESS_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ $(FILE_ACCESS_TEST_SRC) -pthread -lm

test-file-access:
	+@$(MAKE) --no-print-directory -k runtime-extra-file-access

runtime-extra-file-access: $(BUILD_DIR)/file_access_test
	mkdir -p $(BUILD_DIR)/file-access_fixtures
	$(BUILD_DIR)/file_access_test $(BUILD_DIR)/file-access_fixtures

test-file-access-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/file_access_test_san $(FILE_ACCESS_TEST_SRC) -pthread -lm
	mkdir -p $(BUILD_DIR)/file-access_san_fixtures
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/file_access_test_san $(BUILD_DIR)/file-access_san_fixtures

## Guest GDI argument marshaling and the supported headless drawing subset
GDI32_TEST_SRC := tests/claude_wave4/gdi32_adapter_test.c runtime/src/gdi32_adapters.c runtime/src/user32shim.c runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c

$(BUILD_DIR)/gdi32_adapter_test: $(GDI32_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -Iruntime/include -o $@ $(GDI32_TEST_SRC) -pthread -lm

test-gdi32: $(BUILD_DIR)/gdi32_adapter_test
	$(BUILD_DIR)/gdi32_adapter_test

test-gdi32-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/gdi32_adapter_test_san $(GDI32_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/gdi32_adapter_test_san

## Disabled multimedia import frames and explicit unknown-ABI refusal
AUDIO_STUB_TEST_SRC := tests/claude_wave4/audio_stub_test.c runtime/src/audio_stub_adapters.c \
                       runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
                       runtime/src/address_space.c
AUDIO_STUB_TEST_HDRS := runtime/include/d2r/audio_stub_adapters.h \
                        runtime/include/d2r/dispatch.h runtime/include/d2r/cpu.h \
                        runtime/include/d2r/pe_image.h runtime/include/d2r/address_space.h \
                        runtime/include/d2r/teb.h

$(BUILD_DIR)/audio_stub_test: $(AUDIO_STUB_TEST_SRC) $(AUDIO_STUB_TEST_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -Iruntime/include -o $@ $(AUDIO_STUB_TEST_SRC) -pthread -lm

test-audio-stubs: $(BUILD_DIR)/audio_stub_test
	$(BUILD_DIR)/audio_stub_test

test-audio-stubs-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include \
		-o $(BUILD_DIR)/audio_stub_test_san $(AUDIO_STUB_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/audio_stub_test_san

## Native DirectSound COM frames and an independent sample-exact WAV oracle.
.PHONY: test-audio-adapters test-audio-adapters-sanitize
test-audio-adapters:
	$(PYTHON) tests/astra_wave10/audio_run.py --cc "$(CC)"

test-audio-adapters-sanitize:
	$(PYTHON) tests/astra_wave10/audio_run.py --cc "$(CC)" --sanitize

## Published SDL3 callback backend (dummy audio driver; exercises
## platform/host/sdl_audio.c through the same WAV oracle).
.PHONY: test-audio-adapters-sdl test-audio-adapters-sdl-sanitize
test-audio-adapters-sdl:
	$(PYTHON) tests/astra_wave10/audio_run.py --cc "$(CC)" --sdl

test-audio-adapters-sdl-sanitize:
	$(PYTHON) tests/astra_wave10/audio_run.py --cc "$(CC)" --sdl --sanitize

## Offline WS2_32 ordinal ABI and evidence-tier regression suites
SOCKET_TEST_CORE := runtime/src/socket_stub_adapters.c $(WINSHIM_SEMANTICS_SRC)

$(BUILD_DIR)/socket_stub_test: tests/claude_wave4/socket_stub_test.c $(SOCKET_TEST_CORE) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ tests/claude_wave4/socket_stub_test.c $(SOCKET_TEST_CORE) -pthread -lm

$(BUILD_DIR)/socket_adapter_test: tests/glm_wave1/socket_adapter_test.c $(SOCKET_TEST_CORE) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ tests/glm_wave1/socket_adapter_test.c $(SOCKET_TEST_CORE) -pthread -lm

.PHONY: runtime-extra-socket-stubs runtime-extra-socket-adapter
test-sockets:
	+@$(MAKE) --no-print-directory -k runtime-extra-socket-stubs runtime-extra-socket-adapter

runtime-extra-socket-stubs: $(BUILD_DIR)/socket_stub_test
	$(BUILD_DIR)/socket_stub_test

runtime-extra-socket-adapter: $(BUILD_DIR)/socket_adapter_test
	$(BUILD_DIR)/socket_adapter_test

test-sockets-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/socket_stub_test_san tests/claude_wave4/socket_stub_test.c $(SOCKET_TEST_CORE) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/socket_stub_test_san
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/socket_adapter_test_san tests/glm_wave1/socket_adapter_test.c $(SOCKET_TEST_CORE) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/socket_adapter_test_san

## Real BSD sockets through guest import thunks, with offline mode retained.
WINSOCK_TEST_SRC := tests/astra_wave10/winsock_test.c runtime/src/winsock_adapters.c $(SOCKET_TEST_CORE)
.PHONY: test-winsock test-winsock-sanitize
$(BUILD_DIR)/winsock_test: $(WINSOCK_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ $(WINSOCK_TEST_SRC) -pthread -lm

test-winsock: $(BUILD_DIR)/winsock_test
	$(BUILD_DIR)/winsock_test

test-winsock-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SANITIZE_FLAGS) -Werror -fno-strict-aliasing -Iruntime/include \
		-o $(BUILD_DIR)/winsock_test_san $(WINSOCK_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/winsock_test_san

## Wave-95 host network policy (docs/platform/BATTLENET.md): the one place a
## host decides whether the game may reach the Internet. Compiled like the
## winsock lane, against the live adapter sources; it opens no socket.
.PHONY: test-network-policy test-network-policy-sanitize
NETWORK_POLICY_TEST_SRC := tests/w95/network_policy_test.c \
                           platform/apple/apple_network_policy.c \
                           runtime/src/winsock_adapters.c $(SOCKET_TEST_CORE) \
                           runtime/src/mpq.c
NETWORK_POLICY_LIBS := -pthread -lm -lz -lbz2
$(BUILD_DIR)/network_policy_test: $(NETWORK_POLICY_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -Iplatform/apple \
		-o $@ $(NETWORK_POLICY_TEST_SRC) $(NETWORK_POLICY_LIBS)

# The key check looks inside archives: tests/w95/mpq_fixture.py builds
# synthetic ones under the build directory first.
test-network-policy: $(BUILD_DIR)/network_policy_test
	$(PYTHON) tests/w95/mpq_fixture.py $(BUILD_DIR)/network-policy-fixture
	$(BUILD_DIR)/network_policy_test $(BUILD_DIR) $(BUILD_DIR)/network-policy-fixture

test-network-policy-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SANITIZE_FLAGS) -Werror -fno-strict-aliasing \
		-fno-omit-frame-pointer -Iruntime/include -Iplatform/apple \
		-o $(BUILD_DIR)/network_policy_test_san $(NETWORK_POLICY_TEST_SRC) $(NETWORK_POLICY_LIBS)
	$(PYTHON) tests/w95/mpq_fixture.py $(BUILD_DIR)/network-policy-fixture-san
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/network_policy_test_san $(BUILD_DIR) $(BUILD_DIR)/network-policy-fixture-san

## Wave-95 retail time stamp (docs/platform/BATTLENET.md): the host gives
## Game.exe the patcher's last-write time only when its bytes are the retail
## build. A stand-in payload; no game bytes, no socket.
.PHONY: test-retail-time test-retail-time-sanitize
RETAIL_TIME_TEST_SRC := tests/w95/retail_time_test.c \
                        platform/apple/apple_retail_time.c \
                        runtime/src/sha256.c
$(BUILD_DIR)/retail_time_test: $(RETAIL_TIME_TEST_SRC) runtime/include/d2r/sha256.h platform/apple/apple_retail_time.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -Iplatform/apple \
		-o $@ $(RETAIL_TIME_TEST_SRC)

test-retail-time: $(BUILD_DIR)/retail_time_test
	$(BUILD_DIR)/retail_time_test $(BUILD_DIR)

test-retail-time-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SANITIZE_FLAGS) -Werror -fno-strict-aliasing \
		-fno-omit-frame-pointer -Iruntime/include -Iplatform/apple \
		-o $(BUILD_DIR)/retail_time_test_san $(RETAIL_TIME_TEST_SRC)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/retail_time_test_san $(BUILD_DIR)

## Wave-95 translated second-image loader (ADR-004, docs/reversing/TRANSLATED_MODULE.md).
.PHONY: test-translated-module test-translated-module-sanitize
TRANSLATED_MODULE_TEST_SRC := tests/w95/translated_module_test.c \
                              runtime/src/translated_module.c \
                              runtime/src/misc_adapters.c \
                              runtime/src/kernel32_rsrc_adapters.c \
                              runtime/src/dispatch.c \
                              runtime/src/cpu.c \
                              runtime/src/address_space.c \
                              runtime/src/pe_image.c \
                              runtime/src/winshim.c \
                              runtime/src/user32shim.c \
                              runtime/src/sha256.c
$(BUILD_DIR)/translated_module_test: $(TRANSLATED_MODULE_TEST_SRC) runtime/include/d2r/translated_module.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include \
		-o $@ $(TRANSLATED_MODULE_TEST_SRC) -pthread -lm

test-translated-module: $(BUILD_DIR)/translated_module_test
	$(BUILD_DIR)/translated_module_test $(BUILD_DIR)/translated-module-sandbox

test-translated-module-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SANITIZE_FLAGS) -Werror -fno-strict-aliasing \
		-fno-omit-frame-pointer -Iruntime/include \
		-o $(BUILD_DIR)/translated_module_test_san $(TRANSLATED_MODULE_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/translated_module_test_san $(BUILD_DIR)/translated-module-sandbox-san

## Relocatable dynamic Warden module loader (runtime/src/dynamic_module.c).
.PHONY: test-dynamic-module test-dynamic-module-sanitize
DYNAMIC_MODULE_TEST_SRC := tests/w95/dynamic_module_test.c \
                           runtime/src/dynamic_module.c \
                           runtime/src/kernel32_diag_adapters.c \
                           runtime/src/kernel32_memory_adapters.c \
                           runtime/src/dispatch.c \
                           runtime/src/cpu.c \
                           runtime/src/address_space.c \
                           runtime/src/pe_image.c \
                           runtime/src/winshim.c \
                           runtime/src/sha256.c
$(BUILD_DIR)/dynamic_module_test: $(DYNAMIC_MODULE_TEST_SRC) runtime/include/d2r/dynamic_module.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include \
		-o $@ $(DYNAMIC_MODULE_TEST_SRC) -pthread -lm

test-dynamic-module: $(BUILD_DIR)/dynamic_module_test
	$(BUILD_DIR)/dynamic_module_test

test-dynamic-module-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SANITIZE_FLAGS) -Werror -fno-strict-aliasing \
		-fno-omit-frame-pointer -Iruntime/include \
		-o $(BUILD_DIR)/dynamic_module_test_san $(DYNAMIC_MODULE_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/dynamic_module_test_san

## Wave-95 real Authenticode verification + trust/crypto/version shims (ADR-004).
.PHONY: test-trust-env test-trust-env-sanitize
TRUST_ENV_TEST_SRC := tests/w95/trust_env_test.c \
                      runtime/src/authenticode.c \
                      runtime/src/trust_env_adapters.c \
                      runtime/src/win32_114d_adapters.c \
                      runtime/src/dispatch.c \
                      runtime/src/cpu.c \
                      runtime/src/address_space.c \
                      runtime/src/pe_image.c \
                      runtime/src/winshim.c \
                      runtime/src/kernel32_sync_adapters.c \
                      runtime/src/kernel32_files_adapters.c \
                      runtime/src/advapi_adapters.c
TRUST_ENV_CFLAGS := $(shell pkg-config --cflags libcrypto 2>/dev/null)
TRUST_ENV_LIBS   := $(shell pkg-config --libs libcrypto 2>/dev/null || echo -lcrypto) -pthread -lm
$(BUILD_DIR)/trust_env_test: $(TRUST_ENV_TEST_SRC) runtime/include/d2r/authenticode.h runtime/include/d2r/trust_env_adapters.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include $(TRUST_ENV_CFLAGS) \
		-o $@ $(TRUST_ENV_TEST_SRC) $(TRUST_ENV_LIBS)

test-trust-env: $(BUILD_DIR)/trust_env_test
	@mkdir -p $(BUILD_DIR)/trust-env-sandbox && "$(BUILD_DIR)/trust_env_test" "$(BUILD_DIR)/trust-env-sandbox"

test-trust-env-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SANITIZE_FLAGS) -Werror -fno-strict-aliasing \
		-fno-omit-frame-pointer -Iruntime/include $(TRUST_ENV_CFLAGS) \
		-o $(BUILD_DIR)/trust_env_test_san $(TRUST_ENV_TEST_SRC) $(TRUST_ENV_LIBS)
	@mkdir -p $(BUILD_DIR)/trust-env-sandbox-san && \
		ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		"$(BUILD_DIR)/trust_env_test_san" "$(BUILD_DIR)/trust-env-sandbox-san"

## Standalone extended-precision primitives; emitted CPU path remains separate
FP80_TEST_FLAGS := -Werror -fno-strict-aliasing -frounding-math -ffp-contract=off -Iruntime/include

$(BUILD_DIR)/fp80_baseline_test: tests/claude_wave4/fp80_test.c runtime/src/fp80.c runtime/include/d2r/fp80.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(FP80_TEST_FLAGS) -o $@ tests/claude_wave4/fp80_test.c runtime/src/fp80.c -lm

$(BUILD_DIR)/fp80_policy_test: tests/glm_wave1/fp80_test.c runtime/src/fp80.c runtime/include/d2r/fp80.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(FP80_TEST_FLAGS) -o $@ tests/glm_wave1/fp80_test.c runtime/src/fp80.c -lm

.PHONY: runtime-extra-fp80-baseline runtime-extra-fp80-policy
test-fp80:
	+@$(MAKE) --no-print-directory -k runtime-extra-fp80-baseline runtime-extra-fp80-policy

runtime-extra-fp80-baseline: $(BUILD_DIR)/fp80_baseline_test
	$(BUILD_DIR)/fp80_baseline_test

runtime-extra-fp80-policy: $(BUILD_DIR)/fp80_policy_test
	$(BUILD_DIR)/fp80_policy_test

test-fp80-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 $(FP80_TEST_FLAGS) -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -o $(BUILD_DIR)/fp80_baseline_test_san tests/claude_wave4/fp80_test.c runtime/src/fp80.c -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/fp80_baseline_test_san
	$(CC) $(CFLAGS) -O1 $(FP80_TEST_FLAGS) -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -o $(BUILD_DIR)/fp80_policy_test_san tests/glm_wave1/fp80_test.c runtime/src/fp80.c -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/fp80_policy_test_san

## Validated catalogue emission and native dispatcher rejection/cleanup rules
$(BUILD_DIR)/dispatch_import_contracts.c: $(wildcard tools/recomp/*.py) \
                                   metadata/win32-import-contracts.json | $(BUILD_DIR)
	$(PYTHON) -c "import sys; sys.path.insert(0, 'tools/recomp'); import build_game; print(build_game.emit_contracts(), end='')" > $@.tmp
	mv $@.tmp $@

DISPATCH_CONTRACT_TEST_SRC := tests/astra_wave2/dispatch_contract_test.c \
                              $(BUILD_DIR)/dispatch_import_contracts.c runtime/src/dispatch.c \
                              runtime/src/address_space.c
DISPATCH_CONTRACT_TEST_DEPS := runtime/src/dispatch_test.c $(wildcard runtime/include/d2r/*.h)

$(BUILD_DIR)/dispatch_contract_test: $(DISPATCH_CONTRACT_TEST_SRC) $(DISPATCH_CONTRACT_TEST_DEPS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -Iruntime/include -o $@ $(DISPATCH_CONTRACT_TEST_SRC) -pthread -lm

test-dispatch-contracts: $(BUILD_DIR)/dispatch_contract_test
	$(BUILD_DIR)/dispatch_contract_test

test-dispatch-contracts-sanitize: $(BUILD_DIR)/dispatch_import_contracts.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include \
		-o $(BUILD_DIR)/dispatch_contract_test_san $(DISPATCH_CONTRACT_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/dispatch_contract_test_san

## Quiescent image/arena ownership, terminal rollback and retained failed cleanup
LIFECYCLE_TEST_SRC := tests/astra_wave2/dispatch_lifecycle_test.c $(WINSHIM_SEMANTICS_SRC)
LIFECYCLE_WRAPS := $(foreach fn,calloc malloc realloc free mmap mprotect munmap,-Wl,--wrap=$(fn))
PE_CLEANUP_TEST_SRC := tests/astra_wave2/pe_cleanup_test.c runtime/src/pe_image.c runtime/src/address_space.c
PE_CLEANUP_WRAPS := $(foreach fn,calloc malloc realloc free mprotect munmap,-Wl,--wrap=$(fn))

$(BUILD_DIR)/dispatch_lifecycle_test: $(LIFECYCLE_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE=1 -Werror -fno-strict-aliasing -Iruntime/include -o $@ $(LIFECYCLE_TEST_SRC) $(LIFECYCLE_WRAPS) -pthread -lm

$(BUILD_DIR)/pe_cleanup_test: $(PE_CLEANUP_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE=1 -Werror -Iruntime/include -o $@ $(PE_CLEANUP_TEST_SRC) $(PE_CLEANUP_WRAPS)

# This authored fault test includes address_space.c to model 4KiB on a 16KiB kernel.
$(BUILD_DIR)/address_space_failure_test: tests/astra_wave2/address_space_failure_test.c runtime/src/address_space.c runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE=1 -Werror -Iruntime/include -o $@ tests/astra_wave2/address_space_failure_test.c

.PHONY: runtime-extra-dispatch-lifecycle runtime-extra-pe-cleanup runtime-extra-address-space-16k runtime-extra-address-space-4k
test-memory-lifecycle:
	+@$(MAKE) --no-print-directory -k runtime-extra-dispatch-lifecycle runtime-extra-pe-cleanup \
		runtime-extra-address-space-16k runtime-extra-address-space-4k

runtime-extra-dispatch-lifecycle: $(BUILD_DIR)/dispatch_lifecycle_test
	$(BUILD_DIR)/dispatch_lifecycle_test

runtime-extra-pe-cleanup: $(BUILD_DIR)/pe_cleanup_test
	$(BUILD_DIR)/pe_cleanup_test

runtime-extra-address-space-16k: $(BUILD_DIR)/address_space_failure_test
	$(BUILD_DIR)/address_space_failure_test 16384

runtime-extra-address-space-4k: $(BUILD_DIR)/address_space_failure_test
	$(BUILD_DIR)/address_space_failure_test 4096

test-memory-lifecycle-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -D_DEFAULT_SOURCE=1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/dispatch_lifecycle_test_san $(LIFECYCLE_TEST_SRC) $(LIFECYCLE_WRAPS) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/dispatch_lifecycle_test_san
	$(CC) $(CFLAGS) -O1 -D_DEFAULT_SOURCE=1 -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/pe_cleanup_test_san $(PE_CLEANUP_TEST_SRC) $(PE_CLEANUP_WRAPS)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/pe_cleanup_test_san
	$(CC) $(CFLAGS) -O1 -D_DEFAULT_SOURCE=1 -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/address_space_failure_test_san tests/astra_wave2/address_space_failure_test.c
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/address_space_failure_test_san 16384
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/address_space_failure_test_san 4096

## Guest writable/readable range predicate (w15-memory public API matrix)
.PHONY: test-memory-access test-memory-access-sanitize
$(BUILD_DIR)/memory_access_test: tests/astra_wave15/memory_access_test.c \
		runtime/src/address_space.c runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE=1 -Werror -Iruntime/include -o $@ \
		runtime/src/address_space.c tests/astra_wave15/memory_access_test.c

test-memory-access: $(BUILD_DIR)/memory_access_test
	$(BUILD_DIR)/memory_access_test

test-memory-access-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -D_DEFAULT_SOURCE=1 -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/memory_access_test_san runtime/src/address_space.c tests/astra_wave15/memory_access_test.c
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/memory_access_test_san

## Independent SEH helper contracts (w16-seh-review fixture adapter; the
## production helper receives an opaque context — see SEH_INTEGRATION_REVIEW.md)
.PHONY: test-seh-contract test-seh-contract-sanitize
SEH_CONTRACT_TEST_SRC := tests/astra_wave16/seh_contract_test.c runtime/src/seh.c \
                         runtime/src/address_space.c
SEH_CONTRACT_TEST_HDRS := runtime/include/d2r/seh.h runtime/include/d2r/address_space.h

$(BUILD_DIR)/seh_contract_test: $(SEH_CONTRACT_TEST_SRC) $(SEH_CONTRACT_TEST_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -Iruntime/include -o $@ $(SEH_CONTRACT_TEST_SRC)

test-seh-contract: $(BUILD_DIR)/seh_contract_test
	$(BUILD_DIR)/seh_contract_test

test-seh-contract-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/seh_contract_test_san $(SEH_CONTRACT_TEST_SRC)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/seh_contract_test_san

## Storm harness scratch/worker collision regression (w16-storm; asset-free,
## compiles its own worker with the selected CC, unique cleaned output dirs)
.PHONY: test-storm-harness
test-storm-harness:
	PYTHONDONTWRITEBYTECODE=1 CC="$(CC)" $(PYTHON) tests/storm_harness_test.py

## Peer-requested manual-only suites (w16-test-registration audit; exact
## owner-published commands, synthetic/per-run outputs, no network or game
## inputs). Standalone lanes so `check_all.sh` discovery attributes each suite.
.PHONY: test-save-header test-drlg-harness test-doc-links test-mapview
test-save-header:
	$(PYTHON) tests/astra_wave15/save_header_test.py

test-drlg-harness:
	PYTHONDONTWRITEBYTECODE=1 $(PYTHON) tests/drlg_harness_test.py

test-doc-links:
	$(PYTHON) tests/test_doc_links.py

test-mapview:
	$(PYTHON) tests/test_mapview.py

## Wave-19/20 peer-requested standalone fixtures, registered with the exact
## owner-published link sets (w19-async-preflight, w20-seh-activation outbox
## requests to root/w18-build, inherited by w21-aggregate). Standalone lanes so
## `check_all.sh` discovery attributes each suite; each has a sanitizer twin
## matching the owners' published ASan/UBSan evidence. Neither lane proves
## guest control transfer or async parity — see the owners' docs.
.PHONY: test-async-preflight test-async-preflight-sanitize
ASYNC_PREFLIGHT_TEST_SRC := tests/astra_wave19/async_preflight_test.c \
                            runtime/src/winshim.c runtime/src/address_space.c

$(BUILD_DIR)/async_preflight_test: $(ASYNC_PREFLIGHT_TEST_SRC) \
                runtime/include/d2r/winshim.h runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -Iruntime/include -o $@ \
		$(ASYNC_PREFLIGHT_TEST_SRC) -pthread -lm

test-async-preflight: $(BUILD_DIR)/async_preflight_test
	$(BUILD_DIR)/async_preflight_test

test-async-preflight-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/async_preflight_test_san $(ASYNC_PREFLIGHT_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/async_preflight_test_san

.PHONY: test-seh-activation test-seh-activation-sanitize
SEH_ACTIVATION_TEST_SRC := tests/astra_wave20/seh_activation_test.c \
                           runtime/src/seh_activation.c

$(BUILD_DIR)/seh_activation_test: $(SEH_ACTIVATION_TEST_SRC) \
                runtime/include/d2r/seh_activation.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -Iruntime/include -o $@ $(SEH_ACTIVATION_TEST_SRC)

test-seh-activation: $(BUILD_DIR)/seh_activation_test
	$(BUILD_DIR)/seh_activation_test

test-seh-activation-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/seh_activation_test_san $(SEH_ACTIVATION_TEST_SRC)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/seh_activation_test_san

## Wave-22/23 peer-requested standalone fixtures, registered with the exact
## owner-published link sets (outbox/w22-async-source.md and
## outbox/w22-seh-recovery.md requests to root/w21-aggregate; the
## w23-apple-identity lane request in docs/fleet/outbox/w23-apple-identity.md;
## all inherited by w25-build-lanes). Standalone lanes so `check_all.sh`
## discovery attributes each suite; sanitizer twins match the owners'
## published ASan/UBSan evidence. test-async-source proves the submission-time
## write-source readability preflight only (no async parity, no OVERLAPPED
## lifetime fix); test-seh-recovery proves the opt-in explicit host
## recovery-boundary protocol only (no guest resume/control transfer);
## test-apple-identity is a synthetic-only validator suite (identity check is
## not authenticity). tests/test_d2s_bundle.py stays manual-only by its
## owner's published classification (standalone, needs no make target).
.PHONY: test-async-source test-async-source-sanitize
ASYNC_SOURCE_TEST_SRC := tests/astra_wave22/async_source_test.c \
                         runtime/src/winshim.c runtime/src/address_space.c

$(BUILD_DIR)/async_source_test: $(ASYNC_SOURCE_TEST_SRC) \
                runtime/include/d2r/winshim.h runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -Iruntime/include -o $@ \
		$(ASYNC_SOURCE_TEST_SRC) -pthread -lm

test-async-source: $(BUILD_DIR)/async_source_test
	$(BUILD_DIR)/async_source_test

test-async-source-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/async_source_test_san $(ASYNC_SOURCE_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/async_source_test_san

.PHONY: test-seh-recovery test-seh-recovery-sanitize
SEH_RECOVERY_TEST_SRC := tests/astra_wave22/seh_recovery_test.c \
                         runtime/src/cpu.c runtime/src/address_space.c \
                         runtime/src/seh_activation.c

$(BUILD_DIR)/seh_recovery_test: $(SEH_RECOVERY_TEST_SRC) \
                runtime/include/d2r/cpu.h runtime/include/d2r/address_space.h \
                runtime/include/d2r/fp80.h runtime/include/d2r/seh_activation.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -Iruntime/include -o $@ $(SEH_RECOVERY_TEST_SRC)

test-seh-recovery: $(BUILD_DIR)/seh_recovery_test
	$(BUILD_DIR)/seh_recovery_test

test-seh-recovery-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/seh_recovery_test_san $(SEH_RECOVERY_TEST_SRC)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/seh_recovery_test_san

.PHONY: test-apple-identity
test-apple-identity:
	PYTHONDONTWRITEBYTECODE=1 $(PYTHON) tests/test_apple_game_identity.py

## Wave-24/25/26/28 peer requests resolved by the build owner (root
## initial-save / dispatch-integration / registration-audit / input-fix
## handoffs; inherited by w29-build-register), each with the exact
## owner-published link set. Standalone lanes so `check_all.sh` discovery
## attributes each suite; sanitizer twins match the owners' published
## ASan/UBSan evidence. test-d2s-initial proves the 335-byte
## initial-header inspector only (no full-save acceptance).
## test-save-itemdb replays the w20-save-integration-check driver's frozen
## contract (unit 119 / integration 139 / sanitize 139 / baseline 199) in
## its own per-run directory; a count or drift mismatch fails the lane.
## test-d2s-bundle's two real-bundle cases skip when the private tree is
## absent from a frozen snapshot, so aggregate rows are INCOMPLETE by
## design — structural skips are preserved, never converted to PASS.
## test-dispatch-integration proves synthetic host-session dispatch
## teardown only; its negative removal control (-DNEGATIVE_REMOVE
## -Wl,--wrap=d2r_dispatch_remove_image) is a focused-only proof that must
## fail before release and is never counted as a production failure.
## test-game-input-path runs the full (not --core) scaled-SDL input bridge
## regression on synthetic windows; real-window capture stays open
## (docs/fleet/GAME_INPUT_PATH.md). The optional Linux
## session_completion lane stays unregistered this round — the decision
## and revisit conditions are recorded in docs/BUILD.md.
.PHONY: test-d2s-initial test-d2s-initial-sanitize
D2S_INITIAL_TEST_SRC := tests/astra_wave24/d2s_initial_test.c \
                        runtime/src/d2s_initial.c runtime/src/d2s.c

$(BUILD_DIR)/d2s_initial_test: $(D2S_INITIAL_TEST_SRC) \
                runtime/include/d2r/d2s_initial.h runtime/include/d2r/d2s.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -Iruntime/include -o $@ $(D2S_INITIAL_TEST_SRC)

test-d2s-initial: $(BUILD_DIR)/d2s_initial_test
	$(BUILD_DIR)/d2s_initial_test

test-d2s-initial-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -o $(BUILD_DIR)/d2s_initial_test_san $(D2S_INITIAL_TEST_SRC)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/d2s_initial_test_san

.PHONY: test-save-itemdb test-d2s-bundle
test-save-itemdb:
	$(PYTHON) tests/astra_wave20/save_itemdb_verify.py --cc $(if $(filter clang,$(CC)),clang,gcc)

test-d2s-bundle:
	PYTHONDONTWRITEBYTECODE=1 $(PYTHON) tests/test_d2s_bundle.py

.PHONY: test-dispatch-integration test-dispatch-integration-sanitize
DISPATCH_INTEGRATION_TEST_SRC := tests/astra_wave25/dispatch_integration_test.c \
                                 runtime/src/address_space.c runtime/src/cpu.c \
                                 runtime/src/dispatch.c runtime/src/pe_image.c \
                                 runtime/src/winshim.c platform/host/game_session.c

$(BUILD_DIR)/dispatch_integration_test: $(DISPATCH_INTEGRATION_TEST_SRC) \
                platform/host/game_session.h runtime/include/d2r/dispatch.h \
                runtime/include/d2r/teb.h $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -Iruntime/include -Iplatform/host -o $@ \
		$(DISPATCH_INTEGRATION_TEST_SRC) -pthread -lm

test-dispatch-integration: $(BUILD_DIR)/dispatch_integration_test
	$(BUILD_DIR)/dispatch_integration_test

test-dispatch-integration-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -Iplatform/host -o $(BUILD_DIR)/dispatch_integration_test_san $(DISPATCH_INTEGRATION_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/dispatch_integration_test_san

.PHONY: test-game-input-path test-game-input-path-sanitize
GAME_INPUT_PATH_TEST_SRC := tests/astra_wave26/game_input_path_test.c \
                            platform/host/user32_host_input.c \
                            platform/host/sdl_input.c \
                            runtime/src/user32shim.c runtime/src/address_space.c

$(BUILD_DIR)/game_input_path_test: $(GAME_INPUT_PATH_TEST_SRC) \
                platform/host/user32_host_input.h platform/host/host_input.h \
                platform/host/host_video.h runtime/include/d2r/user32shim.h \
                runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror $(HOST_CFLAGS) -Iruntime/include -Iplatform/host \
		-o $@ $(GAME_INPUT_PATH_TEST_SRC) $(HOST_LIBS) -pthread

test-game-input-path: $(BUILD_DIR)/game_input_path_test
	$(BUILD_DIR)/game_input_path_test

test-game-input-path-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror $(HOST_CFLAGS) -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -Iplatform/host -o $(BUILD_DIR)/game_input_path_test_san $(GAME_INPUT_PATH_TEST_SRC) $(HOST_LIBS) -pthread
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/game_input_path_test_san

## Wave-31 media lanes registered by the build-rules owner
## (w34-build-media-lanes, succeeding w32-build-finish per FLEET_WAVE34)
## from the owners' published portable recipes — exact frozen link sets,
## no private fixtures. test-cine-rate (docs/fleet/CINE_RATE.md): the
## fixture #includes cine_ffmpeg.c and the wave-23 bink lifecycle fixture,
## so those are never linked separately; platform/host/cine_binding.c is
## compiled, not included. The no-argument invocation is synthetic and
## skips real media by design — the private real-decode variant stays the
## external opt-in test-cine-real-sanitize. test-audio-async
## (docs/fleet/AUDIO_ASYNC_LIFECYCLE.md): the positive run must exit 0 and
## the --skip-close negative control must exit exactly 1 printing
## atomic_load(&p->active) == 0 — that expected-fail evidence belongs to
## the lane and is never a separate failing aggregate row; timeout 15s per
## executable as published. Both need existing FFmpeg / SDL3 dev libraries
## via pkg-config (same environment contract as the cine and host lanes).
.PHONY: test-cine-rate test-cine-rate-sanitize
CINE_RATE_TEST_SRC := tests/astra_wave31/cine_rate_test.c \
                      platform/host/cine_binding.c \
                      runtime/src/audio_stub_adapters.c \
                      runtime/src/winshim.c runtime/src/address_space.c
CINE_RATE_PKGS := libavformat libavcodec libswscale libswresample libavutil
CINE_RATE_CFLAGS = $(shell pkg-config --cflags $(CINE_RATE_PKGS))
CINE_RATE_LIBS = $(shell pkg-config --libs $(CINE_RATE_PKGS))

$(BUILD_DIR)/cine_rate_test: $(CINE_RATE_TEST_SRC) platform/host/cine_ffmpeg.c \
                platform/host/cine.h platform/host/cine_binding.h \
                tests/astra_wave23/bink_lifecycle_test.c \
                runtime/include/d2r/audio_stub_adapters.h \
                runtime/include/d2r/winshim.h runtime/include/d2r/address_space.h \
                | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror $(CINE_RATE_CFLAGS) -Iruntime/include -Iplatform/host \
		-o $@ $(CINE_RATE_TEST_SRC) $(CINE_RATE_LIBS) -pthread -lm

test-cine-rate: $(BUILD_DIR)/cine_rate_test
	$(BUILD_DIR)/cine_rate_test

test-cine-rate-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror $(CINE_RATE_CFLAGS) -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -Iplatform/host -o $(BUILD_DIR)/cine_rate_test_san $(CINE_RATE_TEST_SRC) $(CINE_RATE_LIBS) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/cine_rate_test_san

.PHONY: test-audio-async test-audio-async-sanitize
AUDIO_ASYNC_TEST_SRC := tests/astra_wave31/audio_async_lifecycle_test.c \
                        platform/apple/apple_session.c platform/apple/apple_audio.c \
                        platform/apple/apple_lifecycle.c \
                        platform/apple/apple_user32_input.c \
                        platform/apple/apple_controls.c \
                        platform/host/sdl_audio.c platform/host/game_session.c \
                        platform/host/user32_host_input.c platform/host/sdl_input.c \
                        runtime/src/dsound_adapters.c runtime/src/mixer.c \
                        runtime/src/winshim.c runtime/src/dispatch.c \
                        runtime/src/cpu.c runtime/src/pe_image.c \
                        runtime/src/address_space.c runtime/src/user32shim.c \
                        runtime/src/palette.c

$(BUILD_DIR)/audio_async_lifecycle_test: $(AUDIO_ASYNC_TEST_SRC) \
                $(wildcard platform/apple/*.h) $(wildcard platform/host/*.h) \
                $(wildcard runtime/include/d2r/*.h) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing $(HOST_CFLAGS) \
		-Iruntime/include -Iplatform/host -Iplatform/apple -o $@ \
		$(AUDIO_ASYNC_TEST_SRC) $(HOST_LIBS) -pthread -lm

test-audio-async: $(BUILD_DIR)/audio_async_lifecycle_test
	timeout 15s $(BUILD_DIR)/audio_async_lifecycle_test
	rc=0; \
	timeout 15s $(BUILD_DIR)/audio_async_lifecycle_test --skip-close >$(BUILD_DIR)/audio_async_skip_close.log 2>&1 || rc=$$?; \
	test $$rc -eq 1 || { echo "audio-async: skip-close control expected exit 1, got $$rc" >&2; exit 2; }; \
	grep -F 'atomic_load(&p->active) == 0' $(BUILD_DIR)/audio_async_skip_close.log >/dev/null \
		|| { echo "audio-async: skip-close control missing published assertion text" >&2; exit 2; }; \
	echo "audio-async: skip-close negative control tripped as published (exit 1, atomic_load(&p->active) == 0) — expected-fail evidence, not a lane failure"

test-audio-async-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all $(HOST_CFLAGS) -Iruntime/include -Iplatform/host -Iplatform/apple -o $(BUILD_DIR)/audio_async_lifecycle_test_san $(AUDIO_ASYNC_TEST_SRC) $(HOST_LIBS) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 timeout 15s $(BUILD_DIR)/audio_async_lifecycle_test_san
	rc=0; \
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 timeout 15s $(BUILD_DIR)/audio_async_lifecycle_test_san --skip-close >$(BUILD_DIR)/audio_async_skip_close_san.log 2>&1 || rc=$$?; \
	test $$rc -eq 1 || { echo "audio-async: skip-close control expected exit 1, got $$rc" >&2; exit 2; }; \
	grep -F 'atomic_load(&p->active) == 0' $(BUILD_DIR)/audio_async_skip_close_san.log >/dev/null \
		|| { echo "audio-async: skip-close control missing published assertion text" >&2; exit 2; }; \
	echo "audio-async: skip-close negative control tripped as published (exit 1, atomic_load(&p->active) == 0) — expected-fail evidence, not a lane failure"

## Wave-36 focused cine-frame lanes registered by the build-rules owner
## (w36-build-frame-lanes, succeeding w34-build-media-lanes per
## FLEET_WAVE36) from the owners' published portable recipes — the exact
## frozen link sets of docs/fleet/CINE_FRAME_COPY.md (w28-cine-copy) and
## docs/fleet/CINE_FRAME_SESSION.md (w29-cine-sequence), identical to the
## shared runner specs (tools/run_fleet_fixture.py) and the
## CINE_PORTABLE_RECIPE lanes 1/2. No FFmpeg, SDL or pkg-config dependency
## and no extra link flags; sanitizer twins carry the owners' published
## ASan/UBSan flags and environment. They exercise authored pixels against
## the completed copy/session helpers only — no decoder, playback,
## registration, real-media, boot or aggregate claim follows. The existing
## media lanes above, their expected-fail controls and the structural
## private-fixture INCOMPLETE rows are unchanged; the game_runtime module
## and the wave-35 thread-membership work stay out of every link set.
.PHONY: test-cine-frame-copy test-cine-frame-copy-sanitize
CINE_FRAME_COPY_TEST_SRC := tests/astra_wave28/cine_frame_copy_test.c \
                            platform/host/cine_frame_copy.c \
                            runtime/src/address_space.c

$(BUILD_DIR)/cine_frame_copy_test: $(CINE_FRAME_COPY_TEST_SRC) \
                platform/host/cine_frame_copy.h \
                runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -Iruntime/include -Iplatform/host -o $@ \
		$(CINE_FRAME_COPY_TEST_SRC)

test-cine-frame-copy: $(BUILD_DIR)/cine_frame_copy_test
	$(BUILD_DIR)/cine_frame_copy_test

test-cine-frame-copy-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all \
		-Iruntime/include -Iplatform/host \
		-o $(BUILD_DIR)/cine_frame_copy_test_san $(CINE_FRAME_COPY_TEST_SRC)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/cine_frame_copy_test_san

.PHONY: test-cine-frame-session test-cine-frame-session-sanitize
CINE_FRAME_SESSION_TEST_SRC := tests/astra_wave29/cine_frame_session_test.c \
                               platform/host/cine_frame_session.c \
                               platform/host/cine_frame_copy.c \
                               runtime/src/address_space.c

$(BUILD_DIR)/cine_frame_session_test: $(CINE_FRAME_SESSION_TEST_SRC) \
                platform/host/cine_frame_session.h \
                platform/host/cine_frame_copy.h \
                runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -Iruntime/include -Iplatform/host -o $@ \
		$(CINE_FRAME_SESSION_TEST_SRC)

test-cine-frame-session: $(BUILD_DIR)/cine_frame_session_test
	$(BUILD_DIR)/cine_frame_session_test

test-cine-frame-session-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all \
		-Iruntime/include -Iplatform/host \
		-o $(BUILD_DIR)/cine_frame_session_test_san $(CINE_FRAME_SESSION_TEST_SRC)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/cine_frame_session_test_san

## Wave-38 runtime lane registrations by the build-rules owner
## (w38-runtime-build, succeeding w36-build-frame-lanes per FLEET_WAVE38)
## from the completed w37-runtime-thread-adoption owner's published frozen
## verifier (build/w37-runtime-thread-adoption/verify.py, status p27adph9)
## and the w38-runtime-review owner's equivalent (build/w38-runtime-review/
## verify.py, status verify-0swkozg1) — the exact real link set: game_runtime
## + the core six runtime modules + all fourteen real registrar adapters,
## with the published 24 linker wraps: the 14 registrar hooks
## (d2r_register_kernel32_{memory,process,files,sync,text}, d2r_register_advapi,
## d2r_register_user32, d2r_register_gdi32, d2r_register_misc,
## d2r_register_audio_stubs, d2r_register_import_gap,
## d2r_register_kernel32_boot, d2r_register_socket_stubs,
## d2r_register_winsock), d2r_register_shim{,_ordinal},
## d2r_dispatch_add_image, d2r_registry_import,
## d2r_kernel32_files_set_current_directory, munmap, and the four
## group/join/unmap wrappers d2r_thread_group_begin, d2r_thread_group_end,
## pthread_join, d2r_mem_unmap. test-runtime-retirement-review serves the
## w38-runtime-review outbox request: the review fixture #includes the w33
## fixture (renamed main), so the w33 fixture is NOT a second translation
## unit there. `timeout 25` per executable as published (the fixture also
## alarms at 20s); the stderr line
## "d2r-user32-adapters: registering USER32.dll!ChangeDisplaySettingsA
## failed" is the expected injected failure inside a passing run. Sanitizer
## twins carry the owners' published ASan/UBSan flags/environment plus the
## repo's -fno-sanitize-recover=all. No boot, shutdown, live-game or
## whole-aggregate claim attaches to these lanes; CPU/dispatch/process
## sources are being mutated concurrently by w38-exit-propagation, so lane
## verdicts bind to each run's own frozen closure.
.PHONY: test-game-runtime-prepare test-game-runtime-prepare-sanitize
GAME_RUNTIME_CORE_SRC := runtime/src/dispatch.c runtime/src/cpu.c \
                         runtime/src/address_space.c runtime/src/pe_image.c \
                         runtime/src/winshim.c runtime/src/user32shim.c \
                         runtime/src/translated_module.c \
                         runtime/src/dynamic_module.c runtime/src/sha256.c
GAME_RUNTIME_ADAPTERS_SRC := runtime/src/kernel32_memory_adapters.c \
                             runtime/src/kernel32_process_adapters.c \
                             runtime/src/kernel32_files_adapters.c \
                             runtime/src/kernel32_sync_adapters.c \
                             runtime/src/kernel32_text_adapters.c \
                             runtime/src/advapi_adapters.c \
                             runtime/src/user32_adapters.c \
                             runtime/src/gdi32_adapters.c \
                             runtime/src/misc_adapters.c \
                             runtime/src/kernel32_rsrc_adapters.c \
                             runtime/src/kernel32_diag_adapters.c \
                             runtime/src/kernel32_filetime_adapters.c \
                             runtime/src/audio_stub_adapters.c \
                             runtime/src/audio_deferred_adapters.c \
                             runtime/src/ijl11_adapters.c \
                             runtime/src/import_gap_adapters.c \
                             runtime/src/kernel32_boot_adapters.c \
                             runtime/src/socket_stub_adapters.c \
                             runtime/src/winsock_adapters.c
GAME_RUNTIME_PREPARE_TEST_SRC := platform/host/game_runtime.c \
                                 tests/astra_wave33/game_runtime_prepare_test.c \
                                 $(GAME_RUNTIME_CORE_SRC) \
                                 $(GAME_RUNTIME_ADAPTERS_SRC)
GAME_RUNTIME_WRAPS := -Wl,--wrap=d2r_register_kernel32_memory \
                      -Wl,--wrap=d2r_register_kernel32_process \
                      -Wl,--wrap=d2r_register_kernel32_files \
                      -Wl,--wrap=d2r_register_kernel32_sync \
                      -Wl,--wrap=d2r_register_kernel32_text \
                      -Wl,--wrap=d2r_register_advapi \
                      -Wl,--wrap=d2r_register_user32 \
                      -Wl,--wrap=d2r_register_gdi32 \
                      -Wl,--wrap=d2r_register_misc \
                      -Wl,--wrap=d2r_register_audio_stubs \
                      -Wl,--wrap=d2r_register_import_gap \
                      -Wl,--wrap=d2r_register_kernel32_boot \
                      -Wl,--wrap=d2r_register_socket_stubs \
                      -Wl,--wrap=d2r_register_winsock \
                      -Wl,--wrap=d2r_register_shim \
                      -Wl,--wrap=d2r_register_shim_ordinal \
                      -Wl,--wrap=d2r_register_shim_ex \
                      -Wl,--wrap=d2r_register_shim_ordinal_ex \
                      -Wl,--wrap=d2r_dispatch_add_image \
                      -Wl,--wrap=d2r_registry_import \
                      -Wl,--wrap=d2r_kernel32_files_set_current_directory \
                      -Wl,--wrap=munmap \
                      -Wl,--wrap=d2r_mem_unmap \
                      -Wl,--wrap=pthread_join \
                      -Wl,--wrap=d2r_thread_group_begin \
                      -Wl,--wrap=d2r_thread_group_end

$(BUILD_DIR)/game_runtime_prepare_test: $(GAME_RUNTIME_PREPARE_TEST_SRC) \
                platform/host/game_runtime.h $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -Iplatform/host \
		-o $@ $(GAME_RUNTIME_PREPARE_TEST_SRC) $(GAME_RUNTIME_WRAPS) -pthread -lm

test-game-runtime-prepare: $(BUILD_DIR)/game_runtime_prepare_test
	timeout 25 $(BUILD_DIR)/game_runtime_prepare_test

test-game-runtime-prepare-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all \
		-Iruntime/include -Iplatform/host \
		-o $(BUILD_DIR)/game_runtime_prepare_test_san \
		$(GAME_RUNTIME_PREPARE_TEST_SRC) $(GAME_RUNTIME_WRAPS) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		timeout 25 $(BUILD_DIR)/game_runtime_prepare_test_san

.PHONY: test-runtime-retirement-review test-runtime-retirement-review-sanitize
RUNTIME_RETIREMENT_REVIEW_TEST_SRC := platform/host/game_runtime.c \
                                      tests/astra_wave38/runtime_retirement_review.c \
                                      $(GAME_RUNTIME_CORE_SRC) \
                                      $(GAME_RUNTIME_ADAPTERS_SRC)

$(BUILD_DIR)/runtime_retirement_review_test: $(RUNTIME_RETIREMENT_REVIEW_TEST_SRC) \
                platform/host/game_runtime.h $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -Iplatform/host \
		-o $@ $(RUNTIME_RETIREMENT_REVIEW_TEST_SRC) $(GAME_RUNTIME_WRAPS) -pthread -lm

test-runtime-retirement-review: $(BUILD_DIR)/runtime_retirement_review_test
	timeout 25 $(BUILD_DIR)/runtime_retirement_review_test

test-runtime-retirement-review-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all \
		-Iruntime/include -Iplatform/host \
		-o $(BUILD_DIR)/runtime_retirement_review_test_san \
		$(RUNTIME_RETIREMENT_REVIEW_TEST_SRC) $(GAME_RUNTIME_WRAPS) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		timeout 25 $(BUILD_DIR)/runtime_retirement_review_test_san

## Wave-40 focused registrations by the build-rules owner
## (w40-focused-registration, succeeding terminal w38-runtime-build per
## FLEET_WAVE40) from the owners' stable published evidence. Both lanes are
## dependency-free: no FFmpeg, SDL, pkg-config, private fixture or game
## input. test-cooperative-exit registers the completed w38 cooperative-exit
## Python gate exactly once: it freezes its own source closure (core
## CPU/dispatch frozen for independent review), then internally compiles and
## runs its probe plus both legacy lanes under gcc AND clang, so it must not
## run once per CC pass — tools/check_all.sh executes it a single time per
## run (see the runner's single-pass set). test-cine-surface-owner is the
## exact w38-surface-lease published closure (authored test +
## cine_surface_owner + cine_frame_copy + address_space, in the accepted
## order) with the single published GNU ld wrap, `timeout 30` per executable
## as published; sanitizer twins carry the repo ASan/UBSan convention (at
## least as strict as the owner's published clang ASan/UBSan run with leak
## detection). They prove the standalone surface allocation/lock owner and
## the frozen cooperative-exit core only — no Glide integration, provider
## composition, playback activation, USER32/CRT admission, boot, gameplay or
## aggregate claim. No global aggregate ran this wave: w40 USER32/CRT work
## is in root review, so lane verdicts bind to each run's own frozen
## closure.
.PHONY: test-cooperative-exit
test-cooperative-exit:
	$(PYTHON) tests/astra_wave38/test_cooperative_exit.py

.PHONY: test-cine-surface-owner test-cine-surface-owner-sanitize
CINE_SURFACE_OWNER_TEST_SRC := tests/astra_wave38/cine_surface_owner_test.c \
                               platform/host/cine_surface_owner.c \
                               platform/host/cine_frame_copy.c \
                               runtime/src/address_space.c

$(BUILD_DIR)/cine_surface_owner_test: $(CINE_SURFACE_OWNER_TEST_SRC) \
                platform/host/cine_surface_owner.h platform/host/cine_frame_copy.h \
                runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -Iruntime/include -Iplatform/host -o $@ \
		$(CINE_SURFACE_OWNER_TEST_SRC) -pthread -Wl,--wrap=d2r_mem_unmap

test-cine-surface-owner: $(BUILD_DIR)/cine_surface_owner_test
	timeout 30 $(BUILD_DIR)/cine_surface_owner_test

test-cine-surface-owner-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all \
		-Iruntime/include -Iplatform/host \
		-o $(BUILD_DIR)/cine_surface_owner_test_san $(CINE_SURFACE_OWNER_TEST_SRC) \
		-pthread -Wl,--wrap=d2r_mem_unmap
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		timeout 30 $(BUILD_DIR)/cine_surface_owner_test_san

## Wave-42 build-integration registration by the build owner
## (w42-build-integration, succeeding terminal w40-focused-registration per
## FLEET_WAVE42): the USER32 lane w40-focused-registration deferred in its
## outbox handoff (docs/fleet/outbox/w40-focused-registration.md), now
## registered with the exact w40-user32-exit published closure
## (docs/fleet/USER32_COOPERATIVE_EXIT.md): authored test plus exactly the
## six runtime sources runtime/src/{user32_adapters,user32shim,dispatch,
## cpu,pe_image,address_space}.c, -Iruntime/include, -pthread, C11
## -O1 -Wall -Wextra -Werror. No generated contracts and no other
## dependency; the fixture bounds its own deadlocks with alarm(). The
## sanitizer twin carries the repo ASan/UBSan convention (at least as
## strict as the owner's published runs). It proves the bounded opt-in
## USER32 callback stop-propagation fixture only (11 normal + 11 stopped
## + 11 legacy cases, nested ShowWindow/DestroyWindow, lock/depth
## recovery) — no production USER32 admission, certificate assembly,
## boot, gameplay or aggregate claim. Lane verdicts bind to each run's
## own frozen closure while wave-42 integration is in flight.
.PHONY: test-user32-cooperative-exit test-user32-cooperative-exit-sanitize
USER32_COOPERATIVE_EXIT_TEST_SRC := tests/astra_wave40/user32_cooperative_exit_test.c \
                                    runtime/src/user32_adapters.c \
                                    runtime/src/user32shim.c \
                                    runtime/src/dispatch.c \
                                    runtime/src/cpu.c \
                                    runtime/src/pe_image.c \
                                    runtime/src/address_space.c

$(BUILD_DIR)/user32_cooperative_exit_test: $(USER32_COOPERATIVE_EXIT_TEST_SRC) \
                $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -Iruntime/include -o $@ \
		$(USER32_COOPERATIVE_EXIT_TEST_SRC) -pthread

test-user32-cooperative-exit: $(BUILD_DIR)/user32_cooperative_exit_test
	$(BUILD_DIR)/user32_cooperative_exit_test

test-user32-cooperative-exit-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all \
		-Iruntime/include -o $(BUILD_DIR)/user32_cooperative_exit_test_san \
		$(USER32_COOPERATIVE_EXIT_TEST_SRC) -pthread
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/user32_cooperative_exit_test_san

## Wave-46 registration (w46-excel_register; succeeded by terminal
## w51-excel-gate-repair per FLEET_WAVE47/W51) — REPOINTED to the canonical
## harness by glm2-excel-production-closure (wave 44 bench #40), retiring
## the stale w45 shadow (txtbin outbox PROPOSAL 4, carried by the
## microdigs outbox PROPOSAL 2, open across three lanes). The w45 draft
## tests/astra_wave45/excel_compile_test.c is superseded by
## runtime/src/excel_compile_test.c — THE acceptance harness (units +
## 36-table bit-exact acceptance; strictly more checks than the 330-line
## w45 draft plus the acceptance tier the draft never had). The explicit
## rule still owns $(BUILD_DIR)/excel_compile_test (now naming the same
## source the runtime wildcard rule would pick, so `make runtime` runs
## THE acceptance), keeping the minimal link set test + compiler + header
## — no address_space or other runtime module, no generated contracts, no
## private fixture and no game input in the default invocation. The
## reference payloads and census txts are gitignored (build/glm2-txt-bin/,
## build/glm2-txt-census/); with them absent the acceptance tier SKIPs
## cleanly ("acceptance: SKIP") while authored units always run. The
## sanitizer twin carries the repo ASan/UBSan convention.
.PHONY: test-excel-compile test-excel-compile-sanitize
EXCEL_COMPILE_TEST_SRC := runtime/src/excel_compile_test.c \
                          runtime/src/excel_compile.c

$(BUILD_DIR)/excel_compile_test: $(EXCEL_COMPILE_TEST_SRC) \
                runtime/include/d2r/excel_compile.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -Iruntime/include -o $@ $(EXCEL_COMPILE_TEST_SRC)

test-excel-compile: $(BUILD_DIR)/excel_compile_test
	$(BUILD_DIR)/excel_compile_test

test-excel-compile-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all \
		-Iruntime/include -o $(BUILD_DIR)/excel_compile_test_san \
		$(EXCEL_COMPILE_TEST_SRC)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/excel_compile_test_san

## Wave-47 registration by the sole Makefile owner (w47-audio-registration,
## succeeding terminal w46-excel_register per FLEET_WAVE47): registers the
## two authored audio regression tests committed in de8b899 —
## tests/astra_wave45/audio_cleanup_retry_test.c (repair fault matrix) and
## tests/astra_wave45/runtime_integration_test.c (inverted integration
## closure). Each target runs exactly one focused test through
## tests/glm_wave47/audio_recipe.py, whose link closure is the portable
## SOURCES list AST-read from
## tests/astra_wave41/test_runtime_session_recipe.py exactly as the accepted
## W46_AUDIO_REVIEW reruns did: the real runtime/session/worker/binding/
## adapter modules (35 sources + test) with SDL3 via pkg-config as the only
## external dependency — no mock replaces any tested component, and the only
## fault injection is the tests' own published -Wl,--wrap contracts
## (pthread_create + d2r_mem_unmap; the cleanup-retry matrix adds malloc).
## The recipe freezes every input into a unique run dir under
## build/w47-audio-registration/ before compiling (C11 -O1 -g -Wall -Wextra
## -Werror, three include dirs, one nice-10 compiler at a time), so peer
## edits cannot mix revisions, and reports LIVE_DRIFT per run; sanitizer
## twins carry the repo ASan/UBSan convention with leak detection. Missing
## SDL3/pkg-config fails with DEPENDENCY_MISSING, never a silent skip.
## The committed test files are declared as explicit prerequisites so the
## registration census (tools/check_test_registration.py) sees the direct
## file references, and so a vanished fixture fails the lane loudly.
## No private assets, no aggregate, boot or whole-project claim.
.PHONY: test-audio-cleanup-retry test-audio-cleanup-retry-sanitize
test-audio-cleanup-retry: tests/astra_wave45/audio_cleanup_retry_test.c \
                          tests/glm_wave47/audio_recipe.py
	$(PYTHON) tests/glm_wave47/audio_recipe.py --test cleanup-retry --cc "$(CC)"
test-audio-cleanup-retry-sanitize: tests/astra_wave45/audio_cleanup_retry_test.c \
                          tests/glm_wave47/audio_recipe.py
	$(PYTHON) tests/glm_wave47/audio_recipe.py --test cleanup-retry --cc "$(CC)" --sanitize

.PHONY: test-audio-runtime-integration test-audio-runtime-integration-sanitize
test-audio-runtime-integration: tests/astra_wave45/runtime_integration_test.c \
                          tests/glm_wave47/audio_recipe.py
	$(PYTHON) tests/glm_wave47/audio_recipe.py --test runtime-integration --cc "$(CC)"
test-audio-runtime-integration-sanitize: tests/astra_wave45/runtime_integration_test.c \
                          tests/glm_wave47/audio_recipe.py
	$(PYTHON) tests/glm_wave47/audio_recipe.py --test runtime-integration --cc "$(CC)" --sanitize

## Wave-50 registration by the sole Makefile owner (w50-media-register,
## succeeding terminal w47-audio-registration per FLEET_WAVE50): registers the
## five completed focused media/data lanes as public Make targets. Each target
## runs exactly one committed focused test through its owner-published
## portable runner, reusing the EXACT closures published in docs/fleet/
## W48_AUDIO_COMPOSE.md (game_media_session), W47_DT1_RECIPE.md,
## W47_HEADER_CHECK.md, W47_EXCEL_LINKERS.md and W47_TBL_PORTABLE.md — no
## source closure is duplicated here. Every runner freezes its inputs into its
## own lane's private unique per-run build dir and compiles sequentially, one
## nice-10 compiler at a time. Missing toolchain dependencies fail loudly
## (compiler error / DEPENDENCY_MISSING), never a silent skip, never an
## install. test-game-media-session, test-dt1-recipe and test-public-headers
## already run the clang sanitizer variants inside their own recipes (and
## test-public-headers runs four toolchains), so they take no separate
## -sanitize twin; test-tbl-portable runs the authored portable mode only —
## real-corpus coverage stays the external explicit `--real` opt-in and is
## NOT a default of this lane, and dt1 real samples stay the explicit
## --sample opt-in. test-excel-linkers is the one registered lane without a
## committed runner; it gets this lane's own tests/glm_wave50/media_recipe.py
## (exact W47 two-source closure: excel_linker_test.c + excel_compile.c) with
## the repo sanitizer-twin convention. The committed test files are declared
## as explicit prerequisites so the registration census
## (tools/check_test_registration.py) sees direct file references and a
## vanished fixture fails the lane loudly. Existing Excel/audio/cine targets
## are preserved byte-exact; no aggregate, boot, production or private-asset
## scope.
.PHONY: test-game-media-session
test-game-media-session: tests/astra_wave48/game_media_session_test.c \
                          tests/astra_wave48/game_media_session_recipe.py
	$(PYTHON) tests/astra_wave48/game_media_session_recipe.py

.PHONY: test-dt1-recipe
test-dt1-recipe: tests/astra_wave46/dt1_shared_test.c \
                  tests/glm_wave47/dt1_recipe.py \
                  runtime/src/dt1.c runtime/include/d2r/dt1.h
	$(PYTHON) tests/glm_wave47/dt1_recipe.py

.PHONY: test-public-headers
test-public-headers: tests/glm_wave47/public_header_test.py
	$(PYTHON) tests/glm_wave47/public_header_test.py

.PHONY: test-tbl-portable
test-tbl-portable: tests/glm_wave47/tbl_portable_test.py \
                    tests/glm_wave45/tbl_real_test.py \
                    runtime/src/tbl.c runtime/include/d2r/tbl.h
	$(PYTHON) tests/glm_wave47/tbl_portable_test.py

.PHONY: test-excel-linkers test-excel-linkers-sanitize
test-excel-linkers: tests/astra_wave47/excel_linker_test.c \
                     runtime/src/excel_compile.c \
                     tests/glm_wave50/media_recipe.py
	$(PYTHON) tests/glm_wave50/media_recipe.py --test excel-linkers --cc "$(CC)"
test-excel-linkers-sanitize: tests/astra_wave47/excel_linker_test.c \
                     runtime/src/excel_compile.c \
                     tests/glm_wave50/media_recipe.py
	$(PYTHON) tests/glm_wave50/media_recipe.py --test excel-linkers --cc "$(CC)" --sanitize

## Accepted primary adapter (1bca787) and cine installer (20ffe9a).
## Authored fixtures only; each recipe runs GCC, Clang and ASan/UBSan serially.
## Primary requires pkg-config + SDL3; cine also checks the legacy default.
## Recipes own their unique output directories and compiler matrix (ignore CC).
## Explicit focused opt-ins; ordinary test/runtime defaults stay unchanged.
.PHONY: test-primary-adapter test-cine-install test-build-registration
test-primary-adapter: tests/astra_wave55/primary_adapter_test.c tests/astra_wave55/recipe.py
	$(PYTHON) tests/astra_wave55/recipe.py

test-cine-install: tests/astra_wave50/cine_install_test.c tests/astra_wave50/cine_install_recipe.py
	$(PYTHON) tests/astra_wave50/cine_install_recipe.py

test-build-registration: tests/astra_wave61/registration_test.py
	$(PYTHON) -B tests/astra_wave61/registration_test.py

## Accepted primary host lifecycle (landed as 5e26aa0; W65 stop-origin review
## acceptance) and checked Apple resource transfer (landed as 119e6cc; W63
## review acceptance). Each recipe runs its own GCC AND Clang (+ ASan/UBSan)
## matrix serially under nice -n 10 — self-matrixing, so no -sanitize twin and
## CC is deliberately ignored. Recipes freeze their authored-only closures into
## unique per-run dirs (primary: build/w64-primary-stop-origin-fix/verify-*,
## resource transfer: build/w62-apple-resource-transfer/verify-*), pin
## INPUTS_SHA256 and fail loudly on live drift or a missing dependency
## (primary needs pkg-config + sdl3; never a silent skip, never an install).
## The authored fixtures are explicit prerequisites so the registration census
## sees direct references and a vanished fixture fails the lane loudly.
## Explicit focused opt-ins; test/runtime defaults, CI and every existing
## recipe stay unchanged; no aggregate pass is claimed or added.
.PHONY: test-primary-host test-apple-resource-transfer
test-primary-host: tests/astra_wave62/primary_host_test.c \
                   tests/astra_wave62/primary_host_recipe.py
	$(PYTHON) -B tests/astra_wave62/primary_host_recipe.py

test-apple-resource-transfer: tests/astra_wave62/resource_transfer_test.c \
                              tests/astra_wave62/resource_transfer_recipe.py
	$(PYTHON) -B tests/astra_wave62/resource_transfer_recipe.py

## Wave-75 registration by the Makefile owner (w75-preflight-build-registration):
## registers the two accepted wave-71 lanes at their landing-commit bytes.
## test-excel-preflight (docs/fleet/W71_EXCEL_PREFLIGHT.md, landed as cfaded1;
## W72 hash-bound review acceptance) runs the self-matrixing
## tests/astra_wave71/recipe.py: it freezes its 17 authored inputs into a
## unique per-run dir under build/w71-excel-preflight/, then compiles and runs
## the composed preflight fixture under GCC AND Clang, each also with
## ASan+UBSan (C11 -Wall -Wextra -Werror, serial nice-10, 60s per-command
## bounds), pins INPUTS_SHA256 and fails on live drift — CC is deliberately
## ignored, so there is no -sanitize twin. It is auto-discovered by
## tools/check_all.sh as a default lane and executed exactly once per default
## run (single_pass): the whole added default cost is that one serial recipe
## (four compile+run lanes, authored-only, no game input, no boot).
## test-apple-primary-library-build (docs/fleet/W71_APPLE_LIBRARY_BUILD.md,
## landed as 93c51dc) runs tests/astra_wave71/apple_library_build_test.py: the
## default-OFF D2R_APPLE_BUILD_PRIMARY_HOST CMake library graph plus the
## unchanged W66 authored consumer linking d2rapple_primary_host, under GCC
## AND Clang. It is Linux-only (GNU ld wraps), needs CMake >= 3.24 and system
## SDL3/zlib/bzip2 dev packages, and is the heaviest registered lane, so it
## stays an explicit opt-in: tools/check_all.sh classifies it external (never
## a --list default), still single-passed when explicitly requested. The
## authored files are explicit prerequisites so the registration census sees
## direct references and a vanished fixture fails the lane loudly. Existing
## lanes, recipes, CI wiring and the runtime auto-rule stay byte-identical;
## no aggregate pass is claimed or added.
.PHONY: test-excel-preflight
test-excel-preflight: tests/astra_wave71/preflight_test.c \
                      tests/astra_wave71/recipe.py
	$(PYTHON) -B tests/astra_wave71/recipe.py

.PHONY: test-apple-primary-library-build
test-apple-primary-library-build: tests/astra_wave71/apple_library_build_test.py
	$(PYTHON) -B tests/astra_wave71/apple_library_build_test.py

## Wave-93 1.14d Win32 import adapters (21 shims: CreateEventW/CreateFileW,
## RtlCaptureContext, IsBadStringPtrA, SID/token, PSAPI, WinVerifyTrust/CRYPT32/ShellExecuteA)
.PHONY: test-win32-114d test-win32-114d-sanitize
WIN32_114D_TEST_SRC := tests/w93/win32_114d_adapters_test.c \
                       runtime/src/win32_114d_adapters.c \
                       runtime/src/kernel32_sync_adapters.c \
                       runtime/src/kernel32_files_adapters.c \
                       runtime/src/advapi_adapters.c \
                       $(WINSHIM_SEMANTICS_SRC)

$(BUILD_DIR)/win32_114d_adapters_test: $(WIN32_114D_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -Iruntime/include -o $@ \
		$(WIN32_114D_TEST_SRC) -pthread -lm

test-win32-114d: $(BUILD_DIR)/win32_114d_adapters_test
	mkdir -p $(BUILD_DIR)/win32_114d_fixtures
	$(BUILD_DIR)/win32_114d_adapters_test $(BUILD_DIR)/win32_114d_fixtures

test-win32-114d-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -fno-strict-aliasing -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include \
		-o $(BUILD_DIR)/win32_114d_adapters_test_san $(WIN32_114D_TEST_SRC) -pthread -lm
	mkdir -p $(BUILD_DIR)/win32_114d_san_fixtures
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/win32_114d_adapters_test_san $(BUILD_DIR)/win32_114d_san_fixtures

## Authored Ghidra fixture corpus; export it first using the documented command
INTEGER_FLAGS_FIXTURES ?= $(BUILD_DIR)/integer-instruction-fixtures

test-integer-flags: | $(BUILD_DIR)
	$(PYTHON) tools/recomp/test_integer_flags.py --output $(BUILD_DIR)/integer-instruction-tests \
		--fixtures "$(INTEGER_FLAGS_FIXTURES)"

test-integer-flags-unicorn: | $(BUILD_DIR)
	$(PYTHON) tools/recomp/test_integer_flags.py --output $(BUILD_DIR)/integer-instruction-unicorn \
		--fixtures "$(INTEGER_FLAGS_FIXTURES)" --unicorn

# Generic test rule: runtime/src/X_test.c links runtime/src/X.c (if present)
# + address_space.c + any extra modules listed in DEPS_X. Tests are isolated
# per module so one fleet agent's half-finished file can't break the others.
DEPS_unitcomp := runtime/src/cof.c runtime/src/animdata.c runtime/src/dcc.c runtime/src/d2pal.c
# glm2-shade-blit-promotion: pl2_shade_test drives the promoted PL2
# shade/blend blits over the composed authored/real town (pl2-shade-blit
# lane parity) — compose chain + palette apply + PL2 loader.
DEPS_pl2_shade := runtime/src/palette.c runtime/src/d2pal.c runtime/src/dt1.c runtime/src/tile_blit.c runtime/src/ds1.c runtime/src/map_compose.c
DEPS_winshim :=
# w40-crt-exit outbox request (Blocking: yes): crt_native's bounded stop
# checks call d2r_guest_stopped, so the generic runtime rule must link cpu.c.
DEPS_crt_native := runtime/src/cpu.c
DEPS_glide3x := runtime/src/glide3x_adapters.c runtime/src/misc_adapters.c runtime/src/kernel32_diag_adapters.c runtime/src/kernel32_process_adapters.c runtime/src/kernel32_rsrc_adapters.c runtime/src/user32shim.c runtime/src/dispatch.c runtime/src/pe_image.c runtime/src/cpu.c runtime/src/winshim.c
LDLIBS_winshim := -pthread
LDLIBS_dispatch := -pthread
LDLIBS_user32shim := -pthread
LDLIBS_glide3x := -pthread -lm
LDLIBS_mpq := -lz -lbz2 -pthread
# mixer_test spawns a stress thread; pthread must be explicit so the generic
# rule links on libcs where pthreads are not folded into libc (glibc < 2.34).
LDLIBS_mixer := -pthread
# fp80's CALLOTHER transcendental userops (f2xm1/log2, oracle-scoped) call
# libm; the generic _test rule needs the explicit link like mixer above.
LDLIBS_fp80 := -lm
.SECONDEXPANSION:
$(BUILD_DIR)/%_test: runtime/src/%_test.c $$(wildcard runtime/src/$$*.c) runtime/src/address_space.c $$(DEPS_$$*) $(wildcard runtime/include/d2r/*.h) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Iruntime/include -o $@ $(filter %.c,$^) $(LDLIBS_$*)

$(BUILD_DIR):
	mkdir -p "$(BUILD_DIR)"

# address_space keeps its self-test main inside the .c under -DD2R_SELFTEST.
$(BUILD_DIR)/address_space_test: runtime/src/address_space.c runtime/include/d2r/address_space.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DD2R_SELFTEST -Iruntime/include -o $@ runtime/src/address_space.c

## Adapter-lane acceptance (reviewed lanes, contract audit, integration driver)
.PHONY: test-owned-adapters test-adapter-contracts test-integration-driver
test-owned-adapters:
	CC="$(CC)" $(PYTHON) tests/claude_wave4/adapter_acceptance_fixtures/check_owned_matrix.py

test-adapter-contracts:
	CC="$(CC)" $(PYTHON) tools/recomp/test_adapter_contracts.py
	CC="$(CC)" $(PYTHON) tests/claude_wave4/adapter_acceptance_fixtures/protocol_controls/check_protocol.py
	CC="$(CC)" $(PYTHON) tests/claude_wave4/adapter_acceptance_fixtures/inventory_controls/check_inventory.py

test-integration-driver:
	$(PYTHON) tests/glm_wave1/integration_driver_test.py
	$(PYTHON) tests/glm_wave1/integration_driver_test.py --round4-mutations
	$(PYTHON) tests/glm_wave1/integration_driver_test.py --round6-mutations
	$(PYTHON) tests/glm_wave1/integration_acceptance.py --negative-control


# Portable audit tests are synthetic; the larger warning/stack sweep is separate.
.PHONY: test-portability portability-audit test-net test-xcheck
test-portability:
	$(PYTHON) -m unittest discover -s tests/portability -v

test-net:
	$(PYTHON) -m unittest discover -s tests/net -v

test-xcheck:
	$(PYTHON) -m unittest discover -s tests/xcheck -v

portability-audit:
	$(PYTHON) tools/portability/check.py

include platform/host/host.mk

clean:
	rm -rf -- "$(BUILD_DIR)"
