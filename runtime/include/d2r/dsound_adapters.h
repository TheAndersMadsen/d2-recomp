/* Native DirectSound COM adapter. Guest addresses are data/dispatch identities;
 * no guest instructions are generated or executed. */
#ifndef D2R_DSOUND_ADAPTERS_H
#define D2R_DSOUND_ADAPTERS_H
#include "d2r/cpu.h"
#include "d2r/mixer.h"

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_DSOUND_REGION 0xD2A00000u
#define D2R_DSOUND_MAX_BUFFERS 128u

typedef enum d2r_dsound_mode {
    D2R_DSOUND_MIX = 0,      /* manual render for offline, host callback for live */
    D2R_DSOUND_SILENT = 1,   /* identical cursor progression, zero output */
    D2R_DSOUND_DISABLED = 2  /* DirectSoundCreate returns DSERR_NODRIVER */
} d2r_dsound_mode;

/* Process setup/teardown require guest thread quiescence. Lifecycle calls
 * (init, output_open, output_close, shutdown) must be serialized by the host.
 * shutdown closes/joins an attached output before destroying adapter state.
 * The adapter creates its own dedicated mixer. Mode is explicit, never inferred from host
 * time/environment. Guest memory must outlive shutdown. */
int d2r_dsound_init(d2r_memory *mem, d2r_dsound_mode mode);
/* 1: complete (also when already shut down); 0: guest allocations remain.
 * On 0 retain the arena and retry; init/output/COM admission stays closed.
 * Includes failed object/PCM VirtualFree from earlier releases/rollback.
 * Output is closed/joined once. The void wrapper retains the same retry state;
 * it does NOT establish that the arena may be destroyed. */
int d2r_dsound_try_shutdown(void);
void d2r_dsound_shutdown(void);
int d2r_register_dsound_adapters(void);

/* Optional host output ownership; no SDL dependency in the runtime.
 * open returns a paused stream (NULL on failure, with no resources retained).
 * start returns 0 on success. close must stop/join ALL renderer callbacks
 * before returning, even after a failed start. Hooks must not call lifecycle
 * APIs recursively; render/COM/pause calls remain safe during hooks.
 * Host initializes/quits its audio subsystem outside this API and keeps user
 * alive until close. The hook table is copied. Only MIX can attach output.
 * open returns -1 for invalid hooks, uninitialized/non-MIX state, an already
 * attached output, or backend failure. Start failure closes the stream.
 * close is idempotent and preserves COM objects, pause state and cursors;
 * reopening supports host route/device replacement. Do not manually render
 * while attached: that would advance guest cursors a second time. */
typedef void (*d2r_dsound_output_render_fn)(void *, float *, uint32_t);
typedef void (*d2r_dsound_output_pause_fn)(void *user, void *stream, int paused);
typedef struct d2r_dsound_output_hooks {
    void *(*open)(void *user, d2r_dsound_output_render_fn render, void *render_user);
    int (*start)(void *user, void *stream);
    void (*close)(void *user, void *stream);
} d2r_dsound_output_hooks;
int d2r_dsound_output_open(const d2r_dsound_output_hooks *hooks, void *user);
void d2r_dsound_output_set_pause_hook(void *stream, d2r_dsound_output_pause_fn fn);
void d2r_dsound_output_close(void);

/* Merge this sorted table into the process target table before guest calls.
 * Includes Create/Enumerate entry points for synthetic tests. Never replace
 * an existing game/gfx table with this table alone in a real host. */
const d2r_target *d2r_dsound_targets(uint32_t *count);
#define D2R_DSOUND_CREATE_VA (D2R_DSOUND_REGION + 0x100u)
#define D2R_DSOUND_ENUMERATE_VA (D2R_DSOUND_REGION + 0x110u)

/* Sole render entry: 48000 Hz stereo float. Thread-safe against COM controls.
 * SDL must invoke this callback, not render the internal mixer independently.
 * A device is opened only through explicit host output hooks. Offline time
 * advances only here.
 * Scratch PCM is native; audio render never touches guest memory. */
/* Host lifecycle pause: silence without advancing cursors; resume preserves
 * buffers/positions. Independent of SILENT mode, which does advance time. */
void d2r_dsound_set_paused(int paused);
void d2r_dsound_render(float *out, uint32_t frames);
void d2r_dsound_render_callback(void *user, float *out, uint32_t frames);

/* Auxiliary 48 kHz stereo S16 ring buffer mixed onto the DirectSound output
 * (used by streaming Bink cinematics). Thread-safe and lock-independent from
 * the main COM lock; honors pause and SILENT mode automatically. */
uint32_t d2r_dsound_aux_push_s16(const int16_t *interleaved_stereo, uint32_t frames);
void     d2r_dsound_aux_flush(void);
uint32_t d2r_dsound_aux_queued_frames(void);
#ifdef __cplusplus
}
#endif
#endif
