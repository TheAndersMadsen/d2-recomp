### TO root — real monmode-registration/monseq pair EXACT (2026-10-08)

What: Accept bounded research and standalone private-input reproducer in
`tests/astra_wave50/excel_real_pair_test.py`. For next implementation, retain
mode slot 0x0096BC5C across loader calls; sequence has its own slot 0x0096C7AC.
Use the four-byte monmode preparation schema at 0x00612750, not the distinct
52-byte full-table schema indexed by schemas.json. Production files unchanged.

Why: `python3 tests/astra_wave50/excel_real_pair_test.py` exited 0:
EXACT monmode original oracle rows=16 bytes=68; EXACT monseq original oracle
rows=1010 bytes=6064; EXACT retained monseq reference 6064 bytes; fresh collection
loses 1010 mode IDs; 31 frozen inputs, drift 0. Evidence:
`build/w50-excel-real/run-cqiyc_13/`. Full boundaries and original-execution
limitations are in `docs/fleet/W50_EXCEL_REAL.md`.

Blocking: no for compiler-pair validation. Production adoption still needs a
loader session owner, cleanup domains and repeated compile/write-mode policy.
No missing compiler type for this pair; no gameplay or 36-table claim.
