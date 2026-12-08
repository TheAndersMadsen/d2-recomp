/* SDL output hooks; caller owns SDL audio subsystem init/quit. */
#ifndef D2R_APPLE_AUDIO_H
#define D2R_APPLE_AUDIO_H
#include "d2r/dsound_adapters.h"
/* Pass to session_open_audio with user=NULL. No subsystem ownership transfer. */
const d2r_dsound_output_hooks *d2r_apple_audio_sdl_hooks(void);
#endif
