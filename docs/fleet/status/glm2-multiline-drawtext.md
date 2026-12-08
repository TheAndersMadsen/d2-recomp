# glm2-multiline-drawtext — status (wave 44)

DONE. DT_WORDBREAK-style multi-line DrawTextA layout (text-over-map
proposal 3) landed as a harness-level contract: two real multi-line
ENG string.tbl blocks (records 720 / 730) word-wrapped at rect widths
104 / 100 and rendered over the real menupanel + ctrlpnl7 DC6s on the
real 1616x968 town render, verified per pixel per line, plus a real
overflow demonstration (rect w 12, 14 of 15 words honestly labeled).

- Which implementation: the production DrawTextA body has NO wrap
  (header: "WORDBREAK treated as absent"); the wrap layout lives in
  the NEW harness (md_wrap) and its adapter wiring is a PROPOSAL.
  The absence is pinned as a regression row (DT_WORDBREAK set ==
  unwrapped render).
- Test: tests/glm_wave2/multiline_drawtext_test.c (direct-build lane
  test; authored tier 216 checks always runs; REAL tier 6058 checks,
  SKIPs honestly without staging).
- Evidence: build/glm2-multiline-drawtext/run-001/ (gcc + clang +
  sanitizers; 4 PPMs incl. multiline_town_panels.ppm showcase; 3
  wrap-break tables; logs + evidence byte-identical across compilers
  and reruns; reflink sandbox under run-001/sandbox/).
- Doc: docs/fleet/MULTILINE_DRAWTEXT.md (contract, verification,
  pins, honesty, reproduction).
- Gates at close: make poc 0, make test 0, make runtime 0 (98 PASS /
  0 FAIL), repo_guard tree clean. No shared file touched.
