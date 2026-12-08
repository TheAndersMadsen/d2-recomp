# status — glm2-rsrc-exa (wave 44)

Lane: KERNEL32 resource adapters — FindResourceExA/W + custom string
TYPEs (succession lane over glm2-rsrc-localalloc-relaunch).

State: LANDED (2026-10-08).

Delivered:
- runtime/src/kernel32_rsrc_adapters.c — walk core gained the
  FindResourceEx best-language rule (exact LANGID -> neutral 0 -> first
  leaf; first-at-best-priority wins, deterministic) via
  d2r_rsrc_find_q/d2r_rsrc_query, and custom string TYPEs: the TYPE
  level matches case-folded ANSI names for find AND enumeration
  (d2r_rsrc_names_of_type_named / d2r_rsrc_name_at_named). Adapters:
  FindResourceExA/W registered (4 args, 16 B stack; TYPE before NAME),
  FindResourceA/W + EnumResourceNamesA/W now accept string types
  (A: ANSI, W: UTF-16 folded to Latin-1); HRSRC reuse key extended to
  (module, TYPE identity, name identity, leaf lang). 16-row table.
- runtime/include/d2r/kernel32_rsrc_adapters.h — d2r_rsrc_query +
  d2r_rsrc_find_q + the two named-type enumerators, docs updated.
- tests/glm_wave2/kernel32_rsrc_adapters_test.c — fixture 2
  (build_strtype_pe: string TYPE "MYTYPE", ord 42 [0x409, 0x407] and
  named "Alpha" [0x409, neutral 0, 0x407]); Ex core + adapter cases
  (exact/neutral/first, A/W handle sharing, error selection), enum by
  string type, fixture-2 truncation sweep. runtime/src shim untouched.
- docs/fleet/RSRC_LOCALALLOC.md — FINDRESEX section appended; REMAINS
  updated (LocalDiscard, catalogue rows, boot wiring).

Verify (2026-10-08):
- gcc and clang -std=c11 -O0 -Wall -Wextra -Werror direct builds:
  5696 checks, 0 failed (both).
- ASan+UBSan (detect_leaks, halt_on_error) both compilers: 5696
  checks, 0 failed.
- make runtime: 31/31 PASS, 0 FAIL incl. PASS runtime/
  kernel32_rsrc_adapters (5696 checks, 0 failed).
- python3 tools/repo_guard.py tree: clean (0 violations).

Notes:
- The pinned "string type" miss on fixture 1 still observes 1813 —
  the reason moved from "types are ID-only" to "no type NAME matches";
  same Win32 error selection, new capability behind it.
- FindResourceEx argument order quirk documented (lpType precedes
  lpName); plain FindResource keeps (lpName, lpType).
