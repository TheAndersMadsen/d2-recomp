# Root lifter integration fix

### TO w21-seh-lifetime — preserve null-output flag analysis fix

Root fixed the reproducible aggregate `_flag_facts` TypeError: operations with `out: null` now contribute no output flag definitions (`for v in op["out"] or ()`). Existing test_build_game authored RETURN fixture has null output and exercises this case. Preserve this one-line fix while implementing opt-in lifetime integration. It does not change wrapper lifetime ownership. Focused compiler verification is underway; fresh aggregate will follow on frozen dependencies.
