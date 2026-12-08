/* Synthetic Apple controls -> real host queue/backend. No game or Apple SDK. */
#include "apple_user32_input.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>

static int keyboard_visible;
static void keyboard(void *user, int visible) {
    assert(user == &keyboard_visible);
    keyboard_visible = visible;
}
static void drain(d2r_u32_host *host) {
    d2r_host_msg m;
    while (d2r_u32_host_peek(host, &m, 1)) {}
}
int main(void) {
    assert(SDL_Init(0));
    d2r_apple_controls controls;
    d2r_apple_user32_input input;
    d2r_apple_user32_input_init(&input, &controls, NULL, keyboard, &keyboard_visible);
    d2r_apple_controls_action(&controls, D2R_APPLE_SHIFT, D2R_APPLE_SOURCE_OVERLAY, 1);
    assert(!controls.sent[D2R_APPLE_SHIFT]); /* unattached is rejection */
    d2r_apple_user32_input_service(&input);
    d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    d2r_u32_host *host = d2r_u32_host_create(&cfg, NULL);
    assert(host && !d2r_apple_user32_input_attach(&input, NULL));
    assert(d2r_apple_user32_input_attach(&input, host));
    assert(!d2r_apple_user32_input_attach(&input, host));
    d2r_apple_user32_input_service(&input);
    assert(controls.sent[D2R_APPLE_SHIFT]);
    d2r_user32_backend backend;
    d2r_u32_host_backend(host, &backend);
    assert(backend.async_key_state(backend.user, D2R_VK_SHIFT) & 0x8000);
    drain(host);
    d2r_host_view view;
    assert(d2r_host_fit_view(800, 600, 800, 600, &view));
    d2r_apple_controls_view(&controls, &view);
    d2r_apple_controls_touch(&controls, 5, 1, 123, 234);
    d2r_host_msg m; int clicks = 0;
    while (d2r_u32_host_peek(host, &m, 1)) {
        if (m.message == D2R_WM_LBUTTONDOWN) {
            assert(m.wParam == (D2R_MK_LBUTTON | D2R_MK_SHIFT));
            assert((m.lParam & 0xffff) == 123 && ((m.lParam >> 16) & 0xffff) == 234);
            ++clicks;
        }
    }
    assert(clicks == 1);
    d2r_apple_controls_action(&controls, D2R_APPLE_LEFT, D2R_APPLE_SOURCE_GAMEPAD, 1);
    d2r_apple_controls_touch(&controls, 5, -1, 123, 234);
    assert(backend.async_key_state(backend.user, D2R_VK_LBUTTON) & 0x8000);
    drain(host);
    d2r_host_msg filler = {0}; filler.message = 0; /* WM_NULL */
    unsigned filled = 0;
    while (d2r_u32_host_post(host, &filler)) { assert(++filled < 10000); }
    assert(filled);
    d2r_apple_controls_action(&controls, D2R_APPLE_POTION1, D2R_APPLE_SOURCE_OVERLAY, 1);
    assert(!controls.sent[D2R_APPLE_POTION1]);
    drain(host);
    d2r_apple_user32_input_service(&input);
    assert(controls.sent[D2R_APPLE_POTION1]);
    assert(backend.async_key_state(backend.user, '1') & 0x8000);
    drain(host);
    while (d2r_u32_host_post(host, &filler)) {}
    d2r_apple_controls_keyboard(&controls, 1); assert(keyboard_visible);
    d2r_apple_user32_input_cancel(&input);
    assert(!keyboard_visible && !controls.finger_active);
    drain(host);
    for (int i = 0; i < 4; ++i) { d2r_apple_user32_input_service(&input); drain(host); }
    assert(!(backend.async_key_state(backend.user, '1') & 0x8000));
    assert(!(backend.async_key_state(backend.user, D2R_VK_SHIFT) & 0x8000));
    assert(!(backend.async_key_state(backend.user, D2R_VK_LBUTTON) & 0x8000));
    assert(!controls.sent_buttons && !controls.sent[D2R_APPLE_SHIFT]);
    d2r_u32_host_stats stats; d2r_u32_host_get_stats(host, &stats);
    assert(!stats.refused_polls); /* service must never drain SDL queue */
    d2r_u32_host_destroy(host);
    SDL_Quit();
    puts("apple USER32 controls: PASS (attach, held state, touch/modifiers, merged sources, saturation retry, cancel)");
    return 0;
}
