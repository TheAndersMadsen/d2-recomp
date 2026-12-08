/* Linux/aarch64 developer-only SIGPROF leaf-PC and link-register sampling.
 * The link register is a caller clue, not a complete unwound stack. */
#define _GNU_SOURCE
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <ucontext.h>
#if !defined(__aarch64__) || !defined(__linux__)
#error "This developer sampler requires Linux/aarch64 ucontext"
#endif
static uintptr_t pcs[65536], links[65536];
static volatile sig_atomic_t used, dropped;
static void sample(int sig, siginfo_t *info, void *context) {
    (void)sig; (void)info;
    ucontext_t *u = context;
    sig_atomic_t i = used;
    if (i == 65536) { ++dropped; return; }
    pcs[i] = u->uc_mcontext.pc;
    links[i] = u->uc_mcontext.regs[30];
    used = i + 1;
}
static void report(void) {
    struct itimerval stop = {{0, 0}, {0, 0}};
    setitimer(ITIMER_PROF, &stop, NULL);
    signal(SIGPROF, SIG_IGN);
    for (sig_atomic_t i = 0; i < used; ++i)
        fprintf(stderr, "PERF_SAMPLE %lx %lx\n", (unsigned long)pcs[i], (unsigned long)links[i]);
    fprintf(stderr, "PERF_SAMPLE_TOTAL %d DROPPED %d\n", used, dropped);
}
__attribute__((constructor)) static void install(void) {
    struct sigaction action = {0};
    action.sa_sigaction = sample; action.sa_flags = SA_SIGINFO;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGPROF, &action, NULL)) abort();
    if (atexit(report)) abort();
    struct itimerval timer = {{0, 1000}, {0, 1000}};
    if (setitimer(ITIMER_PROF, &timer, NULL)) abort();
}
