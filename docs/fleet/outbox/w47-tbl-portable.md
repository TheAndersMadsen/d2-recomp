# w47-tbl-portable outbox

No open requests. Nothing in this lane is blocked.

FYI context for lanes that care (no action requested):

- `tests/glm_wave45/tbl_real_test.py` changed in place at 09:37 today
  (tbl_hash recovery per `docs/fleet/W47_TBL_HASH.md`) while this lane
  was being built; `tests/glm_wave47/tbl_portable_test.py` imports that
  file read-only and pins its sha256 per run, so further edits there
  will show up as pinned-hash drift in `portable-manifest.json` rather
  than silently changing what this lane certifies.
