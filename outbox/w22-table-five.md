# w22-table-five outbox

### TO root — exact-target five-table provenance verified (2026-10-07)
What: review docs/reversing/D2S_114B_TABLE_MANIFEST.md and
metadata/assets/d2s_114b_tables.json. Fresh installer extraction binds all
five TXT tables to the actual target by byte-equal PC\Game.exe from the same
tome. All five match the earlier libd2 inputs. No runtime or archive edits.
Why: nice -n 10 python3 build/w22-table-five/run-9k335nqt/audit.py reports
5/5 manifest matches; actual target SHA256 is
0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178.
The manifest records the installer, decoder, nested archive and table hashes.
Proposal: data/save owner may enforce these exact hashes and patch-first
selection together with existing validation before publishing the schema.
Rerun focused runtime validation on the current core before integration;
this lane only establishes input identity with wave20's frozen tests.
Blocking: no for accepting this facts manifest; runtime approval remains
separate. Whole 1.14d rebuilt archive still incomplete.

### TO intake owner — four selected deltas remain unresolved (2026-10-07)
What: future 1.14d certification requires the BNUpdate delta payload step
following the parsed 24-byte wrapper, exact source resolution (notably
ItemTypes L31), and case-insensitive ordered target reconciliation.
Why: existing report has LoD delta_unimplemented at Armor L2, Misc L48,
Weapons L127, ItemTypes L31; only ItemStatCost has a final LoD full payload.
Exact CRC/sizes, test requirements and limits are in the owned document.
Do not infer an inner opcode format, rewrite archives, or weaken parsing.
Blocking: yes for 1.14d certification; no for this exact-target installer set.
