/* d2r/audio_deferred_adapters.c — see the header for the family contract.
 * This file registers EXISTING bodies against the verified ordinals; it
 * adds no behavior of its own. The ijl11 half of the deferred surface
 * moved to its own boot lane: runtime/src/ijl11_adapters.c (the bodies'
 * home TU — it was an orphan, and the boot probe compiles only
 * <lane>_adapters.c units, so the registration had to live beside the
 * bodies). This lane binds the deferred DSOUND pair. */
#include "d2r/audio_deferred_adapters.h"

#include "d2r/audio_stub_adapters.h"

/* The verified 1.14b Game.exe import ordinals (observed IAT). */
#define DSOUND_ORD_CREATE    1u
#define DSOUND_ORD_ENUMERATE 2u

int d2r_register_audio_deferred(void) {
    return d2r_register_audio_stub_dsound_ordinals(DSOUND_ORD_CREATE,
                                                   DSOUND_ORD_ENUMERATE);
}
