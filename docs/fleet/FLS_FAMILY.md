# FLS_FAMILY.md — the Fls* lane: census, the 0xfff008e0 decode, H3 closed

Owner: `glm2-fls-family` (wave 44). Question: does the guest import
FlsAlloc/FlsGetValue/FlsSetValue/FlsFree (or msvcrt-era `_fls_*`), and what
fidelity do we owe? Fixture test: `tests/glm_wave2/fls_family_test.py`
(stdlib, skips when priv/ absent). Evidence harness:
`build/glm2-fls-family/thunk_dump.c` (build/ only — links the SHIPPED
unmodified `pe_image.c` + `address_space.c`). No boot was run; every runtime
fact below is read from frozen reports or computed statically from the
images with `tools/recomp/pe.py` / the shipped loader.

**Verdict: the guest imports ZERO Fls\* functions in both shipped images.
No Fls adapter is owed — ever. But the Fls family still matters: the frozen
boot-stall ring IS the static CRT's Fls/EncodePointer detection loop, and
the "cookie" 0xfff008e0 is decoded deterministically as our own synthetic
IAT thunk of KERNEL32!TlsGetValue. H3 is confirmed at the string+sequence
level.**

## 1. Census — conclusive negative

`priv/game/1.14d/Game.exe`: 18 DLLs, 371 thunks (342 by name, 29 by
ordinal). `priv/game/1.14b/PC/Game.exe`: 334 thunks. Both parsed with
`tools/recomp/pe.py` `imports()` and re-verified through the shipped loader
(`d2r_pe_load` + `d2r_pe_thunk_at`, 371/334 thunks, gcc and clang builds
byte-identical):

```
$ ./build/glm2-fls-family/thunk_dump priv/game/1.14d/Game.exe
loaded base=0x00400000 size=0x005ba000 entry=0x00682985 thunks=371
TLS thunk[170] @ 0xfff00aa0 KERNEL32.dll!TlsGetValue
TLS thunk[171] @ 0xfff00ab0 KERNEL32.dll!TlsAlloc
TLS thunk[172] @ 0xfff00ac0 KERNEL32.dll!TlsSetValue
TLS thunk[173] @ 0xfff00ad0 KERNEL32.dll!TlsFree
SUMMARY fls_named=0 tls_named=4 total=371

$ ./build/glm2-fls-family/thunk_dump priv/game/1.14b/PC/Game.exe
loaded base=0x00400000 size=0x005a6000 entry=0x006854f2 thunks=334
TLS thunk[142] @ 0xfff008e0 KERNEL32.dll!TlsGetValue      <-- the cookie
TLS thunk[143] @ 0xfff008f0 KERNEL32.dll!TlsAlloc
TLS thunk[144] @ 0xfff00900 KERNEL32.dll!TlsSetValue
TLS thunk[145] @ 0xfff00910 KERNEL32.dll!TlsFree
SUMMARY fls_named=0 tls_named=4 total=334
```

The negative is airtight:

- **No name containing "fls" (any case)** in either image's import table;
  no `Fls*`/`_fls_*` exact matches.
- **KERNEL32 carries zero ordinal thunks** in both images (ordinals exist
  only in WS2_32/DSOUND/ijl11), so Fls* cannot hide behind an unnamed
  KERNEL32 ordinal.
- **No CRT DLL is imported** (no msvcrt/msvcr*/ucrtbase/vcruntime) — the
  CRT is statically linked, so the msvcrt-era `_fls_*` export surface
  cannot be reached by the guest either.
- Cross-checks agree: `docs/fleet/IMPORT_CENSUS.md` (371 imports, 62
  missing) contains no Fls* entry, and `metadata/win32-import-contracts.json`
  has no Fls row.

Consequence: the guest can never CALL FlsAlloc/FlsGetValue/FlsSetValue/
FlsFree through an import thunk. Whatever Fls-class behavior exists must be
guest-internal (CRT code using Tls* + GetProcAddress), which is exactly
what the frozen rings show.

## 2. The 0xfff008e0 "cookie" — DECODED (not inferred)

The canonical stall ring (`build/claude-wave4/boot_runner/report.json`,
`runs[1].parsed.last`; that run's `cmd` boots
`priv/game/1.14b/PC/Game.exe --entry 0x6854f2`):

```
17 TlsAlloc -> 0
18 TlsSetValue(0, 0xfff008e0) -> 1
19 TlsGetValue(0) -> 0xfff008e0
20 GetModuleHandleA(0x006f3ecc) -> 0x7c000000
21 GetModuleHandleA(NULL) -> 0x00400000
22 GetProcAddress(0x7c000000, 0x006f3ebc) -> 0
23 TlsGetValue(0) -> 0xfff008e0     (19-22 repeat through seq 57+)
```

**Decode:** the loader assigns synthetic IAT thunk addresses as
`0xFFF00000 + 16·n` in bind order (LOADER.md §3). `0xfff008e0 =
0xFFF00000 + 16·142`, and bind-order entry 142 of the 1.14b image is
`KERNEL32.dll!TlsGetValue` (IAT slot `0x006cd330`). Confirmed through the
shipped loader, not just arithmetic:

```
$ ./build/glm2-fls-family/thunk_dump priv/game/1.14b/PC/Game.exe | grep COOKIE
COOKIE 0xfff008e0 = KERNEL32.dll!TlsGetValue (thunk_index=142 iat_slot=0x006cd330)
```

pe.py bind order equals `d2r_pe_load` thunk order (both put TlsGetValue at
142) — `fls_family_test.py::test_cookie_is_tlsgetvalue_thunk_142` pins this.

**Meaning (inference level: high-confidence CRT knowledge, clearly marked):**
`TlsSetValue(0, &TlsGetValue)` stores a *function pointer*, not data. On
real Windows the guest's IAT slot would hold kernel32's real `TlsGetValue`
VA; in our runtime it holds our synthetic thunk VA. A static CRT that binds
its TLS/FLS accessors through function pointers and caches the bound getter
per thread (the VC9/VC10-era emulated-FLS pattern) stores exactly this.
The TLS lane's R02 finding ("sentinel round-trips exactly") is therefore
correct behavior: the ring's `TlsGetValue(0) -> 0xfff008e0` is the CRT
reading back its own bound getter pointer. **The (index|0xfff00000)
"FLS-style sentinel" hypothesis is REFUTED at the provenance level** — the
`0xfff0xxxx` shape is OUR thunk-region layout; any such value a guest
stores is a code pointer into our synthetic region, decodable instantly as
`(V - 0xFFF00000) / 16` against the booted image.

Honesty note: thunk meaning is per-image. In the 1.14d image entry 142 is
`GetSystemTimeAsFileTime` (IAT slot `0x006cc358`). Always decode against
the actually booted image (the test pins both facts).

## 3. H3 — CONFIRMED: the spin is the CRT's Fls/EncodePointer probe loop

The ring's probe arguments are not opaque: `0x006f3ecc` etc. are string
literals in the 1.14b image (same block exists in 1.14d at 0x6f290c):

```
0x006f3ebc: 'EncodePointer'    0x006f3ef4: 'FlsSetValue'
0x006f3ecc: 'KERNEL32.DLL'     0x006f3f00: 'FlsGetValue'
0x006f3eec: 'FlsFree'          0x006f3f0c: 'FlsAlloc'
```

This is the textbook VC9/VC10 static-CRT **FLS/EncodePointer detection
block** (inference level: high-confidence CRT-source knowledge; the block's
presence in the binary is proven fact, pinned by the fixture test). Read
against the ring:

- seq 12/20 `GetModuleHandleA("KERNEL32.DLL") -> 0x7c000000` — module
  "exists";
- seq 13-16/22 `GetProcAddress(0x7c000000, "FlsAlloc"/"FlsGetValue"/
  "FlsSetValue"/"FlsFree"/"EncodePointer") -> 0` — no export ever resolves;
- seq 17-19 the CRT takes the XP-era fallback: emulated FLS over
  `TlsAlloc()` + cached function pointers (the cookie of §2);
- seq 19-57+ the loop re-reads slot 0 and re-probes forever.

H3 verdict: **CONFIRMED at string+sequence level** — the interleaved
failing probes are the Fls-family detection, not an unrelated mscoree
probe; TLS storage itself is faithful (TLS lane R02). The boot lane's
remaining unknown is only *why the fallback never converges* (see §5).

## 4. Fidelity owed

| layer | owed? | note |
|---|---|---|
| Fls\* import bindings | **NONE** | zero thunks; nothing for winshim.h/dispatch tables; nothing missing in the 62-list |
| `_fls_*` (msvcrt era) | **NONE** | no CRT DLL import; static CRT |
| Tls\* semantics under the guest FLS emulation | already owned by TLS lane | their P1 (TlsGetValue clear-on-success) is directly on this code path: the CRT discriminates `!pfn && GetLastError()` |
| GetProcAddress/GetModuleHandleA consistency | **NEW — kernel32_process** | our world answers "module exists (0x7c000000)" while every export lookup fails; real XP answers consistently (Fls\*/EncodePointer absent ⇒ GetProcAddress 0, and the CRT fallback converges — the game shipped on XP) |
| Fls callback-at-thread-exit contract | N/A (documented only) | if a future module ever imports Fls\*: FlsAlloc(index, cb) must run cb(NULL) at thread exit; not our problem today — zero imports |

If winshim ever grows Fls* for non-guest reasons, mirror the real contract
(index space per-thread, `FlsAlloc` returns `0` on failure, callbacks run
at thread exit even for slots allocated before the thread started). Until
then: **do not add Fls* adapters** — there is no guest path to them.

## 5. Handback to boot lane (sharpest framing)

The stall loop is: *static CRT, XP fallback taken (no native FLS), emulated
FLS state cached in TlsAlloc slot 0 as function pointers, then an endless
read-back + re-probe of `EncodePointer` in KERNEL32.DLL*. On real XP this
same code converges (game shipped there), with kernel32 exporting NONE of
the probed names — so "GetProcAddress returns 0" is the correct answer and
cannot alone be the spin driver. Candidates for the real non-convergence,
in testable order:

1. **LastError discrimination**: after our `GetProcAddress`/`GetModuleHandleA`
   return 0/nonzero, what does the guest see in TEB.LastErrorValue? The CRT
   binding pattern keys on `GetLastError()` (cf. TLS lane P1 for
   TlsGetValue). If our failing GetProcAddress leaves a stale/0 last error
   where XP sets `ERROR_PROC_NOT_FOUND` (127) / `ERROR_MOD_NOT_FOUND` (126),
   the CRT may loop re-trying a "transient" failure. One frozen-report
   check: does any captured line show SetLastError/GetLastError around seq
   20-22?
2. **EncodePointer emulation state**: XP CRT falls back to
   `ptr ^ (cookie|1)`; the cookie init (`__security_init_cookie`) ran at
   seq 0-4 (GetSystemTimeAsFileTime → QueryPerformanceCounter — the exact
   five-call fingerprint). If a later check re-reads one of those APIs and
   expects a value shape our shims don't produce, the encode/decode round
   trip diverges and the CRT retries.
3. **Pseudo-handle provenance**: `0x7c000000` came from the frozen tree's
   GetModuleHandleA. Today's D2R_MODULE_HANDLE is 0x00400000 and unknown
   names get 0+MOD_NOT_FOUND (winshim.h) — the live tree may already
   answer differently. Re-check against a current boot report before
   designing a fix.

Decode recipe for any future `0xfff0xxxx` value: `(V - 0xFFF00000)/16` →
bind-order index → `d2r_pe_thunk_at(img, idx)` on the booted image (or
pe.py `imports()` order, proven identical).

## 5b. Items 1/2 resolution (2026-10-08, astra-encodepointer-fls)

EncodePointer/FLS §5 items 1/2 are **RESOLVED-BY-ANALYSIS** — see
docs/fleet/ENCODEPOINTER_FLS_DESIGN.md: both binaries use identity
fallback for EncodePointer/DecodePointer (not XOR with a cookie); no
behavioral encoding/FLS change is justified (comment-only winshim diff
proposed in that doc). The canonical boot ring's spin is an unresolved
SEH-tail transfer after finite initialization — not an encoding-state
mismatch. Boot lane handoff: rerun with the accepted lift, checking
0x0068c9c9 → 0x0068c9fa; measure 1.14d separately.

## 6. Evidence index

- `tests/glm_wave2/fls_family_test.py` — 14 fixtures: census negatives
  (per image), probe-block presence, cookie decode, 1.14d per-image
  warning fact. Skips cleanly (exit 0) when priv/ is absent.
- `build/glm2-fls-family/thunk_dump.c` (+ gcc/clang binaries) — loader
  ground truth; `build/glm2-fls-family/` is gitignored, reproducible per
  the header comment.
- Frozen ring: `build/claude-wave4/boot_runner/report.json`
  `runs[1].parsed.last` (1.14b image, `--entry 0x6854f2`).
- String block VAs: 1.14b `0x006F3EBC..0x006F3F0C`; 1.14d
  `0x006F290C..0x006F295C` (names only — no Blizzard bytes here).
