#ifndef D2R_APPLE_INPUT_SDL_H
#define D2R_APPLE_INPUT_SDL_H
#include "apple_controls.h"
#include <SDL3/SDL.h>
/* Controller buttons as the route hears of them: by where they sit (the SDL
 * names: SOUTH is A on an Xbox pad), with a trigger pulled past a quarter of
 * its travel counting as a button. The order is d2r_apple_pad_button's. */
typedef enum d2r_apple_sdl_button {
    D2R_APPLE_SDL_BUTTON_SOUTH, D2R_APPLE_SDL_BUTTON_EAST, D2R_APPLE_SDL_BUTTON_WEST,
    D2R_APPLE_SDL_BUTTON_NORTH, D2R_APPLE_SDL_BUTTON_L1, D2R_APPLE_SDL_BUTTON_R1,
    D2R_APPLE_SDL_BUTTON_L2, D2R_APPLE_SDL_BUTTON_R2, D2R_APPLE_SDL_BUTTON_UP,
    D2R_APPLE_SDL_BUTTON_DOWN, D2R_APPLE_SDL_BUTTON_LEFT, D2R_APPLE_SDL_BUTTON_RIGHT,
    D2R_APPLE_SDL_BUTTON_START, D2R_APPLE_SDL_BUTTON_BACK, D2R_APPLE_SDL_BUTTON_L3,
    D2R_APPLE_SDL_BUTTON_R3, D2R_APPLE_SDL_BUTTON_COUNT
} d2r_apple_sdl_button;
/* Someone who interprets touches and the controller instead of the plain
 * mapping below (the control layer, apple_play.h; the app connects the two).
 * Any member may be NULL: that kind of input then keeps the plain mapping. */
typedef struct d2r_apple_sdl_route {
    void *user;
    /* phase: 1 down, 0 motion, -1 up, -2 cancelled (or its position could not
     * be had; x and y are then meaningless). Window points. */
    void (*touch)(void *user, int64_t finger, int phase, int x, int y);
    /* button: a d2r_apple_sdl_button; buttons that have no name there (the
     * paddles, a touchpad click) are not passed on. Every press is followed
     * by its release, also when the controller goes away. */
    void (*button)(void *user, int button, int down);
    /* Both sticks, -1..1 as SDL reports them, once per tick. */
    void (*sticks)(void *user, float lx, float ly, float rx, float ry, float dt);
} d2r_apple_sdl_route;
typedef struct d2r_apple_sdl_input {
    d2r_apple_controls *controls;
    SDL_Window *window;
    SDL_Gamepad *gamepad;
    SDL_JoystickID gamepad_id;
    Uint64 last_tick;
    d2r_apple_sdl_route route;
    uint32_t route_buttons;      /* bit n: the route holds d2r_apple_sdl_button n down */
    uint8_t triggers;            /* bit 0: the left trigger counts as down; bit 1: the right */
} d2r_apple_sdl_input;
/* Main-thread only. SDL's Apple gamepad driver uses GameController. */
int d2r_apple_sdl_input_init(d2r_apple_sdl_input *input, d2r_apple_controls *controls,
                            SDL_Window *window);
/* NULL restores the plain mapping. Set it before input arrives. */
void d2r_apple_sdl_input_route(d2r_apple_sdl_input *input, const d2r_apple_sdl_route *route);
/* Caller publishes the current logical-window view to controls before events;
 * resize events pass through and do not update geometry here. Returns 1 for
 * consumed events, 0 for caller handling (including focus/background cancel).
 * Matching touch up/cancel releases even if coordinates or size are unusable. */
int d2r_apple_sdl_input_event(d2r_apple_sdl_input *input, const SDL_Event *event);
void d2r_apple_sdl_input_tick(d2r_apple_sdl_input *input);
void d2r_apple_sdl_input_destroy(d2r_apple_sdl_input *input);
#endif
