#include "apple_input_sdl.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

typedef struct fixture { int x, y, keys[256]; uint32_t buttons; } fixture;
static int pointer(void *user, int x, int y, uint32_t buttons) {
    fixture *f = user; f->x = x; f->y = y; f->buttons = buttons; return 1;
}
static int key(void *user, uint32_t vk, int down) {
    fixture *f = user; assert(vk < 256); f->keys[vk] = down; return 1;
}
/* With a route set (the app's control layer), touches and the controller go
 * to it and nothing reaches the controls directly. */
typedef struct routed {
    int touches, phase, x, y, buttons_down, buttons_up, last_button, stick_calls;
    int64_t finger; float lx, ly, rx, ry;
} routed;
static void route_touch(void *user, int64_t finger, int phase, int x, int y) {
    routed *r = user; ++r->touches; r->finger = finger; r->phase = phase; r->x = x; r->y = y;
}
static void route_button(void *user, int button, int down) {
    routed *r = user; r->last_button = button;
    if (down) ++r->buttons_down; else ++r->buttons_up;
}
static void route_sticks(void *user, float lx, float ly, float rx, float ry, float dt) {
    routed *r = user; (void)dt; ++r->stick_calls; r->lx = lx; r->ly = ly; r->rx = rx; r->ry = ry;
}
static void routing(SDL_Window *window) {
    fixture f = {0}; d2r_apple_controls controls; routed r = {0};
    d2r_apple_control_sink sink = {&f, pointer, key, NULL, NULL};
    d2r_apple_controls_init(&controls, &sink);
    d2r_host_view view = {0, 0, 800, 600, 800, 600};
    d2r_apple_controls_view(&controls, &view);
    d2r_apple_sdl_input input;
    assert(d2r_apple_sdl_input_init(&input, &controls, window));
    d2r_apple_sdl_route route = {&r, route_touch, route_button, route_sticks};
    d2r_apple_sdl_input_route(&input, &route);
    SDL_Event event = {0};
    event.type = SDL_EVENT_FINGER_DOWN;
    event.tfinger.fingerID = 23; event.tfinger.x = 0.5f; event.tfinger.y = 0.25f;
    assert(d2r_apple_sdl_input_event(&input, &event));
    assert(r.touches == 1 && r.finger == 23 && r.phase == 1 && r.x == 400 && r.y == 150);
    assert(!f.buttons); /* the route decides what a touch presses */
    event.type = SDL_EVENT_FINGER_MOTION; event.tfinger.x = 0.75f;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.touches == 2 && r.phase == 0 && r.x == 600);
    event.type = SDL_EVENT_FINGER_UP;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.touches == 3 && r.phase == -1);
    /* A touch the system took back is told apart from a lift, and so is a
     * release that arrives without usable geometry. */
    event.type = SDL_EVENT_FINGER_DOWN;
    d2r_apple_sdl_input_event(&input, &event);
    event.type = SDL_EVENT_FINGER_CANCELED;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.touches == 5 && r.phase == -2);
    event.type = SDL_EVENT_FINGER_DOWN;
    d2r_apple_sdl_input_event(&input, &event);
    event.type = SDL_EVENT_FINGER_UP; event.tfinger.x = NAN;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.touches == 7 && r.phase == -2);
    event.type = SDL_EVENT_FINGER_DOWN; /* a touch that cannot be placed is not one */
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.touches == 7);

    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    desc.name = "Apple controls routed gamepad";
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc); assert(id);
    event.type = SDL_EVENT_GAMEPAD_ADDED; event.gdevice.which = id;
    d2r_apple_sdl_input_event(&input, &event);
    assert(input.gamepad);
    event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    event.gbutton.which = id; event.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.buttons_down == 1 && r.last_button == D2R_APPLE_SDL_BUTTON_SOUTH && !f.buttons);
    d2r_apple_sdl_input_event(&input, &event); /* a repeat is not a second press */
    assert(r.buttons_down == 1);
    /* The route hears where a button sits, not SDL's number for it, and
     * nothing of the buttons it has no name for. */
    event.gbutton.button = SDL_GAMEPAD_BUTTON_MISC1;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.buttons_down == 1);
    event.gbutton.button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.buttons_down == 2 && r.last_button == D2R_APPLE_SDL_BUTTON_L1 && !f.keys['1']);
    /* Triggers are buttons past a good third of their travel. */
    event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION; event.gaxis.which = id;
    event.gaxis.axis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER; event.gaxis.value = 20000;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.buttons_down == 3 && r.last_button == D2R_APPLE_SDL_BUTTON_L2 && !f.keys[D2R_VK_SHIFT]);
    event.gaxis.value = 21000;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.buttons_down == 3);
    event.gaxis.axis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER; event.gaxis.value = 30000;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.buttons_down == 4 && r.last_button == D2R_APPLE_SDL_BUTTON_R2);
    /* ...and stay down until they are under a fifth: a finger that rests
     * half way, or shakes there, is one press and not a string of them. */
    for (int i = 0; i < 6; ++i) {
        event.gaxis.value = (Sint16)(i % 2 ? 11000 : 7000);
        d2r_apple_sdl_input_event(&input, &event);
        assert(r.buttons_down == 4 && r.buttons_up == 0);
    }
    event.gaxis.value = 100;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.buttons_up == 1 && r.last_button == D2R_APPLE_SDL_BUTTON_R2);
    /* Coming up from rest, the same shaking presses nothing. */
    for (int i = 0; i < 6; ++i) {
        event.gaxis.value = (Sint16)(i % 2 ? 11000 : 7000);
        d2r_apple_sdl_input_event(&input, &event);
        assert(r.buttons_down == 4 && r.buttons_up == 1);
    }
    event.gaxis.value = 12000;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.buttons_down == 5 && r.last_button == D2R_APPLE_SDL_BUTTON_R2);
    event.gaxis.value = 5999;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.buttons_up == 2 && r.last_button == D2R_APPLE_SDL_BUTTON_R2);
    /* Both sticks reach the route every tick. */
    assert(SDL_SetJoystickVirtualAxis(SDL_GetGamepadJoystick(input.gamepad), SDL_GAMEPAD_AXIS_LEFTX, 32767));
    assert(SDL_SetJoystickVirtualAxis(SDL_GetGamepadJoystick(input.gamepad), SDL_GAMEPAD_AXIS_RIGHTY, -32768));
    SDL_UpdateGamepads();
    d2r_apple_controls_flush(&controls);
    int px = f.x, py = f.y;
    d2r_apple_sdl_input_tick(&input);
    assert(r.stick_calls == 1 && r.lx > 0.99f && r.ly == 0 && r.rx == 0 && r.ry < -0.99f);
    assert(f.x == px && f.y == py); /* the route moves the cursor, or does not */
    /* Unplugged with buttons down: the route gets every release, and a
     * centred stick. */
    event.type = SDL_EVENT_GAMEPAD_REMOVED; event.gdevice.which = id;
    d2r_apple_sdl_input_event(&input, &event);
    assert(!input.gamepad && r.buttons_up == 5 && r.buttons_down == 5 && !input.triggers);
    assert(r.stick_calls == 2 && r.lx == 0 && r.ry == 0);
    assert(SDL_DetachVirtualJoystick(id));
    /* Without a route again the old mapping is back. */
    d2r_apple_sdl_input_route(&input, NULL);
    event.type = SDL_EVENT_FINGER_DOWN;
    event.tfinger.fingerID = 5; event.tfinger.x = 0.5f; event.tfinger.y = 0.25f;
    d2r_apple_sdl_input_event(&input, &event);
    assert(r.touches == 7 && f.x == 400 && f.y == 150 && f.buttons == D2R_MK_LBUTTON);
    d2r_apple_sdl_input_destroy(&input);
    assert(!f.buttons);
}
int main(void) {
    assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
    SDL_Window *window = SDL_CreateWindow("authored input fixture", 800, 600, SDL_WINDOW_HIDDEN);
    assert(window);
    fixture f = {0}; d2r_apple_controls controls;
    d2r_apple_control_sink sink = {&f, pointer, key, NULL, NULL};
    d2r_apple_controls_init(&controls, &sink);
    d2r_host_view view = {0, 0, 800, 600, 800, 600};
    d2r_apple_controls_view(&controls, &view);
    d2r_apple_sdl_input input;
    assert(d2r_apple_sdl_input_init(&input, &controls, window));
    SDL_Event event = {0};
    event.type = SDL_EVENT_FINGER_DOWN;
    event.tfinger.fingerID = 23; event.tfinger.x = 0.5f; event.tfinger.y = 0.25f;
    assert(d2r_apple_sdl_input_event(&input, &event));
    assert(f.x == 400 && f.y == 150 && f.buttons == D2R_MK_LBUTTON);
    event.type = SDL_EVENT_FINGER_CANCELED;
    d2r_apple_sdl_input_event(&input, &event); assert(!f.buttons);
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    desc.name = "Apple controls synthetic gamepad";
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc); assert(id);
    event.type = SDL_EVENT_GAMEPAD_ADDED; event.gdevice.which = id;
    d2r_apple_sdl_input_event(&input, &event);
    assert(input.gamepad && input.gamepad_id == id);
    event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    event.gbutton.which = id; event.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    d2r_apple_sdl_input_event(&input, &event); assert(f.buttons == D2R_MK_LBUTTON);
    event.gbutton.button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    d2r_apple_sdl_input_event(&input, &event); assert(f.keys['1']);
    event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    event.gaxis.which = id; event.gaxis.axis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER; event.gaxis.value = 20000;
    d2r_apple_sdl_input_event(&input, &event); assert(f.keys[D2R_VK_SHIFT]);
    event.type = SDL_EVENT_GAMEPAD_REMOVED; event.gdevice.which = id;
    d2r_apple_sdl_input_event(&input, &event);
    assert(!input.gamepad && !f.buttons && !f.keys['1'] && !f.keys[D2R_VK_SHIFT]);
    assert(SDL_DetachVirtualJoystick(id));
    d2r_apple_sdl_input_destroy(&input);
    routing(window);
    SDL_DestroyWindow(window); SDL_Quit();
    puts("apple SDL controls: PASS (finger cancel, virtual gamepad hotplug, buttons/trigger, disconnect "
         "releases, routed touches with cancel told apart, routed buttons by position, triggers "
         "and sticks)");
    return 0;
}
