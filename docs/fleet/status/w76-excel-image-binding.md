# W76 Excel image binding

Status: **done for static image-specific binding; READY TO COMMIT**.

Exact report: `docs/fleet/W76_EXCEL_IMAGE_BINDING.md`.
Private stdlib-only read-only recipe:
`build/w76-excel-image-binding/verify.py`, with `binding.json` and retained
`verification.json` / `verification.txt`. Derived evidence is private only.

1.14b image SHA256:
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
Compiler `0x006BEE20`; driver `0x00611590`; calls
`0x006116A5`/`0x006117EE`; callbacks
`0x006BE8D0`/`0x006BEC40`/`0x006BE7D0`; slots
`0x00963C9C`/`0x009647EC`. Actual stride-4 registration and stride-6 monseq
schema construction is checked. Full stride-52 monmode remains excluded.

Last verified commands (both rc=0; verifier also run from `/` by absolute path):

```sh
python3 -B build/w76-excel-image-binding/verify.py
python3 -B tools/repo_guard.py tree
```

Key actual output:

```text
PASS provenance: 38 pinned files; image, retained exports/index, W45/W52 selected chain, production sources
PASS retained Ghidra rows: 10 indexed reads; instruction ranges bound to exact 1.14b PE
PASS schemas: monmode code/10 stride4 slot00963c9c; monseq 17/13/4/4/4 stride6 slots009647ec/00963c9c; end/0/0/0/0
PASS W52 executable: command PE hash matches; 2 driver and 3 callback direct BL targets; 7 final indirect pointers equal lifted symbol addresses
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The complete output, callback ABIs, retained export hashes and source/archive
resolution evidence are in the report. No current runtime binding or new
indirect invocation was executed. Production and W74's accepted sources/corpus
are untouched. No boot, rebuild, full export/sweep, guest mutation, network,
git write, nested agent, aggregate test or child-terminal lifecycle work.
Narrow task verification explicitly supersedes the generic aggregate rule.

READY TO COMMIT — exact tracked-file candidates:

- `docs/fleet/W76_EXCEL_IMAGE_BINDING.md`
- `docs/fleet/status/w76-excel-image-binding.md`
- `docs/fleet/outbox/w76-excel-image-binding.md`

Re-run the two commands above. Keep `build/w76-excel-image-binding/` private
and retained; its recipe/manifest are required for the static recheck.

NEXT: owner may reference this binding from W55 before designing a separately
reviewed image-pinned adapter. No activation or equivalence claim.
