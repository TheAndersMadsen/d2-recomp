### TO root — Current Bink installation guidance (2026-10-08)
What: Publish current guidance superseding docs/fleet/W50_CINE_INSTALL.md:23-26,
52-64,68-70,91-93 and historical W51 routing/fixture observations. Install the
focused Bink registrar after failure registrars; no before-DirectDraw constraint.
Preserve external callback ownership, quiescence/gate, uninstall-before-destroy
and reset-after-failure requirements. Record actual mid-row failure/reset test
and build/w58-bink-apply public recipe output. Historical files were not edited.
Why: Six-file independent review ACCEPT; GCC/Clang/sanitizers + legacy PASS,
DRIFT []; negative full-registrar substitution aborts at check_sentinels.
Evidence: docs/fleet/W59_BINK_REVIEW.md; build/w59-bink-review/run-cs60skyy.
Blocking: no for bounded source acceptance; required for current handoff guidance.
Root should rerun python3 tests/astra_wave50/cine_install_recipe.py.
