/* BAD: registration starts a thread that outlives the call. */
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <time.h>

#include "fx_common.h"

static uint32_t shim_ret(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0; }
static void *napper(void *arg) {
    struct timespec ts = {0, 400 * 1000 * 1000};
    (void)arg;
    nanosleep(&ts, NULL);
    return NULL;
}

void d2r_register_kernel32_sync(void) {
    pthread_t t;
    pthread_create(&t, NULL, napper, NULL);
    pthread_detach(t);
    d2r_register_shim("KERNEL32.dll", "SetEvent", shim_ret, 1, D2R_CONV_STDCALL);
}
