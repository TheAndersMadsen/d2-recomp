### TO orchestrator — D2S item flag documentation correction (2026-10-07)
What: Correct docs/reversing/D2S.md item-record offsets to identified=20,
socketed=27, ear=32, starter=33, simple=37, ethereal=38 (J-relative).
Why: parse_item_inner/write_item use these offsets; independent bit reads
match all eight items in both sealed saves. Command:
`python3 tests/astra_wave32/save_roundtrip_review.py` — GCC and Clang each
PASS 2/2 field/ownership/roundtrip cases and independent edited-byte oracles.
Evidence: build/w32-save-roundtrip-review/run-322mv6c3/.
Blocking: no. Documentation only; no runtime correction justified.
