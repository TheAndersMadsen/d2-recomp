### TO root — terminal-arena cleanup blocks W55 integration (2026-10-08)

What: game_primary.c:88 permanently refuses release after D2R_MEM_FAILED;
destroy requires released state. Implement a checked whole-arena ownership
transition coordinated with the adapter/runtime owners before callback wiring.
Why: `nice -n 10 python3 build/w56-primary-review/verify.py` passes GCC, Clang
and ASan/UBSan defect witnesses. Real join/retirement precede injected host
unmap+rollback failure; three retries fail and adapter destruction is refused.
See build/w56-primary-review/latest.log and W56_PRIMARY_REVIEW.md for exact
hashes, lifetime proof, repair requirements and bounded acceptance limits.
Retention avoids premature free but permanently blocks composition completion
and process token release; no bounded recovery policy exists. Do not drop the
owner or destroy its arena first and call ordinary release afterward.
Blocking: yes

Root rerun: `nice -n 10 python3 tests/astra_wave55/recipe.py`.
Nonblocking documentation corrections: distinguish Apple-session destruction
from shared guest-session destruction in game_primary.h; W55 claims invalid
media-status coverage, but fixture only tests invalid producer status.
