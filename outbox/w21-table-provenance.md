# w21-table-provenance outbox

### TO root — keep schema provenance gate closed (2026-10-07)
What: review docs/reversing/D2S_TABLE_PROVENANCE.md. No runtime fix or archive
replacement is proposed. Require an approved version-bound five-table hash
manifest, resolved final patch targets and existing schema validation before
claiming complete version-matched save import. For the actual 1.14b target,
a future complete audit should start with the existing installer-derived
81470b76… archive, not the stale 918ab736… candidate.
Why: own private verify.py independently seek/reads malformed raw Armor and
Weapons from 918ab736…; 2/2 match wave20. Both members in installer-derived
81470b76… and rebuilt 410e37ac… match libd2, but the rebuilt intake explicitly
retains unverified LoD delta results (Armor L2; Weapons L127). Its 210
unverified targets and case-variant classic/LoD records preclude inferring
final 1.14d provenance from good-looking retained bytes. Full hashes,
commands, actual outputs and exact limits are in the owned document/status.
Blocking: yes for a complete version-matched schema claim; no for accepting
the standalone itemdb implementation. Preserve validation and archives.

This root-level outbox path follows the explicit task ownership list;
the usual docs/fleet/outbox path was not written.
