#include "apple_input_sdl.h"
#include <math.h>
#include <string.h>

static void open_gamepad(d2r_apple_sdl_input *in, SDL_JoystickID id) {
    if (in->gamepad || !SDL_IsGamepad(id)) return;
    in->gamepad = SDL_OpenGamepad(id);
    if (in->gamepad) in->gamepad_id = id;
    const char *name = in->gamepad ? SDL_GetGamepadName(in->gamepad) : NULL;
    SDL_Log("d2r-apple: controller %s: %s", in->gamepad ? "connected" : "could not be opened",
            name ? name : "unnamed");
}
int d2r_apple_sdl_input_init(d2r_apple_sdl_input *in, d2r_apple_controls *controls,
                            SDL_Window *window) {
    memset(in, 0, sizeof *in);
    in->controls = controls; in->window = window; in->last_tick = SDL_GetTicks();
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return 0;
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (int i = 0; ids && i < count; ++i) open_gamepad(in, ids[i]);
    SDL_free(ids);
    return 1;
}
void d2r_apple_sdl_input_route(d2r_apple_sdl_input *in, const d2r_apple_sdl_route *route) {
    if (!in) return;
    if (route) in->route = *route;
    else memset(&in->route, 0, sizeof in->route);
}
/* Where a controller button sits, or -1 for one the route does not hear of. */
static int button_position(Uint8 button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return D2R_APPLE_SDL_BUTTON_SOUTH;
    case SDL_GAMEPAD_BUTTON_EAST: return D2R_APPLE_SDL_BUTTON_EAST;
    case SDL_GAMEPAD_BUTTON_WEST: return D2R_APPLE_SDL_BUTTON_WEST;
    case SDL_GAMEPAD_BUTTON_NORTH: return D2R_APPLE_SDL_BUTTON_NORTH;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return D2R_APPLE_SDL_BUTTON_L1;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return D2R_APPLE_SDL_BUTTON_R1;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return D2R_APPLE_SDL_BUTTON_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return D2R_APPLE_SDL_BUTTON_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return D2R_APPLE_SDL_BUTTON_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return D2R_APPLE_SDL_BUTTON_RIGHT;
    case SDL_GAMEPAD_BUTTON_START: return D2R_APPLE_SDL_BUTTON_START;
    case SDL_GAMEPAD_BUTTON_BACK: return D2R_APPLE_SDL_BUTTON_BACK;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return D2R_APPLE_SDL_BUTTON_L3;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return D2R_APPLE_SDL_BUTTON_R3;
    default: return -1;
    }
}
/* Tell the route about a controller button, remembering what it holds so a
 * controller that goes away releases it. */
static void route_button(d2r_apple_sdl_input *in, int button, int down) {
    if (button < 0 || button >= D2R_APPLE_SDL_BUTTON_COUNT) return;
    uint32_t bit = 1u << button;
    if (!!(in->route_buttons & bit) == !!down) return;
    in->route_buttons ^= bit;
    in->route.button(in->route.user, button, down);
}
/* A trigger is a button: down past a good third of its travel, up again
 * under a fifth. With one line to cross, a finger resting at it would be a
 * string of presses. */
enum { TRIGGER_DOWN = 12000, TRIGGER_UP = 6000 };
static int trigger_down(d2r_apple_sdl_input *in, int right, int value) {
    uint8_t bit = (uint8_t)(1u << (right != 0));
    if (value >= TRIGGER_DOWN) in->triggers |= bit;
    else if (value < TRIGGER_UP) in->triggers &= (uint8_t)~bit;
    return (in->triggers & bit) != 0;
}
static void route_release(d2r_apple_sdl_input *in) {
    if (!in->route.button) return;
    for (int button = 0; button < D2R_APPLE_SDL_BUTTON_COUNT; ++button)
        if (in->route_buttons & (1u << button)) route_button(in, button, 0);
}
static int button_action(Uint8 button, d2r_apple_action *action) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: *action = D2R_APPLE_LEFT; break;
    case SDL_GAMEPAD_BUTTON_EAST: *action = D2R_APPLE_RIGHT; break;
    case SDL_GAMEPAD_BUTTON_WEST: *action = D2R_APPLE_SKILL1; break;
    case SDL_GAMEPAD_BUTTON_NORTH: *action = D2R_APPLE_SKILL2; break;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: *action = D2R_APPLE_POTION1; break;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: *action = D2R_APPLE_POTION2; break;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: *action = D2R_APPLE_POTION3; break;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: *action = D2R_APPLE_POTION4; break;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: *action = D2R_APPLE_SKILL3; break;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: *action = D2R_APPLE_SKILL4; break;
    case SDL_GAMEPAD_BUTTON_START: *action = D2R_APPLE_ESCAPE; break;
    case SDL_GAMEPAD_BUTTON_BACK: *action = D2R_APPLE_MAP; break;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: *action = D2R_APPLE_INVENTORY; break;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: *action = D2R_APPLE_ENTER; break;
    default: return 0;
    }
    return 1;
}
int d2r_apple_sdl_input_event(d2r_apple_sdl_input *in, const SDL_Event *event) {
    if (!in || !in->controls) return 0;
    d2r_apple_controls *c = in->controls;
    switch (event->type) {
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        /* Indirect trackpads (e.g. MacBook / Magic Trackpad) also emit
         * SDL_EVENT_FINGER_* alongside cursor motion; never route them to
         * the touchscreen play layer. */
        SDL_TouchDeviceType dtype = SDL_GetTouchDeviceType(event->tfinger.touchID);
        if (dtype == SDL_TOUCH_DEVICE_INDIRECT_RELATIVE ||
            dtype == SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE)
            return 0;
        int w = 0, h = 0;
        int phase = event->type == SDL_EVENT_FINGER_DOWN ? 1 :
                    event->type == SDL_EVENT_FINGER_MOTION ? 0 : -1;
        int64_t finger = (int64_t)event->tfinger.fingerID;
        if (!isfinite(event->tfinger.x) || !isfinite(event->tfinger.y) ||
            !SDL_GetWindowSize(in->window, &w, &h) || w <= 0 || h <= 0 || w > 32768 || h > 32768) {
            /* A matching release must not depend on usable geometry. Keep
             * the last cursor and release only this contact's touch source. */
            if (in->route.touch) {
                if (phase < 0) in->route.touch(in->route.user, finger, -2, 0, 0);
            } else if (phase < 0 && c->finger_active && c->finger == finger)
                d2r_apple_controls_release(c, D2R_APPLE_SOURCE_TOUCH);
            return 1;
        }
        float x = event->tfinger.x, y = event->tfinger.y;
        /* Bound before float-to-int; keep touches outside the window outside. */
        x = fminf(2, fmaxf(-1, x)); y = fminf(2, fmaxf(-1, y));
        int wx = (int)floorf(x * (float)w), wy = (int)floorf(y * (float)h);
        if (in->route.touch)
            in->route.touch(in->route.user, finger,
                event->type == SDL_EVENT_FINGER_CANCELED ? -2 : phase, wx, wy);
        else d2r_apple_controls_touch(c, finger, phase, wx, wy);
        return 1;
    }
    case SDL_EVENT_GAMEPAD_ADDED:
        open_gamepad(in, event->gdevice.which); return 1;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (event->gdevice.which == in->gamepad_id) {
            route_release(in);
            if (in->route.sticks) in->route.sticks(in->route.user, 0, 0, 0, 0, 0);
            d2r_apple_controls_release(c, D2R_APPLE_SOURCE_GAMEPAD);
            SDL_CloseGamepad(in->gamepad); in->gamepad = NULL; in->gamepad_id = 0;
            in->triggers = 0;
            SDL_Log("d2r-apple: controller disconnected");
        }
        return 1;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP: {
        if (event->gbutton.which != in->gamepad_id) return 1;
        d2r_apple_action action;
        if (in->route.button && event->gbutton.button != SDL_GAMEPAD_BUTTON_GUIDE)
            route_button(in, button_position(event->gbutton.button),
                         event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        else if (button_action(event->gbutton.button, &action))
            d2r_apple_controls_action(c, action, D2R_APPLE_SOURCE_GAMEPAD,
                event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        else if (event->gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE && event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
            d2r_apple_controls_keyboard(c, !c->keyboard);
        return 1;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (event->gaxis.which != in->gamepad_id) return 1;
        if (event->gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && event->gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
            return 1;
        {
            int right = event->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
            int down = trigger_down(in, right, event->gaxis.value);
            if (in->route.button) route_button(in, right ? D2R_APPLE_SDL_BUTTON_R2 : D2R_APPLE_SDL_BUTTON_L2, down);
            else if (!right) d2r_apple_controls_action(c, D2R_APPLE_SHIFT, D2R_APPLE_SOURCE_GAMEPAD, down);
        }
        return 1;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
        d2r_apple_controls_cancel(c); return 0; /* also notify USER32 */
    case SDL_EVENT_MOUSE_MOTION:
        return event->motion.which == SDL_TOUCH_MOUSEID;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return event->button.which == SDL_TOUCH_MOUSEID;
    default: return 0;
    }
}
void d2r_apple_sdl_input_tick(d2r_apple_sdl_input *in) {
    Uint64 now = SDL_GetTicks();
    float dt = (float)(now - in->last_tick) / 1000.0f;
    in->last_tick = now;
    if (in->gamepad) {
        float x = SDL_GetGamepadAxis(in->gamepad, SDL_GAMEPAD_AXIS_RIGHTX) / 32768.0f;
        float y = SDL_GetGamepadAxis(in->gamepad, SDL_GAMEPAD_AXIS_RIGHTY) / 32768.0f;
        float lx = SDL_GetGamepadAxis(in->gamepad, SDL_GAMEPAD_AXIS_LEFTX) / 32768.0f;
        float ly = SDL_GetGamepadAxis(in->gamepad, SDL_GAMEPAD_AXIS_LEFTY) / 32768.0f;
        if (in->route.sticks) in->route.sticks(in->route.user, lx, ly, x, y, dt);
        else {
            if (fabsf(x) < 0.18f && fabsf(y) < 0.18f) { x = lx; y = ly; }
            d2r_apple_controls_stick(in->controls, x, y, dt);
        }
    }
    d2r_apple_controls_flush(in->controls);
}
void d2r_apple_sdl_input_destroy(d2r_apple_sdl_input *in) {
    if (!in || !in->controls) return;
    route_release(in);
    d2r_apple_controls_cancel(in->controls);
    if (in->gamepad) SDL_CloseGamepad(in->gamepad);
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    memset(in, 0, sizeof *in);
}
