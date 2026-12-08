# RSRC_LOCALALLOC — KERNEL32 resource + local-memory adapters (wave 44)
Owner: `glm2-rsrc-localalloc-relaunch` (fresh relaunch). LANDED:
`runtime/src/kernel32_rsrc_adapters.c` + `.h`; gcc+clang `-Wall -Wextra
-Werror` clean, ASan/UBSan clean, deterministic; `make runtime` 31/31
PASS incl. `runtime/kernel32_rsrc_adapters` (3735 checks).
Covers the catalogue-verified resource rows (FindResourceA 12 B,
LoadResource 8, LockResource 4, SizeofResource 8, FreeResource 4) that
kernel32_w_adapters.c held as honest gaps alongside LocalAlloc/LocalFree
— 14 registrations total (those 7 + FindResourceW, EnumResourceNamesA/W,
LocalReAlloc/Size/Lock/Unlock beyond census; the contract-gated
dispatcher traps those until catalogue rows exist).

## Pattern reuse — lng.c attribution (read-only)
The .rsrc walk is DERIVED from `runtime/src/lng.c` (LNG_READER.md):
raw-file parse, data dir [2], three-level tree (type → name → language
→ 16-byte data entry), offsets relative to the START of the resource
directory, whole-tree proof at open, fan-out cap, span-checked leaves,
borrowed zero-alloc views. lng.c is read-only and a shared helper would
have touched it, so the minimal walk is copied with an attribution
header. Deltas: find matches ANY language (FindResource has no lang
argument), named levels match case-folded ANSI/Latin-1 names, type dirs
enumerate by NAME. The test opens the SAME fixture with `d2r_lng_open`
and pins count + first-leaf equality.

## API (runtime/include/d2r/kernel32_rsrc_adapters.h)
Walker: `d2r_rsrc_open/count/at/find/find_named/name_at/names_of_type`
(errors D2R_RSRC_*). Registry: `d2r_rsrc_set_module(hmodule, bytes,
len)` binds raw PE bytes (NULL hModule = D2R_MODULE_HANDLE);
`d2r_rsrc_reset` tears down. Local family `d2r_LocalAlloc/Free/ReAlloc/
Size/Lock/Unlock` over the process heap via the d2r_Heap* bodies the
Global family uses. FIXED = identity handle; LMEM_MOVEABLE =
`D2R_LOCAL_HANDLE_BASE|slot` (512 slots), real lock counts, LMEM_MODIFY
fixed→movable (movable→fixed rejected 87), zero-byte movable =
DISCARDED (Lock NULL + 157, realloc re-materializes, to-0 discards).
Errors: 87 bad flags (Win32 0x0F72 + MOVEABLE; ReAlloc + MODIFY), 8, 6,
158 NOT_LOCKED, ERROR_SUCCESS on clean drop-to-zero; Lock/Unlock of
fixed blocks are Win32 identity/TRUE. Adapters: FindResourceA/W
(MAKEINTRESOURCE or guest strings, 1813 vs 1814 miss selection, HRSRC =
`D2R_RSRC_HRSRC_BASE|slot`, A/W/case variants reuse ONE handle via
folded FNV key), LoadResource (copies the leaf into the arena ONCE,
cached — deviation: Win32 maps, we copy so LockResource is a
guest-readable linear address), LockResource identity, SizeofResource
exact, FreeResource (re-copy on next load), EnumResourceNamesA/W
(guest callback via d2r_call_guest; callback 0 stops, still TRUE).

## Test matrix (tests/glm_wave2/kernel32_rsrc_adapters_test.c)
Authored resource-only PE fixture (test_pe.py/lng_test.c style):
RT_STRING block; RT_RCDATA with an ORDINAL name in TWO languages plus a
NAMED ("Table") name. Count/at order, find first-lang, case-fold
misses, name enum, header rejections, truncation at EVERY byte below
the validity threshold, determinism, NULLs, lng cross-check; Local
fixed/movable/discarded lifecycle, lock discipline, MODIFY both ways,
flag rejection; adapters: hit/miss/ordinal/named, 1812/1813/1814, HRSRC
reuse, Load/Lock/Size/Free, enum full/stop/W/miss, widths, forget.
`make runtime` builds runtime/src test files only (lng lane documented
the same); runtime/src/kernel32_rsrc_adapters_test.c is a one-line
#include shim of the canonical tests/glm_wave2/ file.

## PROPOSALS (files this lane does not own)
1. winshim.h aliases ("kernel32: heap / process" block) so emitted
   lifted C reads like the source; Local is already guest-callable via
   the dispatcher (resource adapters stay dispatch-only). Hunk:
```diff
 #define GlobalSize               d2r_GlobalSize
+#define LocalAlloc               d2r_LocalAlloc
+#define LocalFree                d2r_LocalFree
+#define LocalReAlloc             d2r_LocalReAlloc
+#define LocalSize                d2r_LocalSize
+#define LocalLock                d2r_LocalLock
+#define LocalUnlock              d2r_LocalUnlock
```
2. kernel32_w_adapters.c: drop FindResourceA, LoadResource, LockResource,
   SizeofResource, FreeResource, LocalAlloc, LocalFree from `k_gaps`
   (covered by `d2r_register_kernel32_rsrc()` here).
3. game_runtime boot wiring: after `d2r_dispatch_init()`, call
   `d2r_register_kernel32_rsrc()` and `d2r_rsrc_set_module(D2R_MODULE_
   HANDLE, raw, len)` with the pe loader's image bytes.
4. metadata/win32-import-contracts.json: rows for the 9 beyond-census
   names (stack widths 12/16/16/16/4/4); not this lane's file.
## FINDRESEX — FindResourceExA/W + custom string TYPEs (glm2-rsrc-exa, wave 44)

Landed on top of the walk above. REMAINS at the bottom of this file is
superseded by the list here.

Walk core: `d2r_rsrc_query` + `d2r_rsrc_find_q` generalize find to
(type ID | case-folded ANSI type string) x (name ID | case-folded ANSI
name string) x optional LANGID. `have_lang` selects the Ex
best-language rule — exact LANGID (priority 2) > neutral lang 0 (1) >
any other (0) — evaluated over the whole tree with the FIRST leaf at
the best priority winning (deterministic directory order, so no
ordering surprises when a type dir lists languages in any order);
`have_lang == 0` keeps FindResource's first-leaf rule exactly.
`d2r_rsrc_find` / `d2r_rsrc_find_named` are thin wrappers of find_q.
Named-type enumeration mirrors the ID enumerators:
`d2r_rsrc_names_of_type_named` / `d2r_rsrc_name_at_named`.

Adapters: `FindResourceExA/W` registered (nargs 4, 16 B stack, beyond
census — argument order is (HMODULE, lpType, lpName, wLang), TYPE
before NAME). String TYPEs are now accepted
everywhere: FindResourceA/W and EnumResourceNamesA/W read lpType as a
guest string when it is not MAKEINTRESOURCE (A: ANSI; W: UTF-16 folded
to Latin-1, code units > 0xFF are a type miss 1813 / name miss 1814;
unreadable guest string is 87). Error selection is unchanged: 1812
module/open, 1813 missing type directory (ID or name), 1814 name miss.
For string types the enum callback receives the guest string pointer
as its `type` argument, as Win32 does.

HRSRC identity: the slot reuse key is (module, TYPE identity, name
identity, leaf lang) where the TYPE identity is the ID or a folded
FNV of the type name — so ID-typed and string-typed handles can never
collide, A/W variants of one query still share one handle, Ex queries
that resolve to different leaves get different handles, and
FindResourceEx(exact first-leaf lang) == FindResourceA handle.

Test matrix additions (fixture 2, `build_strtype_pe`): a custom string
TYPE "MYTYPE" carrying ordinal 42 (langs 0x409, 0x407 — no neutral)
and named "Alpha" (langs 0x409, NEUTRAL 0, 0x407), so exact, neutral
and first steps each land on a distinct leaf; walker + adapter Ex
cases, enum-by-string-type (A/W, callback sees the string type),
near-miss negatives ("MYTYPES", "10"-as-string never matches type ID
10), fixture-2 truncation sweep. Suite: 5696 checks (was 3735), gcc +
clang `-Wall -Wextra -Werror` clean, ASan/UBSan clean,
`make runtime` 31/31 PASS.

REMAINS: catalogue rows for the beyond-census names (FindResourceW,
FindResourceExA/W, EnumResourceNamesA/W, LocalReAlloc/Size/Lock/
Unlock/Discard — proposal 4 grows by 2); boot wiring (proposal 3).

## LOCALDISCARD — the last Local-family member (glm2-localdiscard, wave 44)

`d2r_LocalDiscard(HLOCAL)` implemented explicitly (not via the
minwinbase.h macro `LocalReAlloc(h,0,LMEM_MOVEABLE)`) so fixed handles
fail per MSDN ("if a process attempts to discard a fixed or locked
object, the function fails"; failure = NULL) instead of taking the
ReAlloc path. Semantics: movable + unlocked -> block freed, slot enters
LMEM_DISCARDED, SAME handle returned (stays valid); LocalSize -> 0,
LocalLock -> NULL + 157, LocalUnlock -> 0 + 158, ReAlloc re-materializes
zeroed under the same handle. Fixed OR locked -> NULL + 87, object
untouched. Already-discarded -> idempotent success. NULL/bad movable
tag -> NULL + 6. Registered (1 arg, 4 B stack; table now 17 rows).
Tests: `test_local_discard` lifecycle/fixed/locked/errors + dispatch
marshaling; suite 5696 -> 5745 checks, gcc+clang -Wall -Wextra -Werror
and ASan/UBSan clean, `make runtime` 53/53 PASS.
