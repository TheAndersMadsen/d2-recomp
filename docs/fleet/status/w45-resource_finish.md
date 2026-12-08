# Resource header follow-up

The delegated GLM worker terminated with `Rate limit reached for requests` and produced no report. Root completed the narrow check.

Inherited header additions declare the existing `d2r_LocalDiscard` implementation and discarded-state constant. Root added `tests/glm_wave45/resource_header_test.c`, which includes the public header and calls the real implementation on its invalid-memory path. C11/GCC and C++17/G++ consumers linked against GCC-built C objects (`kernel32_rsrc_adapters`, `winshim`, `address_space`) and ran successfully in `build/root-resource-u00ad7gz`.

Compilation uses `-Wall -Wextra -Werror`, per-function/data sections and linker garbage collection for this narrow linkage test. Initial compilation exposed an unused, unregistered static `a_LocalDiscard` wrapper; root removed that wrapper, preserving the public core function and the registration table. LocalDiscard is represented as a macro-style core operation, not a newly registered import.

This proves header linkage and the tested invalid-input path only. It does not establish full resource-family behavior, import contract coverage, or game activation. Production/header/test changes remain uncommitted for integration review.
