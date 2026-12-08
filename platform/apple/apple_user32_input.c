#include "apple_user32_input.h"

static int pointer(void *user, int x, int y, uint32_t buttons) {
    d2r_apple_user32_input *in = user;
    return in->host && d2r_u32_host_virtual_pointer(in->host, x, y, buttons);
}
static int key(void *user, uint32_t vk, int down) {
    d2r_apple_user32_input *in = user;
    return in->host && d2r_u32_host_virtual_key(in->host, vk, down);
}
static int target(void *user, uint32_t word0, uint32_t word1) {
    d2r_apple_user32_input *in = user;
    d2r_host_msg message = {0};
    message.message = D2R_APPLE_WM_TARGET;
    message.wParam = word0;
    message.lParam = word1;
    return in->host && d2r_u32_host_post(in->host, &message);
}
static void keyboard(void *user, int visible) {
    d2r_apple_user32_input *in = user;
    if (in->keyboard) in->keyboard(in->keyboard_user, visible);
}
void d2r_apple_user32_input_init(d2r_apple_user32_input *in,
    d2r_apple_controls *controls, d2r_u32_host *host,
    void (*keyboard_callback)(void *, int), void *keyboard_user) {
    *in = (d2r_apple_user32_input){host, controls, keyboard_user, keyboard_callback};
    const d2r_apple_control_sink sink = {in, pointer, key, keyboard, target};
    d2r_apple_controls_init(controls, &sink);
}
int d2r_apple_user32_input_attach(d2r_apple_user32_input *in, d2r_u32_host *host) {
    if (!host || in->host) return 0;
    in->host = host;
    return 1;
}
void d2r_apple_user32_input_service(d2r_apple_user32_input *in) {
    if (!in->host) return;
    d2r_u32_host_service(in->host);
    d2r_apple_controls_flush(in->controls);
}
void d2r_apple_user32_input_cancel(d2r_apple_user32_input *in) {
    d2r_apple_controls_cancel(in->controls);
    if (in->host) d2r_u32_host_cancel_input(in->host);
}
