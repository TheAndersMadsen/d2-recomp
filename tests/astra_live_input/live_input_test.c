/* Exercise the real probe parser/pump with authored commands and POSIX pipes.
 * No PE, lifted archive, game assets or guest execution. Each case forks from
 * untouched globals; only clock/present/frame-memory dependencies are stubbed. */
#define D2R_NO_WIN32_ALIASES 1
#define main unused_boot_probe_main
#include "../../platform/host/boot_probe.c"
#undef main
#include <sys/wait.h>

static uint32_t fake_ticks;
static d2r_gdi_present_info fake_present;
uint32_t d2r_GetTickCount(void) { return fake_ticks; }
const d2r_gdi_present_info *d2r_gdi_last_present(void) { return &fake_present; }
void d2r_d2gfx_get_info(d2r_d2gfx_info *out) { memset(out, 0, sizeof *out); }
int d2r_mem_is_mapped(const d2r_memory *m, uint32_t a, uint32_t n)
{ (void)m; (void)a; (void)n; abort(); }
uint8_t d2r_load8(d2r_memory *m, uint32_t a, uint32_t pc)
{ (void)m; (void)a; (void)pc; abort(); }
/* ASan retains the unrelated trampoline table through global metadata.
 * These fail-fast stubs satisfy its references; pump tests never call them. */
uint32_t d2r_load32(d2r_memory *m, uint32_t a, uint32_t pc)
{ (void)m; (void)a; (void)pc; abort(); }
void *d2r_mem_host_ptr(d2r_memory *m, uint32_t a, uint32_t n)
{ (void)m; (void)a; (void)n; abort(); }
uint32_t d2r_GetLastError(void) { abort(); }
void d2r_SetLastError(uint32_t error) { (void)error; abort(); }

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __func__, __LINE__, #c); \
    exit(1); } } while (0)

static int attach_pipe(void)
{
    int fds[2];
    CHECK(pipe(fds) == 0);
    CHECK(input_stream_open(fds[0]) == 0);
    CHECK(fcntl(fds[0], F_GETFL) & O_NONBLOCK);
    return fds[1];
}

static void send_bytes(int fd, const char *text)
{
    size_t n = strlen(text);
    CHECK(write(fd, text, n) == (ssize_t)n);
}

static int peek(d2r_user32_msg *m, int remove)
{
    return input_peek(NULL, m, remove);
}

static void test_eagain_and_fragments(void)
{
    int writer = attach_pipe();
    d2r_user32_msg m;
    for (unsigned i = 0; i < 10000; ++i) CHECK(peek(&m, 1) == 0);
    CHECK(g_in_count == 0);
    send_bytes(writer, "move 12");
    CHECK(peek(&m, 1) == 0);
    CHECK(g_in_count == 0);
    send_bytes(writer, " 34\n");
    CHECK(peek(&m, 1) == 1);
    CHECK(m.message == D2R_WM_MOUSEMOVE && m.pt_x == 12 && m.pt_y == 34);
    CHECK(g_in_count == 1 && g_in_pos == 1);
    CHECK(peek(&m, 1) == 0);
    close(writer);
    CHECK(peek(&m, 1) == 0);
    CHECK(g_input_fd < 0);
}

static void test_order_and_noremove(void)
{
    int writer = attach_pipe();
    d2r_user32_msg a, b;
    send_bytes(writer, "move 7 9\nldown 7 9\nlup 7 9\n");
    close(writer); /* EOF must not discard complete queued commands. */
    CHECK(peek(&a, 0) == 1);
    CHECK(peek(&b, 0) == 1);
    CHECK(a.message == D2R_WM_MOUSEMOVE && b.message == a.message);
    CHECK(a.lparam == ((9u << 16) | 7u) && b.lparam == a.lparam);
    CHECK(g_in_pos == 0 && !g_in_have_pos);
    CHECK(peek(&b, 1) == 1 && b.message == a.message);
    CHECK(g_in_pos == 1 && g_in_have_pos && g_in_x == 7 && g_in_y == 9);
    CHECK(peek(&b, 1) == 1 && b.message == D2R_WM_LBUTTONDOWN);
    CHECK(b.wparam == D2R_MK_LBUTTON);
    CHECK(peek(&b, 1) == 1 && b.message == D2R_WM_LBUTTONUP);
    CHECK(b.wparam == 0 && g_in_pos == 3);
    CHECK(peek(&b, 1) == 0 && g_input_fd < 0);
}

static void test_descriptor_validation(void)
{
    int fds[2];
    CHECK(input_stream_open(-1) != 0 && g_input_fd < 0);
    CHECK(pipe(fds) == 0);
    CHECK(input_stream_open(fds[1]) != 0 && g_input_fd < 0);
    close(fds[0]); close(fds[1]);
    FILE *file = tmpfile();
    CHECK(file != NULL);
    CHECK(input_stream_open(fileno(file)) != 0 && g_input_fd < 0);
    fclose(file);
}

static void test_eof_partial_rejected(void)
{
    int writer = attach_pipe();
    d2r_user32_msg m;
    send_bytes(writer, "move 1 2");
    close(writer);
    CHECK(peek(&m, 1) == 0);
    CHECK(g_in_count == 0 && g_in_pos == 0 && g_input_fd < 0);
}

static void test_malformed_stops_tail(void)
{
    int writer = attach_pipe();
    d2r_user32_msg m;
    send_bytes(writer, "move 1 2\nclick 3junk 4\nmove 5 6\n");
    CHECK(peek(&m, 1) == 1 && m.message == D2R_WM_MOUSEMOVE && m.pt_x == 1);
    CHECK(peek(&m, 1) == 0);
    CHECK(g_in_count == 1 && g_in_pos == 1 && g_input_fd < 0);
    close(writer);
}

static void test_lifetime_bound_and_rollback(void)
{
    int writer = attach_pipe();
    d2r_user32_msg m;
    /* Drain each command: the limit is lifetime work, not pending depth. */
    for (unsigned i = 0; i < 4094; ++i) {
        send_bytes(writer, "move 1 2\n");
        CHECK(peek(&m, 1) == 1);
    }
    CHECK(g_in_count == 4094 && g_in_pos == 4094);
    /* click expands to six steps: partial expansion must be rolled back. */
    send_bytes(writer, "click 3 4\n");
    CHECK(peek(&m, 1) == 0);
    CHECK(g_in_count == 4094 && g_in_pos == 4094 && g_input_fd < 0);
    close(writer);
}

static void test_exact_capacity(void)
{
    int writer = attach_pipe();
    d2r_user32_msg m;
    for (unsigned i = 0; i < 4096; ++i) {
        send_bytes(writer, "move 1 2\n");
        CHECK(peek(&m, 1) == 1);
    }
    CHECK(g_in_count == 4096 && g_in_pos == 4096);
    send_bytes(writer, "move 3 4\n");
    CHECK(peek(&m, 1) == 0);
    CHECK(g_in_count == 4096 && g_input_fd < 0);
    close(writer);
}

static void test_script_then_live_tail(void)
{
    char name[] = "/tmp/d2r-live-input-XXXXXX";
    int script = mkstemp(name);
    CHECK(script >= 0);
    send_bytes(script, "wait presents 2\nmove 10 20\n");
    CHECK(close(script) == 0);
    int rc = input_load(name);
    CHECK(unlink(name) == 0);
    CHECK(rc == 0);
    int writer = attach_pipe();
    d2r_user32_msg m;
    send_bytes(writer, "move 30 40\n");
    CHECK(peek(&m, 1) == 0);
    CHECK(g_in_count == 2); /* live queue is not read ahead of script */
    fake_present.present_count = 2;
    CHECK(peek(&m, 1) == 1 && m.pt_x == 10 && m.pt_y == 20);
    CHECK(peek(&m, 1) == 1 && m.pt_x == 30 && m.pt_y == 40);
    close(writer);
    CHECK(peek(&m, 1) == 0 && g_input_fd < 0);
    CHECK(g_in_count == 3 && g_in_pos == 3);
}

static void test_long_line_rejected(void)
{
    int writer = attach_pipe();
    d2r_user32_msg m;
    char line[300];
    memset(line, 'a', sizeof line);
    memcpy(line, "log ", 4);
    line[sizeof line - 2] = '\n'; line[sizeof line - 1] = 0;
    send_bytes(writer, line);
    CHECK(peek(&m, 1) == 0);
    CHECK(g_in_count == 0 && g_input_fd < 0);
    close(writer);
}

static void test_poll_budget(void)
{
    int writer = attach_pipe();
    d2r_user32_msg m;
    char blank[300];
    memset(blank, '\n', sizeof blank);
    CHECK(write(writer, blank, sizeof blank) == (ssize_t)sizeof blank);
    send_bytes(writer, "move 1 2\n");
    CHECK(peek(&m, 1) == 0 && g_in_count == 0);
    CHECK(g_input_line_number == 256); /* one poll cannot drain a flood */
    CHECK(peek(&m, 1) == 1 && m.pt_x == 1 && m.pt_y == 2);
    CHECK(g_input_line_number == 301);
    close(writer);
}

static void test_nul_rejected(void)
{
    int writer = attach_pipe();
    d2r_user32_msg m;
    const char bytes[] = "move 1 2\0ignored\n";
    CHECK(write(writer, bytes, sizeof bytes - 1) == (ssize_t)sizeof bytes - 1);
    CHECK(peek(&m, 1) == 0 && g_input_fd < 0 && g_in_count == 0);
    close(writer);
}

int main(void)
{
    static const struct { const char *name; void (*test)(void); } cases[] = {
        {"eagain_and_fragments", test_eagain_and_fragments},
        {"order_and_noremove", test_order_and_noremove},
        {"descriptor_validation", test_descriptor_validation},
        {"eof_partial_rejected", test_eof_partial_rejected},
        {"malformed_stops_tail", test_malformed_stops_tail},
        {"lifetime_bound_and_rollback", test_lifetime_bound_and_rollback},
        {"exact_capacity", test_exact_capacity},
        {"script_then_live_tail", test_script_then_live_tail},
        {"long_line_rejected", test_long_line_rejected},
        {"poll_budget", test_poll_budget},
        {"nul_rejected", test_nul_rejected},
    };
    unsigned failures = 0;
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        fflush(NULL);
        pid_t child = fork();
        CHECK(child >= 0);
        if (!child) {
            alarm(5); /* An accidental blocking read must fail boundedly. */
            int nullfd = open("/dev/null", O_WRONLY);
            CHECK(nullfd >= 0 && dup2(nullfd, STDOUT_FILENO) >= 0);
            close(nullfd);
            cases[i].test();
            free(g_in);
            exit(0);
        }
        int status;
        CHECK(waitpid(child, &status, 0) == child);
        int ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
        printf("%s %s\n", ok ? "PASS" : "FAIL", cases[i].name);
        if (!ok) ++failures;
    }
    printf("live_input_test: %zu cases, %u failures\n",
           sizeof cases / sizeof cases[0], failures);
    return failures ? 1 : 0;
}
