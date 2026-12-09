/* Real translated-game boot runner for Apple / portable SDL3 hosts (Gap A1).
 * Loads Game.exe from the imported/configured game directory, binds all Win32
 * and 1.14d IAT adapters, pumps live 8-bit palettized GDI presents into the
 * session capture backend, and executes the lifted guest entry on the worker
 * thread with cooperative stop/teardown.
 *
 * It is also where the host looks into the running game and steers it
 * (game_control.h): it reports what is on screen after every frame, and it
 * takes the target changes the touch layer queues between input messages
 * (D2R_APPLE_WM_TARGET, apple_user32_input.h) out of the message stream and
 * applies them, so the game never sees them.
 */
#ifndef D2R_APPLE_GAME_LAUNCH_H
#define D2R_APPLE_GAME_LAUNCH_H

#include "apple_session.h"
#include "user32_host_input.h"
#include "d2r/address_space.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct d2r_game_snapshot;
struct d2r_glide_backend;

typedef struct d2r_apple_launch_config {
    const char *game_root;   /* Host directory containing Game.exe + MPQs */
    const char *save_root;   /* Optional host save directory (may be NULL) */
    /* Optional. A name (letters, digits, - and _) for a set of saved games
     * of its own: the game then keeps its heroes in <game_root>/Diablo II/
     * Save-<name>/ instead of .../Save/, whatever the settings file says.
     * With a save_root that is that set's own, a scripted run neither lists
     * nor touches the player's heroes and settings. */
    const char *save_set;
    const char *cmdline;     /* Optional command line (NULL -> default) */
    int enable_audio;        /* 1 to omit -ns and bind DirectSound output */
    int use_glide;           /* 1 to launch -3dfx Glide (Perspective) mode */
    const struct d2r_glide_backend *glide_backend; /* Optional Metal Glide backend (NULL -> SW fallback) */
    /* The game keeps its options in the registry. With a save_root they are
     * stored in <save_root>/d2r-registry.txt and brought back at the next
     * launch. Touch hosts set this to start the game at 640x480, where
     * everything on screen is a quarter larger, unless the player has chosen
     * a resolution in the game's own video options. */
    int prefer_small_screen;
    /* Battle.net, by the player's choice. 0 (the default): the game cannot
     * reach the Internet — the Winsock lane stays offline and nothing leaves
     * the machine. 1: the game's own Battle.net code may connect to
     * Blizzard's classic gateways; the host then switches the lane to real
     * sockets and opens the egress allowlist to every address
     * (apple_network_policy.h says why). The game's code is not touched and
     * no traffic is inspected, edited or faked. */
    int battlenet;
    /* Optional host path for the lane's traffic log (JSON lines: every
     * socket call with the bytes transferred). Written with mode 0600 for
     * the length of the run. NULL: no log. */
    const char *net_log_path;
    /* Optional. Called on the game thread once for every frame the game
     * presents, where it pumps messages (nothing in the game moves then),
     * with what is on screen (game_control.h). Copy it and return. */
    void (*game_state)(void *user, const struct d2r_game_snapshot *snapshot);
    void *game_state_user;
    /* Optional thread-safe system clipboard bridge (called on guest thread;
     * must not re-enter user32shim or block on main thread). */
    int      (*clipboard_set)(void *user, const char *text, uint32_t len);
    uint32_t (*clipboard_get)(void *user, char *out, uint32_t cap);
    void    *clipboard_user;
    /* Diagnostics populated during/after run (read after worker join): */
    uint32_t iat_total;
    uint32_t iat_bound;
    uint32_t gdi_presents;
    uint32_t glide_presents;
    uint32_t guest_exit_code;
    uint32_t entry_va;
    int stopped_by_host;     /* the run ended because the session was stopped */
    /* Set once guest code has run. Windows ends every thread at ExitProcess;
     * this runtime cannot end a pthread that is inside guest code, so the
     * game's worker threads outlive the run. The arena, the loaded image and
     * the dispatch tables therefore stay valid until the host process exits:
     * the caller must keep the arena and must not start a second run. */
    int threads_retained;
    int trapped;
    char trap_msg[256];
} d2r_apple_launch_config;

int d2r_apple_game_launch_run(d2r_apple_session *session,
                              d2r_u32_host *boot_host,
                              d2r_memory *arena,
                              d2r_apple_launch_config *cfg);

#ifdef __cplusplus
}
#endif
#endif /* D2R_APPLE_GAME_LAUNCH_H */
