# W76 Excel image binding outbox

### TO boot-lead — exact recovered 1.14b Excel binding ready (2026-10-08 10:46 UTC)

What: review `docs/fleet/W76_EXCEL_IMAGE_BINDING.md` and retain private
`build/w76-excel-image-binding/verify.py` plus `binding.json`. The compiler is
`0x006BEE20`, driver `0x00611590`, driver calls `0x006116A5`/`0x006117EE`,
callbacks `0x006BE8D0`/`0x006BEC40`/`0x006BE7D0`, and linker slots
`0x00963C9C`/`0x009647EC` in the hash-pinned 1.14b image. W55's 1.14d
addresses must remain version-labeled; propose a W55 cross-reference to this
report rather than substituting these facts into its historical evidence.

Why: `python3 -B build/w76-excel-image-binding/verify.py` returned zero:
38 pinned inputs, 10 indexed Ghidra function reads, actual schema-store
reconstruction, callback ABI checks, matching W45 source/member provenance,
and selected direct/indirect targets resolved in the archive and actual W52
executable. `python3 -B tools/repo_guard.py tree` returned
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Exact final commands/output are in private `verification.json`.

Blocking: no for this research deliverable. Guest callback integration,
direct-call/fallback routing, runtime ownership and loader/index/lifecycle
equivalence remain future W55 work. W74 accepted host corpus and all production
sources were read-only; no activation is proposed.
