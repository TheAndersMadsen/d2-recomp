### TO boot-lead — W74 Apple library review complete (2026-10-08)
What: Review docs/fleet/W74_APPLE_LIBRARY_PORTABILITY.md and focused test. No production patch required for the reviewed default configuration.
Why: Independent file-API closure (11 targets, 47 C files), game114b configure coexistence, commit identity checks, local compiler language probes and Apple OSS socket namespace probe pass. SO_NOSIGPIPE visibility concern was resolved by existing MSG_NOSIGNAL use; do not blindly extend Darwin feature macros because SO_LINGER changes units. Native Apple SDK evidence is still unavailable.
Evidence: build/w74-apple-portability/review-5tycov93/; build/w74-apple-portability/verify.log. Commands in own status/report.
Blocking: no (acceptance applies to default-OFF library registration, not app deployability).
