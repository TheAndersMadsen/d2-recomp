/* Independent synthetic regression for dispatcher's per-thread CPU lifetime.
 * Links the production dispatcher, CPU, PE loader, arena, and Win32 shim.
 * No game code or bytes. The small import adapters below forward to the real
 * Win32 bodies; all registration is complete before native workers start.
 *
 * CloseHandle joins each exited shim thread before inspecting released memory
 * or destroying the arena. --skip-cancellation isolates the ExitThread leak
 * when testing a saved, pre-fix dispatcher under unsuppressed LeakSanitizer.
 * Deferred cancellation coverage uses a native worker with a manually mapped
 * TEB/stack: it tests dispatcher ownership, not winshim cancellation support.
 */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { WORKERS = 4, ROUNDS = 16, CANCELLATIONS = 8 };
#define IMAGE_BASE       0x00400000u
#define RETURN_GUEST     (IMAGE_BASE + 0x1000u)
#define EXIT_GUEST       (IMAGE_BASE + 0x1100u)
#define CALLBACK_GUEST   (IMAGE_BASE + 0x1200u)
#define CANCEL_OUTER     (IMAGE_BASE + 0x1300u)
#define CANCEL_INNER     (IMAGE_BASE + 0x1400u)
#define IAT              (IMAGE_BASE + 0x2080u)
#define OUTPUT          0x00600000u
#define CANCEL_TEB      0x00800000u
#define CANCEL_STACK    0x00900000u
#define CANCEL_SPAN     0x00010000u
#define TIMEOUT_MS      5000u

static _Atomic unsigned failures;
static _Atomic unsigned nested_callbacks;
static _Atomic unsigned cancel_outer_observed;
static _Atomic unsigned cancel_final_observed;
static d2r_memory *memory;
static d2r_cpu main_cpu;

#define CHECK(expression) do {                                             \
    if (!(expression)) {                                                  \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expression); \
        atomic_fetch_add(&failures, 1u);                                   \
    }                                                                     \
} while (0)

static void require(int expression, const char *what) {
    if (!expression) {
        fprintf(stderr, "FATAL: %s\n", what);
        exit(2);
    }
}

static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    fprintf(stderr, "CPU trap at 0x%08x: %s\n", pc, what);
    atomic_fetch_add(&failures, 1u);
}

static void memory_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    fprintf(stderr, "memory trap at 0x%08x: %s\n", info->addr, info->what);
    atomic_fetch_add(&failures, 1u);
}

static struct timespec deadline(void) {
    struct timespec time;
    require(clock_gettime(CLOCK_REALTIME, &time) == 0, "clock_gettime");
    time.tv_sec += TIMEOUT_MS / 1000u;
    return time;
}

/* Store encoded CPU identities so observations cannot act as LSan roots for
 * leaked heap allocations. Never retain a guest CPU pointer after joining. */
static uintptr_t cpu_identity(const d2r_cpu *cpu) {
    return (uintptr_t)cpu ^ UINTPTR_MAX;
}

static uint32_t register32(d2r_cpu *cpu, uint32_t reg) {
    return (uint32_t)d2r_reg_get(cpu, reg, 4);
}

static void guest_return(d2r_cpu *cpu, uint32_t result, uint32_t argument_bytes) {
    uint32_t sp = register32(cpu, D2R_REG_ESP);
    d2r_reg_put(cpu, D2R_REG_EAX, 4, result);
    d2r_reg_put(cpu, D2R_REG_EIP, 4, d2r_load32(cpu->mem, sp, 0));
    d2r_reg_put(cpu, D2R_REG_ESP, 4, sp + 4u + argument_bytes);
}

enum { IMPORT_CREATE, IMPORT_EXIT, IMPORT_WAIT, IMPORT_CODE, IMPORT_CLOSE,
       IMPORT_COUNT };
static const char *const import_names[IMPORT_COUNT] = {
    "CreateThread", "ExitThread", "WaitForSingleObject", "GetExitCodeThread",
    "CloseHandle"
};
static const uint32_t argument_count[IMPORT_COUNT] = { 6u, 1u, 2u, 2u, 1u };
static const d2r_import_contract contracts[IMPORT_COUNT] = {
    { "kernel32.dll", "CreateThread", 0, D2R_CONTRACT_STDCALL, 24 },
    { "kernel32.dll", "ExitThread", 0, D2R_CONTRACT_STDCALL, 4 },
    { "kernel32.dll", "WaitForSingleObject", 0, D2R_CONTRACT_STDCALL, 8 },
    { "kernel32.dll", "GetExitCodeThread", 0, D2R_CONTRACT_STDCALL, 8 },
    { "kernel32.dll", "CloseHandle", 0, D2R_CONTRACT_STDCALL, 4 }
};

static uint32_t shim_create(d2r_cpu *cpu, const uint32_t *args) {
    CHECK(d2r_current_cpu() == cpu);
    return d2r_CreateThread(cpu->mem, args[0], args[1], args[2], args[3],
                            args[4], args[5]);
}

static uint32_t shim_exit(d2r_cpu *cpu, const uint32_t *args) {
    CHECK(d2r_current_cpu() == cpu);
    d2r_ExitThread(args[0]);
    require(0, "ExitThread returned");
    return 0;
}

static uint32_t shim_wait(d2r_cpu *cpu, const uint32_t *args) {
    CHECK(d2r_current_cpu() == cpu);
    return d2r_WaitForObject(cpu->mem, args[0], args[1]);
}

static uint32_t shim_code(d2r_cpu *cpu, const uint32_t *args) {
    CHECK(d2r_current_cpu() == cpu);
    return (uint32_t)d2r_GetExitCodeThread(cpu->mem, args[0], args[1]);
}

static uint32_t shim_close(d2r_cpu *cpu, const uint32_t *args) {
    CHECK(d2r_current_cpu() == cpu);
    return (uint32_t)d2r_CloseHandle(args[0]);
}

static const d2r_shim_fn shims[IMPORT_COUNT] = {
    shim_create, shim_exit, shim_wait, shim_code, shim_close
};

/* Construct a PE32 with one import descriptor and independently authored
 * names. Native target functions, rather than image instructions, run guests. */
static uint8_t pe_bytes[0x800];
static void put16(uint32_t offset, uint16_t value) {
    pe_bytes[offset] = (uint8_t)value;
    pe_bytes[offset + 1u] = (uint8_t)(value >> 8);
}
static void put32(uint32_t offset, uint32_t value) {
    put16(offset, (uint16_t)value);
    put16(offset + 2u, (uint16_t)(value >> 16));
}

static void make_image(void) {
    const uint32_t coff = 0x84u, optional = 0x98u, sections = 0x178u;
    memset(pe_bytes, 0, sizeof pe_bytes);
    memcpy(pe_bytes, "MZ", 2);
    put32(0x3Cu, 0x80u);
    memcpy(pe_bytes + 0x80u, "PE\0\0", 4);
    put16(coff, 0x014Cu);
    put16(coff + 2u, 2u);
    put16(coff + 16u, 224u);
    put16(coff + 18u, 0x0102u);
    put16(optional, 0x010Bu);
    put32(optional + 16u, 0x1000u);
    put32(optional + 28u, IMAGE_BASE);
    put32(optional + 32u, 0x1000u);
    put32(optional + 36u, 0x200u);
    put16(optional + 40u, 4u);
    put16(optional + 48u, 4u);
    put32(optional + 56u, 0x3000u);
    put32(optional + 60u, 0x400u);
    put16(optional + 68u, 3u);
    put32(optional + 92u, 16u);
    put32(optional + 104u, 0x2000u);
    put32(optional + 108u, 40u);
    memcpy(pe_bytes + sections, ".text", 5);
    put32(sections + 8u, 0x1000u);
    put32(sections + 12u, 0x1000u);
    put32(sections + 16u, 0x200u);
    put32(sections + 20u, 0x400u);
    put32(sections + 36u, 0x60000020u);
    memcpy(pe_bytes + sections + 40u, ".idata", 6);
    put32(sections + 48u, 0x1000u);
    put32(sections + 52u, 0x2000u);
    put32(sections + 56u, 0x200u);
    put32(sections + 60u, 0x600u);
    put32(sections + 76u, 0x40000040u);
    put32(0x600u, 0x2040u);
    put32(0x60Cu, 0x20C0u);
    put32(0x610u, 0x2080u);
    memcpy(pe_bytes + 0x6C0u, "KERNEL32.dll", 13);
    uint32_t name_offset = 0xE0u;
    for (uint32_t i = 0; i < IMPORT_COUNT; ++i) {
        put32(0x640u + 4u * i, 0x2000u + name_offset);
        put32(0x680u + 4u * i, 0x2000u + name_offset);
        size_t length = strlen(import_names[i]) + 1u;
        require(0x600u + name_offset + 2u + length <= sizeof pe_bytes,
                "synthetic import fits");
        memcpy(pe_bytes + 0x600u + name_offset + 2u, import_names[i], length);
        name_offset += (uint32_t)(2u + length + 1u) & ~1u;
    }
}

static uint32_t import_call(d2r_cpu *cpu, unsigned index,
                            const uint32_t *args) {
    uint32_t sp = register32(cpu, D2R_REG_ESP);
    uint32_t result = d2r_call_guest(cpu,
                                    d2r_load32(cpu->mem, IAT + 4u * index, 0),
                                    args, argument_count[index]);
    CHECK(register32(cpu, D2R_REG_ESP) == sp);
    return result;
}

typedef struct observation {
    uintptr_t cpu;
    uint32_t teb, stack_limit, stack_base, sp, id, marker, exit_code;
} observation;

static observation observations[WORKERS];
static unsigned current_round;
static pthread_mutex_t gate_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gate_condition = PTHREAD_COND_INITIALIZER;
static unsigned arrivals;
static int gate_open;

static void guest_callback(d2r_cpu *cpu) {
    CHECK(d2r_current_cpu() == cpu);
    uint32_t value = d2r_load32(cpu->mem, register32(cpu, D2R_REG_ESP) + 4u, 0);
    d2r_reg_put(cpu, D2R_REG_EBX, 4, 0xBAADF00Du);
    atomic_fetch_add(&nested_callbacks, 1u);
    guest_return(cpu, value ^ 0x3F70AA15u, 4u);
}

static void guest_worker(d2r_cpu *cpu, int calls_exit) {
    uint32_t sp = register32(cpu, D2R_REG_ESP);
    uint32_t index = d2r_load32(cpu->mem, sp + 4u, 0);
    require(index < WORKERS, "worker parameter");
    observation *record = &observations[index];
    d2r_teb *teb = d2r_teb_current();
    CHECK(d2r_current_cpu() == cpu);
    CHECK(cpu != &main_cpu);
    CHECK(cpu->mem == memory);
    CHECK(register32(cpu, D2R_REG_EBX) == 0u);
    CHECK(d2r_reg_get(cpu, D2R_REG_FPUCW, 2) == 0x027Fu);
    CHECK(register32(cpu, D2R_REG_MXCSR) == 0x1F80u);
    CHECK(teb != NULL);
    record->cpu = cpu_identity(cpu);
    record->teb = register32(cpu, D2R_REG_FS_OFFSET);
    record->stack_limit = teb->stack_limit;
    record->stack_base = teb->stack_base;
    record->sp = sp;
    record->id = d2r_GetCurrentThreadId();
    record->marker = 0xCE000000u | (current_round << 8) | index;
    record->exit_code = (calls_exit ? 0xE7100000u : 0x52000000u) |
                        (current_round << 8) | index;
    CHECK(teb->self == record->teb);
    CHECK(d2r_load32(memory, record->teb + D2R_TEB_OFF_SELF, 0) == record->teb);
    CHECK(sp >= record->stack_limit && sp + 8u <= record->stack_base);
    CHECK(d2r_load32(memory, sp, 0) == D2R_GUEST_RET_SENTINEL);
    d2r_store32(memory, record->stack_limit, record->marker, 0);
    d2r_SetLastError(record->marker);
    d2r_reg_put(cpu, D2R_REG_EBX, 4, record->marker);

    /* Different CPU, same native thread: a callback must install its own
     * current CPU and restore the worker's context before returning. */
    d2r_cpu callback;
    d2r_cpu_init(&callback, memory);
    d2r_reg_put(&callback, D2R_REG_ESP, 4, sp - 0x100u);
    d2r_reg_put(&callback, D2R_REG_FS_OFFSET, 4, record->teb);
    CHECK(d2r_call_guest(&callback, CALLBACK_GUEST, &record->marker, 1u) ==
          (record->marker ^ 0x3F70AA15u));
    CHECK(d2r_current_cpu() == cpu);
    CHECK(register32(cpu, D2R_REG_EBX) == record->marker);
    CHECK(register32(cpu, D2R_REG_ESP) == sp);
    CHECK(register32(&callback, D2R_REG_EBX) == 0xBAADF00Du);

    struct timespec until = deadline();
    require(pthread_mutex_lock(&gate_mutex) == 0, "lock worker gate");
    ++arrivals;
    require(pthread_cond_broadcast(&gate_condition) == 0, "publish arrival");
    while (!gate_open) {
        int rc = pthread_cond_timedwait(&gate_condition, &gate_mutex, &until);
        if (rc == ETIMEDOUT) {
            CHECK(0 && "worker gate timeout");
            break;
        }
        require(rc == 0, "wait worker gate");
    }
    require(pthread_mutex_unlock(&gate_mutex) == 0, "unlock worker gate");
    CHECK(d2r_current_cpu() == cpu);
    CHECK(d2r_teb_current() == teb);
    CHECK(d2r_GetLastError() == record->marker);
    CHECK(d2r_load32(memory, record->stack_limit, 0) == record->marker);
    if (calls_exit) {
        uint32_t args[] = { record->exit_code };
        (void)import_call(cpu, IMPORT_EXIT, args);
        CHECK(0 && "guest resumed after ExitThread");
    }
    guest_return(cpu, record->exit_code, 4u);
}

static void guest_normal(d2r_cpu *cpu) { guest_worker(cpu, 0); }
static void guest_exit(d2r_cpu *cpu) { guest_worker(cpu, 1); }

static void run_round(unsigned round) {
    uint32_t handles[WORKERS];
    current_round = round;
    memset(observations, 0, sizeof observations);
    require(pthread_mutex_lock(&gate_mutex) == 0, "lock reset gate");
    arrivals = 0u;
    gate_open = 0;
    require(pthread_mutex_unlock(&gate_mutex) == 0, "unlock reset gate");
    for (unsigned i = 0; i < WORKERS; ++i) {
        uint32_t args[] = { 0u, 0x10000u, i & 1u ? EXIT_GUEST : RETURN_GUEST,
                            i, 0u, OUTPUT + 4u * i };
        handles[i] = import_call(&main_cpu, IMPORT_CREATE, args);
        require(handles[i] != 0u, "CreateThread");
        CHECK(d2r_current_cpu() == NULL);
    }
    struct timespec until = deadline();
    require(pthread_mutex_lock(&gate_mutex) == 0, "lock inspect gate");
    while (arrivals < WORKERS) {
        int rc = pthread_cond_timedwait(&gate_condition, &gate_mutex, &until);
        require(rc == 0, "all guest threads reached gate before deadline");
    }
    for (unsigned i = 0; i < WORKERS; ++i) {
        const observation *record = &observations[i];
        CHECK(record->cpu != cpu_identity(&main_cpu));
        CHECK(record->teb != 0u && record->teb != D2R_MAIN_TEB);
        CHECK(record->id == d2r_load32(memory, OUTPUT + 4u * i, 0));
        CHECK(d2r_mem_is_mapped(memory, record->teb, 0x1000u));
        CHECK(d2r_mem_is_mapped(memory, record->stack_limit,
                                 record->stack_base - record->stack_limit));
        CHECK(d2r_load32(memory, record->stack_limit, 0) == record->marker);
        CHECK(d2r_load32(memory, record->teb + D2R_TEB_OFF_LAST_ERROR, 0) ==
              record->marker);
        for (unsigned j = 0; j < i; ++j) {
            CHECK(record->cpu != observations[j].cpu);
            CHECK(record->teb != observations[j].teb);
            CHECK(record->id != observations[j].id);
            CHECK(record->stack_base <= observations[j].stack_limit ||
                  observations[j].stack_base <= record->stack_limit);
        }
        uint32_t args[] = { handles[i], OUTPUT + 0x40u };
        CHECK(import_call(&main_cpu, IMPORT_CODE, args) == 1u);
        CHECK(d2r_load32(memory, OUTPUT + 0x40u, 0) == D2R_STILL_ACTIVE);
    }
    gate_open = 1;
    require(pthread_cond_broadcast(&gate_condition) == 0, "release worker gate");
    require(pthread_mutex_unlock(&gate_mutex) == 0, "unlock inspect gate");
    for (unsigned i = 0; i < WORKERS; ++i) {
        uint32_t wait_args[] = { handles[i], TIMEOUT_MS };
        require(import_call(&main_cpu, IMPORT_WAIT, wait_args) ==
                    D2R_WAIT_OBJECT_0, "guest thread exited before deadline");
        uint32_t code_args[] = { handles[i], OUTPUT + 0x40u };
        CHECK(import_call(&main_cpu, IMPORT_CODE, code_args) == 1u);
        CHECK(d2r_load32(memory, OUTPUT + 0x40u, 0) == observations[i].exit_code);
        uint32_t close_args[] = { handles[i] };
        require(import_call(&main_cpu, IMPORT_CLOSE, close_args) == 1u,
                "CloseHandle joined exited native worker");
        CHECK(d2r_mem_is_free(memory, observations[i].teb, 0x1000u));
        CHECK(d2r_mem_is_free(memory, observations[i].stack_limit,
                               observations[i].stack_base -
                               observations[i].stack_limit));
        CHECK(d2r_current_cpu() == NULL);
    }
    CHECK(d2r_teb_current()->self == D2R_MAIN_TEB);
    CHECK(d2r_GetLastError() == 0x19AB56C3u);
    CHECK(register32(&main_cpu, D2R_REG_EBX) == 0x34567890u);
    CHECK(register32(&main_cpu, D2R_REG_ESP) == D2R_MAIN_ESP);
    memset(observations, 0, sizeof observations);
}

static pthread_mutex_t cancel_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cancel_condition = PTHREAD_COND_INITIALIZER;
static int cancel_entered;

static void unlock_cancel_gate(void *unused) {
    (void)unused;
    require(pthread_mutex_unlock(&cancel_mutex) == 0, "cancel unlock gate");
}

static void guest_cancel_inner(d2r_cpu *cpu) {
    CHECK(d2r_current_cpu() == cpu);
    CHECK(register32(cpu, D2R_REG_FS_OFFSET) == CANCEL_TEB);
    require(pthread_mutex_lock(&cancel_mutex) == 0, "cancel inner lock");
    pthread_cleanup_push(unlock_cancel_gate, NULL);
    cancel_entered = 1;
    require(pthread_cond_broadcast(&cancel_condition) == 0, "cancel entered");
    struct timespec until = deadline();
    int rc = 0;
    while (rc == 0)
        rc = pthread_cond_timedwait(&cancel_condition, &cancel_mutex, &until);
    CHECK(0 && "cancellation did not arrive before deadline");
    pthread_cleanup_pop(1);
    guest_return(cpu, 0u, 4u);
}

static void observe_outer_cpu(void *argument) {
    d2r_cpu *outer = argument;
    CHECK(d2r_current_cpu() == outer);
    CHECK(register32(outer, D2R_REG_EBX) == 0xAB12CD34u);
    atomic_fetch_add(&cancel_outer_observed, 1u);
}

static void guest_cancel_outer(d2r_cpu *cpu) {
    CHECK(d2r_current_cpu() == cpu);
    pthread_cleanup_push(observe_outer_cpu, cpu);
    (void)d2r_thread_entry_hook(CANCEL_INNER, 0u);
    pthread_cleanup_pop(0);
    CHECK(0 && "cancelled hook returned");
    guest_return(cpu, 0u, 0u);
}

static void observe_final_cpu(void *unused) {
    (void)unused;
    CHECK(d2r_current_cpu() == NULL);
    atomic_fetch_add(&cancel_final_observed, 1u);
    (void)d2r_teb_install(NULL);
}

static void *cancel_worker(void *unused) {
    (void)unused;
    int previous;
    require(pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &previous) == 0,
            "select deferred cancellation");
    (void)d2r_teb_install(d2r_mem_host_ptr(memory, CANCEL_TEB, sizeof(d2r_teb)));
    d2r_cpu outer;
    d2r_cpu_init(&outer, memory);
    d2r_reg_put(&outer, D2R_REG_ESP, 4, CANCEL_STACK + CANCEL_SPAN - 0x400u);
    d2r_reg_put(&outer, D2R_REG_FS_OFFSET, 4, CANCEL_TEB);
    d2r_reg_put(&outer, D2R_REG_EBX, 4, 0xAB12CD34u);
    pthread_cleanup_push(observe_final_cpu, NULL);
    (void)d2r_call_guest(&outer, CANCEL_OUTER, NULL, 0u);
    pthread_cleanup_pop(1);
    return NULL;
}

static void run_cancellation(void) {
    int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    require(d2r_mem_map(memory, CANCEL_TEB, 0x1000u, rw) == 0, "map cancel TEB");
    require(d2r_mem_map(memory, CANCEL_STACK, CANCEL_SPAN, rw) == 0,
            "map cancel stack");
    d2r_teb *teb = d2r_mem_host_ptr(memory, CANCEL_TEB, sizeof *teb);
    require(teb != NULL, "cancel TEB host pointer");
    memset(teb, 0, sizeof *teb);
    teb->self = CANCEL_TEB;
    teb->stack_limit = CANCEL_STACK;
    teb->stack_base = CANCEL_STACK + CANCEL_SPAN;
    require(pthread_mutex_lock(&cancel_mutex) == 0, "cancel reset lock");
    cancel_entered = 0;
    require(pthread_mutex_unlock(&cancel_mutex) == 0, "cancel reset unlock");
    pthread_t native;
    require(pthread_create(&native, NULL, cancel_worker, NULL) == 0,
            "create native cancellation worker");
    struct timespec until = deadline();
    require(pthread_mutex_lock(&cancel_mutex) == 0, "cancel host lock");
    while (!cancel_entered) {
        int rc = pthread_cond_timedwait(&cancel_condition, &cancel_mutex, &until);
        require(rc == 0, "cancellation worker reached explicit gate");
    }
    require(pthread_mutex_unlock(&cancel_mutex) == 0, "cancel host unlock");
    require(pthread_cancel(native) == 0, "request deferred cancellation");
    void *result = NULL;
    require(pthread_join(native, &result) == 0, "join cancellation worker");
    CHECK(result == PTHREAD_CANCELED);
    CHECK(d2r_mem_unmap(memory, CANCEL_TEB, 0x1000u) == 0);
    CHECK(d2r_mem_unmap(memory, CANCEL_STACK, CANCEL_SPAN) == 0);
    CHECK(d2r_teb_current()->self == D2R_MAIN_TEB);
    CHECK(d2r_current_cpu() == NULL);
}

int main(int argc, char **argv) {
    int cancellation = 1;
    if (argc == 2 && strcmp(argv[1], "--skip-cancellation") == 0)
        cancellation = 0;
    else
        require(argc == 1, "usage: thread_cleanup_test [--skip-cancellation]");
    d2r_cpu_set_trap(cpu_trap, NULL);
    memory = d2r_mem_reserve();
    require(memory != NULL, "reserve production arena");
    d2r_mem_set_trap(memory, memory_trap, NULL);
    static const d2r_target targets[] = {
        { RETURN_GUEST, guest_normal }, { EXIT_GUEST, guest_exit },
        { CALLBACK_GUEST, guest_callback }, { CANCEL_OUTER, guest_cancel_outer },
        { CANCEL_INNER, guest_cancel_inner }
    };
    d2r_dispatch_init(memory, targets, sizeof targets / sizeof targets[0]);
    make_image();
    d2r_pe_image *image = NULL;
    require(d2r_pe_load(memory, pe_bytes, sizeof pe_bytes, 0u, &image) == 0,
            d2r_pe_last_error());
    require(d2r_dispatch_add_image(image) == 0, "add synthetic image");
    d2r_dispatch_set_contracts(contracts, IMPORT_COUNT);
    for (unsigned i = 0; i < IMPORT_COUNT; ++i)
        require(d2r_register_shim("kernel32.dll", import_names[i], shims[i],
                                  argument_count[i], D2R_CONV_STDCALL) == 0,
                "register synthetic import forwarding shim");
    require(d2r_thread_setup_main(&main_cpu, memory) == 0, "setup main thread");
    require(d2r_mem_map(memory, OUTPUT, 0x1000u,
                         D2R_PROT_READ | D2R_PROT_WRITE) == 0, "map output");
    d2r_SetLastError(0x19AB56C3u);
    d2r_reg_put(&main_cpu, D2R_REG_EBX, 4, 0x34567890u);
    for (unsigned i = 0; i < ROUNDS; ++i)
        run_round(i);
    if (cancellation) {
        for (unsigned i = 0; i < CANCELLATIONS; ++i)
            run_cancellation();
        CHECK(atomic_load(&cancel_outer_observed) == CANCELLATIONS);
        CHECK(atomic_load(&cancel_final_observed) == CANCELLATIONS);
    }
    CHECK(atomic_load(&nested_callbacks) == ROUNDS * WORKERS);
    d2r_registry_reset();
    d2r_shim_reset();
    d2r_dispatch_set_contracts(NULL, 0u);
    d2r_dispatch_init(NULL, NULL, 0u);
    (void)d2r_teb_install(NULL);
    d2r_pe_destroy(image);
    d2r_mem_destroy(memory);
    memory = NULL;
    memset(&main_cpu, 0, sizeof main_cpu);
    CHECK(pthread_cond_destroy(&gate_condition) == 0);
    CHECK(pthread_mutex_destroy(&gate_mutex) == 0);
    CHECK(pthread_cond_destroy(&cancel_condition) == 0);
    CHECK(pthread_mutex_destroy(&cancel_mutex) == 0);
    unsigned failed = atomic_load(&failures);
    printf("thread_cleanup_test: %s (%u normal returns, %u ExitThread exits, "
           "%u nested callbacks, %u deferred cancellations)\n",
           failed ? "FAIL" : "PASS", ROUNDS * WORKERS / 2u,
           ROUNDS * WORKERS / 2u, atomic_load(&nested_callbacks),
           cancellation ? CANCELLATIONS : 0u);
    return failed ? 1 : 0;
}
