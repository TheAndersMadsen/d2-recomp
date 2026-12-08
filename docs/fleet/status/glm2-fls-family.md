# status — glm2-fls-family (wave 44)

Date: 2026-10-08. Lane: the Fls* family — does the guest import it, and
what fidelity do we owe? Census + decode only; no boot, no git writes,
production sources untouched (loader linked unmodified for evidence).

## Done

- `docs/fleet/FLS_FAMILY.md` — conclusive negative + decode: **zero
  Fls\*/\_fls\* imports in both images** (1.14b: 334 thunks, 1.14d: 371;
  KERNEL32 ordinal-free; no CRT DLL imported), so no Fls adapter is owed.
- **Cookie 0xfff008e0 DECODED (proven, not inferred):** it is the loader's
  synthetic IAT thunk `0xFFF00000 + 16·142` = `KERNEL32!TlsGetValue` in the
  booted 1.14b image (IAT slot 0x006cd330), confirmed via the shipped
  `d2r_pe_thunk_lookup` (gcc+clang identical). The CRT stores its bound
  TLS-getter *function pointer* in TlsAlloc slot 0 — the "FLS sentinel"
  reading is refuted; any 0xfff0xxxx guest value is our thunk region.
- **H3 CONFIRMED at string level:** the ring's probe args decode to the
  VC9/VC10 static-CRT FLS/EncodePointer detection block —
  `GetModuleHandleA("KERNEL32.DLL")` then `GetProcAddress` for
  EncodePointer/FlsFree/FlsSetValue/FlsGetValue/FlsAlloc (1.14b VAs
  0x6F3EBC..0x6F3F0C; same block in 1.14d at 0x6F290C). The spin is the
  Fls-family detection loop; TlsGetValue storage is faithful (TLS lane R02).
- `tests/glm_wave2/fls_family_test.py` — 14 fixtures pinning census
  negatives, probe-block presence, the 142 decode (1.14b) and the per-image
  warning fact (1.14d entry 142 = GetSystemTimeAsFileTime). Skips cleanly
  when priv/ is absent (verified with env-overridden paths: 15 skipped,
  exit 0).
- `build/glm2-fls-family/thunk_dump.c` — evidence harness linking shipped
  `pe_image.c` + `address_space.c` (build/ only, gitignored).

## Evidence

`python3 tests/glm_wave2/fls_family_test.py` → OK (14 tests, 1 expected
abstract-base skip). `make poc test runtime` exit 0.
`python3 tools/repo_guard.py tree` clean. Exact commands + outputs in the
outbox.

## Limits

The guest CRT consumer code was not decompiled (no boot, no Ghidra in this
lane): "function-pointer cache of the emulated-FLS getter" is
high-confidence CRT-source knowledge, clearly marked as inference in
FLS_FAMILY.md; the binary facts (thunk identity, probe strings, census) are
proven. Why the XP fallback never converges stays with the boot lane —
FLS_FAMILY.md §5 hands back three testable candidates (LastError
discrimination on failing GetProcAddress is the prime suspect and pairs
with TLS lane P1).
