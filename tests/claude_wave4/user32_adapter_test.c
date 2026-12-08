/* tests/claude_wave4/user32_adapter_test.c — USER32 import adapters end to
 * end through the dispatcher, with synthetic data only.
 *
 * The "guest" is a tiny PE built in memory that imports USER32.dll names;
 * its "lifted functions" are hand-written in the shape pcodelift emits
 * (explicit ESP arithmetic, return-address push, CALLIND through the IAT
 * slot, `ret imm16` popping into EIP). A WinMain-like function registers a
 * class, creates a window, pumps GetMessageA/TranslateMessage/
 * DispatchMessageA until WM_QUIT; the WndProc nests SendMessageA, calls
 * SetRect/PtInRect (by-value POINT), wsprintfA (cdecl variadic),
 * GetSystemMetrics/SetCursorPos/GetCursorPos, DestroyWindow and
 * PostQuitMessage. A second phase runs a TIMERPROC via SetTimer +
 * DispatchMessageA(WM_TIMER).
 *
 * Built standalone (not by root's runtime test discovery):
 *   python3 -c 'import sys; sys.path.insert(0,"tools/recomp"); \
 *     import build_game; print(build_game.emit_contracts(), end="")' \
 *     > build/claude-wave4/user32_adapters/contracts.c
 *   cc -std=c11 -O0 -g -Wall -Wextra -Iruntime/include \
 *     -o build/claude-wave4/user32_adapters/user32_adapter_test \
 *     tests/claude_wave4/user32_adapter_test.c runtime/src/user32_adapters.c \
 *     runtime/src/user32shim.c runtime/src/dispatch.c runtime/src/cpu.c \
 *     runtime/src/pe_image.c runtime/src/address_space.c \
 *     build/claude-wave4/user32_adapters/contracts.c -lpthread
 * contracts.c is generated from the tracked ABI catalogue
 * metadata/win32-import-contracts.json (no game bytes).
 */
#define D2R_NO_WIN32_ALIASES
#include "d2r/user32_adapters.h"

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/user32shim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern const d2r_import_contract g_d2r_import_contracts[];
extern const uint32_t g_d2r_import_contract_count;

/* ---- fakes for winshim's TEB accessors (dispatch.c needs them) --------- */
static _Thread_local d2r_teb *fake_teb;
d2r_teb *d2r_teb_current(void) { return fake_teb; }
d2r_teb *d2r_teb_install(d2r_teb *teb) {
    d2r_teb *prev = fake_teb;
    fake_teb = teb;
    return prev;
}

static int failures, checks;
#define CHECK(cond)                                                          \
    do {                                                                     \
        checks++;                                                            \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static int  ntraps;
static char first_trap[640];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    if (ntraps++ == 0) snprintf(first_trap, sizeof first_trap, "%s", what);
}

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000 (one USER32 import dir) - */
#define BASE   0x00400000u
#define RDATA  0x2000u
#define IAT    (BASE + RDATA + 0x200u)

enum {
    U_RegisterClassA, U_CreateWindowExA, U_ShowWindow, U_GetMessageA,
    U_TranslateMessage, U_DispatchMessageA, U_SendMessageA,
    U_PostQuitMessage, U_DefWindowProcA, U_DestroyWindow, U_PtInRect,
    U_wsprintfA, U_GetSystemMetrics, U_SetCursorPos, U_GetCursorPos,
    U_SetRect, U_PeekMessageA, U_SetTimer, U_KillTimer, U_IsWindow,
    U_COUNT
};
static const char *const k_imports[U_COUNT] = {
    "RegisterClassA", "CreateWindowExA", "ShowWindow", "GetMessageA",
    "TranslateMessage", "DispatchMessageA", "SendMessageA",
    "PostQuitMessage", "DefWindowProcA", "DestroyWindow", "PtInRect",
    "wsprintfA", "GetSystemMetrics", "SetCursorPos", "GetCursorPos",
    "SetRect", "PeekMessageA", "SetTimer", "KillTimer", "IsWindow",
};

static uint8_t pe[0x1600];
static void p16(uint32_t o, uint32_t v) { pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }

static uint32_t build_pe(void) {
    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x28);           /* import dir */
    static const struct { const char *n; uint32_t va, vsz, raw, rsz, chars; } s[2] = {
        {".text", 0x1000, 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, 0x1000, 0x600, 0x1000, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, s[i].vsz); p32(o + 12, s[i].va); p32(o + 16, s[i].rsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;                       /* file offset of .rdata */
    p32(r + 0, RDATA + 0x040);                /* OriginalFirstThunk     */
    p32(r + 12, RDATA + 0x3F0);               /* Name                   */
    p32(r + 16, RDATA + 0x200);               /* FirstThunk (IAT)       */
    memcpy(pe + r + 0x3F0, "USER32.dll", 11);
    uint32_t hn = 0x400;                      /* hint/name entries      */
    for (uint32_t i = 0; i < U_COUNT; i++) {
        p32(r + 0x040 + 4 * i, RDATA + hn);
        p32(r + 0x200 + 4 * i, RDATA + hn);
        size_t n = strlen(k_imports[i]) + 1;
        memcpy(pe + r + hn + 2, k_imports[i], n);
        hn += (uint32_t)((2 + n + 1) & ~(size_t)1);
    }
    return sizeof pe;
}

/* ---- guest data page ----------------------------------------------------- */
#define DATA     0x00600000u
#define D_WC     (DATA + 0x000u)   /* WNDCLASSA (40 B)        */
#define D_CLS    (DATA + 0x040u)
#define D_TITLE  (DATA + 0x060u)
#define D_MSG    (DATA + 0x080u)   /* MSG (28 B)              */
#define D_RECT   (DATA + 0x0A0u)
#define D_PT     (DATA + 0x0B0u)
#define D_BUF    (DATA + 0x100u)
#define D_FMT    (DATA + 0x180u)
#define D_OK     (DATA + 0x1A0u)
#define D_TMSG   (DATA + 0x1C0u)   /* MSG for the timer pump  */

#define WM_USER_NESTED (0x0400u + 1u)
#define WM_USER_WORK   (0x0400u + 2u)
#define CREATE_PARAM   0x00001234u
#define QUIT_CODE      42u

/* ---- pcodelift-shaped helpers ------------------------------------------- */
static d2r_cpu *g_cpu;    /* the main context; for "current cpu" checks */
static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static uint32_t eax_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store(c->mem, esp, 4, v, 0);
}
static uint32_t pop(d2r_cpu *c) {
    uint32_t esp = esp_of(c);
    uint32_t v = (uint32_t)d2r_load(c->mem, esp, 4, 0);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u);
    return v;
}
/* call dword ptr [IAT+4*idx] */
static void call_iat(d2r_cpu *c, int idx, uint32_t pc) {
    uint32_t slot = IAT + 4u * (uint32_t)idx;
    push(c, pc + 6u);
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, slot, 4, pc), pc);
    if ((uint32_t)d2r_reg_get(c, D2R_REG_EIP, 4) != pc + 6u) {
        fprintf(stderr, "import %s returned to EIP 0x%08x\n", k_imports[idx],
                (unsigned)d2r_reg_get(c, D2R_REG_EIP, 4));
        failures++;
    }
}
/* Stack-balance-checked import call: `pushed` dwords already pushed by
 * the caller, `callee_pops` for stdcall (cdecl caller cleans after). */
static int imbalances;
static uint32_t call_import(d2r_cpu *c, int idx, uint32_t pushed, int stdcall,
                            uint32_t pc) {
    uint32_t before = esp_of(c) + 4u * pushed;
    call_iat(c, idx, pc);
    uint32_t want = stdcall ? before : before - 4u * pushed;
    if (esp_of(c) != want) {
        fprintf(stderr, "stack imbalance after %s: esp 0x%08x want 0x%08x\n",
                k_imports[idx], esp_of(c), want);
        imbalances++;
    }
    if (!stdcall) d2r_reg_put(c, D2R_REG_ESP, 4, esp_of(c) + 4u * pushed);
    return eax_of(c);
}
static void ret_n(d2r_cpu *c, uint32_t n) {                 /* ret imm16 */
    uint32_t esp = esp_of(c);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load(c->mem, esp, 4, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + n);
}
static void prolog(d2r_cpu *c) {                    /* push ebp; mov ebp,esp */
    push(c, (uint32_t)d2r_reg_get(c, D2R_REG_EBP, 4));
    d2r_reg_put(c, D2R_REG_EBP, 4, esp_of(c));
}
static void epilog(d2r_cpu *c) {                    /* mov esp,ebp; pop ebp  */
    d2r_reg_put(c, D2R_REG_ESP, 4, d2r_reg_get(c, D2R_REG_EBP, 4));
    d2r_reg_put(c, D2R_REG_EBP, 4, pop(c));
}
static uint32_t arg(d2r_cpu *c, uint32_t i) {               /* [ebp+8+4i] */
    return (uint32_t)d2r_load(c->mem,
        (uint32_t)d2r_reg_get(c, D2R_REG_EBP, 4) + 8u + 4u * i, 4, 0);
}
static void set_eax(d2r_cpu *c, uint32_t v) { d2r_reg_put(c, D2R_REG_EAX, 4, v); }

/* ---- WndProc log ----------------------------------------------------------- */
#define LOG_MAX 64
static struct { uint32_t msg, wparam, lparam, depth, esp; } g_log[LOG_MAX];
static int g_nlog, g_depth, g_wrong_cpu, g_frame_clobbered;
static uint32_t g_hwnd_seen, g_nested_result, g_pt_in, g_pt_out,
                g_wsp_len, g_metric, g_cur_ok;
static char g_wsp_buf[64];

/* 0x401100: LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM)  ret 16 */
static void f_00401100(d2r_cpu *c) {
    prolog(c);
    if (d2r_current_cpu() != c || c != g_cpu) g_wrong_cpu++;
    uint32_t hwnd = arg(c, 0), msg = arg(c, 1), wp = arg(c, 2), lp = arg(c, 3);
    g_depth++;
    if (g_nlog < LOG_MAX) {
        g_log[g_nlog].msg = msg; g_log[g_nlog].wparam = wp;
        g_log[g_nlog].lparam = lp; g_log[g_nlog].depth = (uint32_t)g_depth;
        g_log[g_nlog].esp = esp_of(c);
        g_nlog++;
    }
    uint32_t r = 0;
    switch (msg) {
    case D2R_WM_CREATE:
        g_hwnd_seen = hwnd;
        /* nested: SendMessageA(hwnd, WM_USER_NESTED, 7, 9) */
        push(c, 9); push(c, 7); push(c, WM_USER_NESTED); push(c, hwnd);
        g_nested_result = call_import(c, U_SendMessageA, 4, 1, 0x401110);
        /* our own frame must survive the nested callback */
        if (arg(c, 0) != hwnd || arg(c, 1) != msg || arg(c, 3) != lp)
            g_frame_clobbered++;
        r = 0;
        break;
    case WM_USER_NESTED:
        r = wp + lp;
        break;
    case WM_USER_WORK:
        /* SetRect(&rc, 10, 20, 110, 220) */
        push(c, 220); push(c, 110); push(c, 20); push(c, 10); push(c, D_RECT);
        call_import(c, U_SetRect, 5, 1, 0x401120);
        /* PtInRect(&rc, POINT{50, 60}) — POINT by value: y pushed first */
        push(c, 60); push(c, 50); push(c, D_RECT);
        g_pt_in = call_import(c, U_PtInRect, 3, 1, 0x401130);
        push(c, 60); push(c, 5); push(c, D_RECT);
        g_pt_out = call_import(c, U_PtInRect, 3, 1, 0x401140);
        /* wsprintfA(buf, "%d:%s:%x", 42, "ok", 0xBEEF); add esp, 20 */
        push(c, 0xBEEF); push(c, D_OK); push(c, 42); push(c, D_FMT); push(c, D_BUF);
        g_wsp_len = call_import(c, U_wsprintfA, 5, 0, 0x401150);
        d2r_loadbuf(c->mem, D_BUF, g_wsp_buf, sizeof g_wsp_buf - 1, 0);
        /* GetSystemMetrics(SM_CXSCREEN) */
        push(c, D2R_SM_CXSCREEN);
        g_metric = call_import(c, U_GetSystemMetrics, 1, 1, 0x401160);
        /* SetCursorPos(123, 45); GetCursorPos(&pt) */
        push(c, 45); push(c, 123);
        call_import(c, U_SetCursorPos, 2, 1, 0x401170);
        push(c, D_PT);
        if (call_import(c, U_GetCursorPos, 1, 1, 0x401180) &&
            d2r_load(c->mem, D_PT, 4, 0) == 123 &&
            d2r_load(c->mem, D_PT + 4, 4, 0) == 45)
            g_cur_ok = 1;
        r = 0x600Du;
        break;
    case D2R_WM_CLOSE:
        push(c, hwnd);
        call_import(c, U_DestroyWindow, 1, 1, 0x401190);
        break;
    case D2R_WM_DESTROY:
        push(c, QUIT_CODE);
        call_import(c, U_PostQuitMessage, 1, 1, 0x4011A0);
        break;
    default:
        push(c, lp); push(c, wp); push(c, msg); push(c, hwnd);
        r = call_import(c, U_DefWindowProcA, 4, 1, 0x4011B0);
        break;
    }
    g_depth--;
    set_eax(c, r);
    epilog(c);
    ret_n(c, 16);
}

/* 0x401000: int WinMain-like pump, cdecl, no args. Returns msg.wParam. */
static uint32_t g_ebp_marker_lost, g_dispatch_ret_work, g_hwnd_main;
static void f_00401000(d2r_cpu *c) {
    prolog(c);
    uint32_t ebp_mark = (uint32_t)d2r_reg_get(c, D2R_REG_EBP, 4);
    /* RegisterClassA(&wc) */
    push(c, D_WC);
    call_import(c, U_RegisterClassA, 1, 1, 0x401010);
    /* CreateWindowExA(0, cls, title, WS_POPUP|WS_VISIBLE, 0, 0, 640, 480,
     *                 0, 0, hInstance, CREATE_PARAM)  — 12 dwords */
    push(c, CREATE_PARAM); push(c, BASE); push(c, 0); push(c, 0);
    push(c, 480); push(c, 640); push(c, 0); push(c, 0);
    push(c, D2R_WS_POPUP | D2R_WS_VISIBLE); push(c, D_TITLE); push(c, D_CLS);
    push(c, 0);
    uint32_t hwnd = call_import(c, U_CreateWindowExA, 12, 1, 0x401020);
    g_hwnd_main = hwnd;
    /* ShowWindow(hwnd, SW_SHOW) */
    push(c, D2R_SW_SHOW); push(c, hwnd);
    call_import(c, U_ShowWindow, 2, 1, 0x401030);
    for (int guard = 0; guard < 1000; guard++) {
        push(c, 0); push(c, 0); push(c, 0); push(c, D_MSG);
        if (call_import(c, U_GetMessageA, 4, 1, 0x401040) == 0) break;
        push(c, D_MSG);
        call_import(c, U_TranslateMessage, 1, 1, 0x401050);
        push(c, D_MSG);
        uint32_t r = call_import(c, U_DispatchMessageA, 1, 1, 0x401060);
        if (d2r_load(c->mem, D_MSG + 4, 4, 0) == WM_USER_WORK)
            g_dispatch_ret_work = r;
        if ((uint32_t)d2r_reg_get(c, D2R_REG_EBP, 4) != ebp_mark)
            g_ebp_marker_lost++;
    }
    set_eax(c, (uint32_t)d2r_load(c->mem, D_MSG + 8, 4, 0));
    epilog(c);
    ret_n(c, 0);
}

/* 0x401400: VOID CALLBACK TimerProc(HWND, UINT, UINT_PTR, DWORD)  ret 16 */
static uint32_t g_timer_calls, g_timer_msg, g_timer_id, g_timer_hwnd;
static void f_00401400(d2r_cpu *c) {
    prolog(c);
    if (d2r_current_cpu() != c) g_wrong_cpu++;
    g_timer_hwnd = arg(c, 0);
    g_timer_msg = arg(c, 1);
    g_timer_id = arg(c, 2);
    g_timer_calls++;
    epilog(c);
    ret_n(c, 16);
}

/* 0x401300: id = SetTimer(0, 0, 10, TimerProc); pump PeekMessageA until a
 * WM_TIMER is dispatched; KillTimer(0, id). Returns IsWindow-free count. */
static void f_00401300(d2r_cpu *c) {
    prolog(c);
    push(c, 0x00401400u); push(c, 10); push(c, 0); push(c, 0);
    uint32_t id = call_import(c, U_SetTimer, 4, 1, 0x401310);
    for (long spin = 0; spin < 50000000L && g_timer_calls == 0; spin++) {
        push(c, D2R_PM_REMOVE); push(c, 0); push(c, 0); push(c, 0); push(c, D_TMSG);
        if (call_import(c, U_PeekMessageA, 5, 1, 0x401320)) {
            push(c, D_TMSG);
            call_import(c, U_DispatchMessageA, 1, 1, 0x401330);
        }
    }
    push(c, id); push(c, 0);
    uint32_t killed = call_import(c, U_KillTimer, 2, 1, 0x401340);
    set_eax(c, id && killed ? id : 0);
    epilog(c);
    ret_n(c, 0);
}

/* 0x401500: SetTimer under the contract catalogue (no contract => trap). */
static void f_00401500(d2r_cpu *c) {
    push(c, 0); push(c, 10); push(c, 0); push(c, 0);
    push(c, 0x401500u + 6u);       /* call [IAT SetTimer]; expected to trap */
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, IAT + 4u * U_SetTimer, 4, 0),
                 0x401500u);
}

static const d2r_target targets[] = {
    {0x00401000u, f_00401000}, {0x00401100u, f_00401100},
    {0x00401300u, f_00401300}, {0x00401400u, f_00401400},
    {0x00401500u, f_00401500},
};

/* ---- scripted platform backend ---------------------------------------- */
static const d2r_user32_msg k_script[] = {
    {0, WM_USER_WORK, 0, 0, 0, 0, 0},
    {0, D2R_WM_CLOSE, 0, 0, 0, 0, 0},
};
static unsigned g_script_pos;
static int script_peek(void *user, d2r_user32_msg *out, int remove) {
    (void)user;
    if (g_script_pos >= sizeof k_script / sizeof k_script[0]) return 0;
    *out = k_script[g_script_pos];
    if (remove) g_script_pos++;
    return 1;
}

/* ---- table vs catalogue -------------------------------------------------- */
static const d2r_import_contract *find_contract(const char *dll, const char *name) {
    for (uint32_t i = 0; i < g_d2r_import_contract_count; i++) {
        const d2r_import_contract *k = &g_d2r_import_contracts[i];
        if (k->name && !strcasecmp(k->dll, dll) && !strcmp(k->name, name))
            return k;
    }
    return NULL;
}

static void check_tables(void) {
    uint32_t n, nx, user32_contracts = 0;
    const d2r_user32_adapter *t = d2r_user32_adapter_table(&n);
    const d2r_user32_adapter *x = d2r_user32_adapter_extra_table(&nx);
    for (uint32_t i = 0; i < n; i++) {
        const d2r_import_contract *k = find_contract("user32.dll", t[i].name);
        CHECK(k != NULL);
        if (!k) { fprintf(stderr, "  no contract: %s\n", t[i].name); continue; }
        if (k->conv == D2R_CONTRACT_CDECL) {
            CHECK(t[i].conv == D2R_CONV_CDECL);
            CHECK(k->stack_bytes == -1);
        } else {
            CHECK(k->conv == D2R_CONTRACT_STDCALL);
            CHECK(t[i].conv == D2R_CONV_STDCALL);
            CHECK(k->stack_bytes == 4 * (int)t[i].nargs);
        }
        for (uint32_t j = 0; j < i; j++) CHECK(strcmp(t[i].name, t[j].name) != 0);
    }
    for (uint32_t i = 0; i < g_d2r_import_contract_count; i++) {
        const d2r_import_contract *k = &g_d2r_import_contracts[i];
        if (strcasecmp(k->dll, "user32.dll") || !k->name) continue;
        user32_contracts++;
        int found = 0;
        for (uint32_t j = 0; j < n; j++) found |= !strcmp(t[j].name, k->name);
        if (!found) fprintf(stderr, "  contract without adapter: %s\n", k->name);
        CHECK(found);
    }
    CHECK(user32_contracts == n);
    for (uint32_t i = 0; i < nx; i++) {
        CHECK(find_contract("user32.dll", x[i].name) == NULL);
        CHECK(x[i].conv == D2R_CONV_STDCALL);
    }
    /* spot checks of the two irregular shapes */
    for (uint32_t i = 0; i < n; i++) {
        if (!strcmp(t[i].name, "PtInRect")) CHECK(t[i].nargs == 3);
        if (!strcmp(t[i].name, "wsprintfA"))
            CHECK(t[i].nargs == 2 && t[i].conv == D2R_CONV_CDECL);
    }
    printf("tables: %u catalogued adapters == %u USER32 contracts; %u extras "
           "uncatalogued\n", n, user32_contracts, nx);
}

int main(void) {
    d2r_cpu_set_trap(count_trap, NULL);
    check_tables();

    d2r_pe_reset_thunk_region();
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_pe_image *img = NULL;
    uint32_t len = build_pe();
    int lrc = d2r_pe_load(mem, pe, len, 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == U_COUNT);

    CHECK(d2r_mem_map(mem, DATA, 0x1000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_store32(mem, D_WC + 4, 0x00401100u, 0);     /* lpfnWndProc   */
    d2r_store32(mem, D_WC + 16, BASE, 0);           /* hInstance     */
    d2r_store32(mem, D_WC + 36, D_CLS, 0);          /* lpszClassName */
    d2r_storebuf(mem, D_CLS, "D2RSynthWnd", 12, 0);
    d2r_storebuf(mem, D_TITLE, "synthetic", 10, 0);
    d2r_storebuf(mem, D_FMT, "%d:%s:%x", 9, 0);
    d2r_storebuf(mem, D_OK, "ok", 3, 0);

    /* frozen process setup: dispatcher, image, contracts, adapters */
    d2r_shim_reset();
    d2r_user32_reset();
    d2r_user32_set_memory(mem);
    d2r_user32_set_mode(800, 600);
    d2r_user32_backend be;
    memset(&be, 0, sizeof be);
    be.peek_message = script_peek;
    d2r_user32_set_backend(&be);
    d2r_dispatch_init(mem, targets, sizeof targets / sizeof targets[0]);
    CHECK(d2r_dispatch_add_image(img) == 0);
    d2r_dispatch_set_contracts(g_d2r_import_contracts, g_d2r_import_contract_count);
    uint32_t ncat;
    d2r_user32_adapter_table(&ncat);
    CHECK(d2r_register_user32() == (int)ncat);

    d2r_cpu c;
    g_cpu = &c;
    CHECK(d2r_thread_setup_main(&c, mem) == 0);
    d2r_reg_put(&c, D2R_REG_EBX, 4, 0xB0B0B0B0u);
    d2r_reg_put(&c, D2R_REG_ESI, 4, 0x51515151u);
    d2r_reg_put(&c, D2R_REG_EDI, 4, 0xD1D1D1D1u);
    d2r_reg_put(&c, D2R_REG_EBP, 4, 0xEBEBEBEBu);

    /* 1. hook outside guest context: refused + trapped, no crash */
    ntraps = 0;
    d2r_user32_adapter_reset_stats();
    CHECK(d2r_call_guest_wndproc(0x00401100u, 1, WM_USER_NESTED, 0, 0) == 0);
    CHECK(ntraps == 1 && strstr(first_trap, "outside guest context"));
    CHECK(d2r_user32_adapter_get_stats().refused == 1);
    CHECK(g_nlog == 0);

    /* 2. full window lifecycle through lifted code */
    ntraps = 0;
    d2r_user32_adapter_reset_stats();
    d2r_dispatch_stats s0 = d2r_dispatch_get_stats();
    uint32_t rc = d2r_call_guest(&c, 0x00401000u, NULL, 0);
    d2r_dispatch_stats s1 = d2r_dispatch_get_stats();
    d2r_user32_adapter_stats as = d2r_user32_adapter_get_stats();
    if (ntraps) fprintf(stderr, "unexpected trap: %s\n", first_trap);
    CHECK(ntraps == 0);
    CHECK(rc == QUIT_CODE);
    CHECK(imbalances == 0);
    CHECK(g_wrong_cpu == 0);
    CHECK(g_frame_clobbered == 0);
    CHECK(g_ebp_marker_lost == 0);
    CHECK(g_hwnd_main != 0 && g_hwnd_seen == g_hwnd_main);
    CHECK(g_nested_result == 16u);
    CHECK(g_pt_in == 1u && g_pt_out == 0u);
    CHECK(g_wsp_len == 10u && strcmp(g_wsp_buf, "42:ok:beef") == 0);
    CHECK(g_metric == 800u);
    CHECK(g_cur_ok == 1u);
    CHECK(g_dispatch_ret_work == 0x600Du);
    CHECK(d2r_reg_get(&c, D2R_REG_ESP, 4) == D2R_MAIN_ESP);
    CHECK(d2r_reg_get(&c, D2R_REG_EBX, 4) == 0xB0B0B0B0u);
    CHECK(d2r_reg_get(&c, D2R_REG_ESI, 4) == 0x51515151u);
    CHECK(d2r_reg_get(&c, D2R_REG_EDI, 4) == 0xD1D1D1D1u);
    CHECK(d2r_reg_get(&c, D2R_REG_EBP, 4) == 0xEBEBEBEBu);
    CHECK(d2r_current_cpu() == NULL);
    CHECK(s1.unresolved == s0.unresolved);
    CHECK(s1.shim_calls > s0.shim_calls);
    CHECK(as.refused == 0 && as.callbacks == (uint64_t)g_nlog);
    CHECK(as.max_depth >= 2);
    CHECK(d2r_IsWindow(g_hwnd_main) == 0);           /* destroyed */

    /* message order: CREATE(lp) > NESTED(depth 2, lower ESP) > ... > WORK >
     * CLOSE > DESTROY(depth 2) > NCDESTROY(depth 2) */
    {
        static const uint32_t want[] = {D2R_WM_CREATE, WM_USER_NESTED,
            WM_USER_WORK, D2R_WM_CLOSE, D2R_WM_DESTROY, D2R_WM_NCDESTROY};
        int at[6], w = 0;
        for (int i = 0; i < g_nlog && w < 6; i++)
            if (g_log[i].msg == want[w]) at[w++] = i;
        CHECK(w == 6);
        if (w == 6) {
            CHECK(g_log[at[0]].lparam == CREATE_PARAM && g_log[at[0]].depth == 1);
            CHECK(g_log[at[1]].depth == 2 && g_log[at[1]].wparam == 7 &&
                  g_log[at[1]].lparam == 9);
            CHECK(g_log[at[1]].esp < g_log[at[0]].esp - 16u);
            CHECK(g_log[at[2]].depth == 1 && g_log[at[3]].depth == 1);
            CHECK(g_log[at[4]].depth == 2 && g_log[at[5]].depth == 2);
            CHECK(at[1] == at[0] + 1);
        }
        printf("lifecycle: %d WndProc calls:", g_nlog);
        for (int i = 0; i < g_nlog; i++)
            printf(" %04x/d%u", g_log[i].msg, g_log[i].depth);
        printf("\n");
    }

    /* 3. uncatalogued SetTimer under the catalogue traps (no silent ABI) */
    CHECK(d2r_register_user32_extras() > 0);
    ntraps = 0;
    d2r_call_guest(&c, 0x00401500u, NULL, 0);
    CHECK(ntraps >= 1 && strstr(first_trap, "USER32.dll!SetTimer") &&
          strstr(first_trap, "no ABI contract"));
    CHECK(d2r_reg_get(&c, D2R_REG_ESP, 4) == D2R_MAIN_ESP);

    /* 4. TIMERPROC through DispatchMessageA(WM_TIMER), unit-test mode (no
     *    catalogue: registration alone decides the uncatalogued shape) */
    d2r_dispatch_set_contracts(NULL, 0);
    ntraps = 0;
    imbalances = 0;
    uint32_t tid = d2r_call_guest(&c, 0x00401300u, NULL, 0);
    if (ntraps) fprintf(stderr, "unexpected trap: %s\n", first_trap);
    CHECK(ntraps == 0);
    CHECK(tid != 0);
    CHECK(g_timer_calls == 1);
    CHECK(g_timer_msg == D2R_WM_TIMER && g_timer_id == tid && g_timer_hwnd == 0);
    CHECK(imbalances == 0 && g_wrong_cpu == 0);
    CHECK(d2r_reg_get(&c, D2R_REG_ESP, 4) == D2R_MAIN_ESP);
    printf("timer: TIMERPROC id %u called %u time(s)\n", tid, g_timer_calls);

    /* The variadic stack start must not wrap before the formatter sees it. */
    uint32_t rows;
    const d2r_user32_adapter *table = d2r_user32_adapter_table(&rows);
    for (uint32_t i = 0; i < rows; i++) {
        if (strcmp(table[i].name, "wsprintfA") != 0) continue;
        const uint32_t args[2] = {D_TITLE, D_FMT};
        d2r_reg_put(&c, D2R_REG_ESP, 4, UINT32_MAX - 7u);
        ntraps = 0;
        CHECK(table[i].fn(&c, args) == 0);
        CHECK(ntraps == 1 && strstr(first_trap, "guest address boundary"));
        CHECK(d2r_load8(mem, D_TITLE, 0) == 's');
        d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    }

    d2r_user32_reset();
    d2r_user32_set_memory(NULL);
    d2r_user32_set_backend(NULL);
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    d2r_pe_destroy(img);
    c.mem = NULL;
    g_cpu = NULL;
    CHECK(d2r_mem_destroy(mem) == 0);

    if (failures) {
        printf("user32_adapter_test: %d/%d checks FAILED\n", failures, checks);
        return 1;
    }
    printf("user32_adapter_test: all %d checks passed\n", checks);
    return 0;
}
