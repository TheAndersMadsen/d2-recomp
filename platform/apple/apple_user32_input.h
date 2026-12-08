#ifndef D2R_APPLE_USER32_INPUT_H
#define D2R_APPLE_USER32_INPUT_H
#include "apple_controls.h"
#include "user32_host_input.h"

/* Main-thread adapter. Host is borrowed: never installed, polled or destroyed.
 * Initialize before input delivery; host may be NULL for a platform-only app.
 * Attach once, before starting the guest. Stop/join guest before host teardown.
 * Use virtual controls exclusively for their keys/buttons: physical SDL input
 * must not independently drive the same held state (see USER32_INPUT.md). */
/* A target change travels in the guest's own message queue, between the
 * clicks around it, as this private message (wParam and lParam carry the two
 * words of d2r_game_target_pack). Whoever pumps the queue for the guest takes
 * it out and applies it; the game never sees it. */
#define D2R_APPLE_WM_TARGET 0x8D32u /* WM_APP + 0x0D32 */

typedef struct d2r_apple_user32_input {
    d2r_u32_host *host;
    d2r_apple_controls *controls;
    void *keyboard_user;
    void (*keyboard)(void *, int);
} d2r_apple_user32_input;
void d2r_apple_user32_input_init(d2r_apple_user32_input *input,
    d2r_apple_controls *controls, d2r_u32_host *host,
    void (*keyboard)(void *, int), void *keyboard_user);
/* Refuses replacement of a live host. NULL host is not an attachment. */
int d2r_apple_user32_input_attach(d2r_apple_user32_input *input, d2r_u32_host *host);
/* Retry releases and pending snapshots every main iteration, even paused.
 * This owns host service, not SDL event polling or guest queue draining. */
void d2r_apple_user32_input_service(d2r_apple_user32_input *input);
/* Cancel before pause/focus loss/overflow; keep servicing AND guest draining
 * until queued releases are admitted. This is not an all-worker pause fence. */
void d2r_apple_user32_input_cancel(d2r_apple_user32_input *input);
#endif
