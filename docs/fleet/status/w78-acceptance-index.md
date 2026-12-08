# w78-acceptance-index

Current task: W78 accepted focused-test index for commits d9e0ded..60335ed
(HEAD 60335ed), extending docs/fleet/W64_ACCEPTED_TEST_INDEX.md.

Last verified results (all read-only text checks; no compilers/CMake/boots/
matrices rerun):

- `nice -n 10 timeout 300 python3 -B build/w78-acceptance-index/verify.py`
  -> exit 0, 67 PASS / 0 FAIL,
  RESULT_SHA256=8b089e032af82547c83d4bd56dda305217996c59006f5057bae8ef6c46541645.
  Verifies: range ancestry; all seven focused Make targets (.PHONY, prereqs,
  exact `make -n` recipe); 23 tracked files byte-identical to their landing/
  acceptance commits (incl. Makefile + check_all.sh == 43ceafb); eight W72
  Excel source pins; registration census (8 fixtures REGISTERED to their own
  lanes, ci_covered=false); private evidence present=10 missing=0; W50 corpus
  manifest pin 2be1ed01… matches.
- `nice -n 10 timeout 110 python3 -B build/w76-excel-image-binding/verify.py`
  -> exit 0, all eight PASS lines (static 1.14b binding; private retained
  evidence, availability not clean-checkout proof).
- `make -n test-excel-preflight` / `make -n test-apple-primary-library-build`
  -> exact expected recipe lines, exit 0.

READY TO COMMIT:

- docs/fleet/W78_ACCEPTED_TEST_INDEX.md
- docs/fleet/status/w78-acceptance-index.md
- docs/fleet/outbox/w78-acceptance-index.md

Private (gitignored, do not commit): build/w78-acceptance-index/
(verify.py, verify-output.txt).

Orchestrator verify commands:

```sh
python3 -B build/w78-acceptance-index/verify.py          # expect exit 0, final PASS line
python3 tools/check_doc_links.py                         # expect clean (if it covers docs/fleet)
```

No production code, Makefile, tools/check_all.sh, or older evidence was
touched. No percentage, all-green, or activation claim is made; W77 callbacks
and W78 routing are recorded as active candidates without acceptance.
