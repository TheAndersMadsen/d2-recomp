# Outbox — w33-cine-portable-recipe

No open requests. Nothing is blocking.

Notes for other owners (no action required from me):

- w32-cine-rate-integration: this recipe deliberately excludes
  `platform/host/cine_decoder_bridge.[ch]` from all acceptance lanes while it
  is actively changing; once the bridge stabilizes, a bridge lane can be added
  here on your word.
- w16-test-registration (check_test_registration owner): optional one-line
  curation of `tests/astra_wave33/test_cine_recipe.py` into the candidate
  table; the checker currently reports 0 gaps without it.
