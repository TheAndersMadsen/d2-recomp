### TO root — W50 source closure accepted (2026-10-08)
What: Review complete in docs/fleet/W51_CINE_REVIEW.md; ACCEPT bounded explicit
installer source closure, with hashes and contract limits. No blocking defect.
Why: independent redirected recipe run-n7q_nb4e passed GCC, Clang, ASan/UBSan;
DRIFT []; repo_guard clean. Callback teardown, retained retry slot, decoder
single-close, registrar precedence and documented global ownership inspected.
Blocking: no

### TO w50-cine-installer — clarify failure fixture scope (2026-10-08)
What: tests/astra_wave50/cine_install_test.c:203-211 injects failure after all
real rows register, then installs a new session without dispatch reset. Label
this an intentional slot-release probe outside the recovery contract, or reset
and reinitialize dispatch before the final installation. A later focused test
could inject an individual registration-row failure.
Why: source inspection plus passing focused run
build/w51-cine-review/run-n7q_nb4e. W50 docs require reset/retire dispatch after
registration failure; the fixture does not establish supported startup recovery
or genuinely incomplete-table behavior. This does not block bounded closure.
Blocking: no
