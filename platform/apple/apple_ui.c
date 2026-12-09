#include "apple_ui.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is_ios(void) { return !strcmp(SDL_GetPlatform(), "iOS"); }

unsigned d2r_apple_ui_window_flags(void) {
    /* Dim the home indicator and ask for a second swipe before the system
     * takes an edge gesture: the belt and skill buttons sit near that edge. */
    SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
    unsigned flags = D2R_SDL_VIDEO_HIGH_DENSITY;
    if (is_ios()) flags |= D2R_SDL_VIDEO_BORDERLESS; /* no status bar */
    return flags;
}

/* ---- the controls, drawn with the renderer ---------------------------------
 * For hosts without a native overlay (and for looking at the layout on a
 * desktop build with D2R_TOUCH_UI=1). Plain shapes in the overlay's colours
 * and the renderer's built-in 8 px font. */

typedef struct paint {
    SDL_Renderer *renderer;
    float k;        /* pixels per window point */
    float text;     /* scale of the 8 px font, in pixels */
} paint;

static const SDL_Color k_tone[3] = {{216, 189, 122, 255}, {206, 78, 64, 255}, {96, 144, 224, 255}};
static const SDL_Color k_ink = {217, 203, 166, 255};

static void set_color(const paint *p, SDL_Color c, int alpha) {
    SDL_SetRenderDrawColor(p->renderer, c.r, c.g, c.b, (Uint8)alpha);
}
static void fill_rect(const paint *p, float x, float y, float w, float h) {
    SDL_FRect r = {x * p->k, y * p->k, w * p->k, h * p->k};
    SDL_RenderFillRect(p->renderer, &r);
}
static void frame_rect(const paint *p, float x, float y, float w, float h, float t) {
    fill_rect(p, x, y, w, t);
    fill_rect(p, x, y + h - t, w, t);
    fill_rect(p, x, y + t, t, h - 2 * t);
    fill_rect(p, x + w - t, y + t, t, h - 2 * t);
}
/* A ring between two radii (inner 0: a disc), as one triangle strip. */
static void ring(const paint *p, float cx, float cy, float inner, float outer, SDL_Color c, int alpha) {
    enum { SEGMENTS = 36 };
    SDL_Vertex vertices[2 * (SEGMENTS + 1)];
    int indices[6 * SEGMENTS];
    const SDL_FColor color = {(float)c.r / 255.0f, (float)c.g / 255.0f, (float)c.b / 255.0f,
                              (float)alpha / 255.0f};
    for (int i = 0; i <= SEGMENTS; ++i) {
        float a = (float)i * 6.2831853f / (float)SEGMENTS, s = sinf(a), co = cosf(a);
        vertices[2 * i] = (SDL_Vertex){{(cx + co * inner) * p->k, (cy + s * inner) * p->k}, color, {0, 0}};
        vertices[2 * i + 1] = (SDL_Vertex){{(cx + co * outer) * p->k, (cy + s * outer) * p->k}, color, {0, 0}};
    }
    for (int i = 0; i < SEGMENTS; ++i) {
        int *at = &indices[6 * i], a = 2 * i;
        at[0] = a; at[1] = a + 1; at[2] = a + 2;
        at[3] = a + 1; at[4] = a + 3; at[5] = a + 2;
    }
    SDL_RenderGeometry(p->renderer, NULL, vertices, 2 * (SEGMENTS + 1), indices, 6 * SEGMENTS);
}
/* `label` centred on a point, cut to what fits in `room` points. */
static void label(const paint *p, const char *text, float cx, float cy, float room, int alpha) {
    char cut[16];
    size_t n = strlen(text);
    size_t fits = (size_t)(room * p->k / (8.0f * p->text));
    if (n > fits) n = fits;
    if (n >= sizeof cut) n = sizeof cut - 1;
    if (!n) return;
    memcpy(cut, text, n);
    cut[n] = '\0';
    float w = (float)n * 8.0f * p->text;
    SDL_SetRenderScale(p->renderer, p->text, p->text);
    set_color(p, k_ink, alpha);
    SDL_RenderDebugText(p->renderer, (cx * p->k - w / 2) / p->text, (cy * p->k - 4.0f * p->text) / p->text, cut);
    SDL_SetRenderScale(p->renderer, 1.0f, 1.0f);
}
static void draw_item(const paint *p, const d2r_apple_hud *hud, const d2r_apple_hud_item *item) {
    const SDL_Color tone = k_tone[item->tone < 3 ? item->tone : 0];
    const SDL_Color plate = item->pressed ? (SDL_Color){78, 60, 34, 255} : (SDL_Color){20, 16, 13, 255};
    /* What lies on the picture lets it show through until it is touched or
     * lit; what lies on one of the game's globes is a rim and no more. */
    const int see = item->faint && !item->pressed && !item->lit;
    const int ink = item->dim ? 90 : 235, edge = item->dim ? 80 : item->lit ? 255 : see ? 170 : 200;
    const int body = item->hollow ? (item->pressed || item->lit ? 60 : 0) : item->pressed ? 235 : see ? 120 : 190;
    const float x = (float)item->rect.x, y = (float)item->rect.y;
    const float w = (float)item->rect.w, h = (float)item->rect.h;
    const float cx = x + w / 2, cy = y + h / 2;
    if (item->shape == D2R_APPLE_SHAPE_RING) {
        if (!item->hollow) ring(p, cx, cy, 0, w / 2, plate, see ? 40 : 70);
        ring(p, cx, cy, w / 2 - 2, w / 2, tone, see ? 120 : 150);
        if (hud->knob_r > 0) {
            ring(p, (float)hud->knob_x, (float)hud->knob_y, 0, (float)hud->knob_r, tone, see ? 90 : 150);
            ring(p, (float)hud->knob_x, (float)hud->knob_y, (float)hud->knob_r - 2, (float)hud->knob_r, tone,
                 see ? 150 : 230);
        }
        return;
    }
    if (item->shape == D2R_APPLE_SHAPE_ROUND) {
        if (body) ring(p, cx, cy, 0, w / 2, item->hollow ? tone : plate, body);
        ring(p, cx, cy, w / 2 - (item->lit ? 4.0f : 2.0f), w / 2, tone, edge);
    } else {
        set_color(p, plate, body);
        fill_rect(p, x, y, w, h);
        set_color(p, tone, edge);
        frame_rect(p, x, y, w, h, item->lit ? 3.0f : 1.5f);
    }
    /* A hollow button says what it does over its rim, not over the globe. */
    if (item->hollow) label(p, item->label, cx, y - 8, w + 24, ink);
    else label(p, item->label, cx, cy, w - 4, ink);
}
static void draw_hud(void *user) {
    d2r_apple_ui *ui = user;
    ui->stale = 0;
    ui->drawn = 0;
    const d2r_apple_hud *hud = ui->play ? d2r_apple_play_hud(ui->play) : NULL;
    SDL_Renderer *renderer = ui->window ? SDL_GetRenderer(ui->window) : NULL;
    if (!hud || !hud->shown || ui->native || ui->undrawn || !renderer) return;
    int ww = 0, wh = 0, pw = 0, ph = 0;
    paint p = {renderer, 1.0f, 1.0f};
    SDL_GetWindowSize(ui->window, &ww, &wh);
    if (SDL_GetRenderOutputSize(renderer, &pw, &ph) && ww > 0 && pw > 0)
        p.k = (float)pw / (float)ww;
    p.text = p.k >= 1.5f ? floorf(p.k + 0.5f) : 1.0f;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < hud->count; ++i) draw_item(&p, hud, &hud->items[i]);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    ui->drawn = hud->count > 0;
}

/* ---- window glue ----------------------------------------------------------- */

int d2r_apple_ui_refresh_input_mode(d2r_apple_ui *ui, int mouse_event, int direct_touch) {
    if (!ui) return 0;
    int want_pads = 0;
    int has_kbd = SDL_HasKeyboard() ? 1 : 0;
    int has_mouse = SDL_HasMouse() ? 1 : 0;
    if (ui->force_touch >= 0) {
        want_pads = ui->force_touch;
    } else if (!is_ios()) {
        want_pads = 0;
    } else {
        if (mouse_event) ui->hw_pointer_seen = 1;
        if (!has_kbd && !has_mouse) ui->hw_pointer_seen = 0;
        if (direct_touch && !(has_kbd && has_mouse)) ui->hw_pointer_seen = 0;
        int pc_mode = has_kbd && (has_mouse || ui->hw_pointer_seen);
        want_pads = !pc_mode;
    }
    if (want_pads == ui->pads_wanted) return 0;
    ui->pads_wanted = want_pads;
    SDL_Log("d2r-apple: input mode -> %s (kbd=%d mouse=%d ptr=%d)",
            want_pads ? "touch" : "pc", has_kbd, has_mouse, ui->hw_pointer_seen);
    return 1;
}

void d2r_apple_ui_init(d2r_apple_ui *ui, SDL_Window *window, d2r_sdl_video *video,
                       d2r_apple_play *play) {
    memset(ui, 0, sizeof *ui);
    ui->window = window;
    ui->video = video;
    ui->play = play;
    /* Touch controls belong to touch hosts without hardware keyboard+mouse.
     * D2R_TOUCH_UI=1/0 overrides, which is how they are exercised on a desktop
     * build; 2 is 1 without drawing them, for a picture of the game as it lies
     * under them. */
    const char *force = getenv("D2R_TOUCH_UI");
    ui->force_touch = (force && force[0]) ? (force[0] != '0') : -1;
    ui->undrawn = force && force[0] == '2';
    ui->pads_wanted = -1;
    (void)d2r_apple_ui_refresh_input_mode(ui, 0, 0);
    d2r_sdl_video_set_overlay(video, draw_hud, ui);
}
void d2r_apple_ui_attach(d2r_apple_ui *ui, d2r_apple_platform *platform) {
    ui->platform = platform;
    ui->applied = 0; /* show the current controls to the new listener */
}
static void text_area(d2r_apple_ui *ui) {
    const d2r_apple_rect *g = &ui->picture;
    SDL_Rect area = {g->x, g->y, g->w, g->h};
    if (g->w > 0 && g->h > 0) SDL_SetTextInputArea(ui->window, &area, 0);
}
int d2r_apple_ui_apply(d2r_apple_ui *ui) {
    if (!ui || !ui->window || !ui->play) return 0;
    const d2r_apple_hud *hud = d2r_apple_play_hud(ui->play);
    if (ui->applied && hud->serial == ui->serial) return ui->stale;
    int moved = !ui->applied || memcmp(&hud->layout.game, &ui->picture, sizeof ui->picture) ||
                memcmp(&hud->crop, &ui->crop, sizeof ui->crop);
    ui->applied = 1;
    ui->serial = hud->serial;
    if (moved) {
        static const char *const modes[] = {"plain", "over", "deck", "?"};
        const d2r_apple_layout *l = &hud->layout;
        ui->picture = l->game;
        ui->crop = hud->crop;
        d2r_sdl_video_set_content_rect(ui->video, l->game.x, l->game.y, l->game.w, l->game.h);
        d2r_sdl_video_set_source_rect(ui->video, hud->crop.x, hud->crop.y, hud->crop.w, hud->crop.h);
        SDL_Log("d2r-apple: layout %s for %s, window %dx%d, safe %d,%d %dx%d, image %d,%d %dx%d, "
                "showing %d,%d %dx%d, %d controls",
                modes[l->mode & 3], d2r_apple_play_mode_name(hud->mode), ui->play->win_w, ui->play->win_h,
                l->safe.x, l->safe.y, l->safe.w, l->safe.h,
                l->game.x, l->game.y, l->game.w, l->game.h,
                hud->crop.x, hud->crop.y, hud->crop.w, hud->crop.h, hud->count);
        if (ui->keyboard) text_area(ui);
    }
    if (ui->platform) ui->native = d2r_apple_platform_hud(ui->platform, hud) != 0;
    /* The frame on screen shows the old picture or the old controls. */
    if (moved || (!ui->native && (hud->shown || ui->drawn))) ui->stale = 1;
    return ui->stale;
}
void d2r_apple_ui_update(d2r_apple_ui *ui, int playing) {
    if (!ui || !ui->window || !ui->play) return;
    int w = 0, h = 0, frame_w = 0, frame_h = 0;
    if (!SDL_GetWindowSize(ui->window, &w, &h)) return;
    SDL_Rect safe = {0, 0, w, h};
    (void)SDL_GetWindowSafeArea(ui->window, &safe);
    /* D2R_SAFE=x,y,w,h stands in for a screen's insets on a host that has
     * none: a desktop build looking at a phone's layout. */
    const char *fake = getenv("D2R_SAFE");
    int fx = 0, fy = 0, fake_w = 0, fake_h = 0;
    if (fake && sscanf(fake, "%d,%d,%d,%d", &fx, &fy, &fake_w, &fake_h) == 4 && fake_w > 0 && fake_h > 0)
        safe = (SDL_Rect){fx, fy, fake_w, fake_h};
    d2r_apple_play_touch_ui(ui->play, ui->pads_wanted);
    d2r_apple_play_attached(ui->play, playing);
    d2r_apple_play_window(ui->play, w, h, (d2r_apple_rect){safe.x, safe.y, safe.w, safe.h});
    if (d2r_sdl_video_frame_size(ui->video, &frame_w, &frame_h))
        d2r_apple_play_frame(ui->play, frame_w, frame_h);
    (void)d2r_apple_ui_apply(ui);
}
void d2r_apple_ui_show(d2r_apple_ui *ui) {
    if (!ui || !ui->video) return;
    if (!d2r_sdl_video_redraw(ui->video)) ui->stale = 0; /* nothing to show them on yet */
}
void d2r_apple_ui_keyboard(d2r_apple_ui *ui, int visible) {
    if (!ui || !ui->window) return;
    if (visible && is_ios() && SDL_HasKeyboard() && !ui->pads_wanted) {
        ui->keyboard = 0;
        SDL_StopTextInput(ui->window);
        return;
    }
    ui->keyboard = visible != 0;
    if (visible) {
        text_area(ui);
        SDL_PropertiesID props = SDL_CreateProperties();
        if (props) {
            SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_TYPE_NUMBER,
                                  SDL_TEXTINPUT_TYPE_TEXT);
            SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER,
                                  SDL_CAPITALIZE_NONE);
            SDL_SetBooleanProperty(props, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN,
                                   false);
            SDL_StartTextInputWithProperties(ui->window, props);
            SDL_DestroyProperties(props);
        } else {
            SDL_StartTextInput(ui->window);
        }
    } else {
        SDL_StopTextInput(ui->window);
    }
}
void d2r_apple_ui_draw_idle(d2r_apple_ui *ui, const char *title, const char *message) {
    SDL_Renderer *renderer = ui && ui->window ? SDL_GetRenderer(ui->window) : NULL;
    if (!renderer) return;
    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(ui->window, &ww, &wh);
    float density = 1.0f;
    if (SDL_GetRenderOutputSize(renderer, &pw, &ph) && ww > 0 && pw > 0)
        density = (float)pw / (float)ww;
    /* The debug font is 8 px; 2x in points keeps it readable on any display. */
    float scale = density * 2.0f;
    SDL_SetRenderDrawColor(renderer, 13, 10, 9, 255);
    SDL_RenderClear(renderer);
    SDL_SetRenderScale(renderer, scale, scale);
    float x = 16.0f, y = 40.0f;
    SDL_SetRenderDrawColor(renderer, 216, 189, 122, 255); /* the overlay's gold */
    SDL_RenderDebugText(renderer, x, y, title ? title : "");
    SDL_SetRenderDrawColor(renderer, 217, 203, 166, 255); /* and its parchment */
    /* Wrap at word boundaries to the window width. */
    int columns = (int)(((float)ww / 2.0f - 2.0f * x) / 8.0f);
    if (columns < 16) columns = 16;
    if (columns > 120) columns = 120;
    const char *p = message ? message : "";
    y += 20.0f;
    while (*p) {
        char line[128];
        int n = 0, last_space = -1;
        while (p[n] && p[n] != '\n' && n < columns) {
            if (p[n] == ' ') last_space = n;
            ++n;
        }
        if (p[n] && p[n] != '\n' && last_space > 0) n = last_space;
        memcpy(line, p, (size_t)n);
        line[n] = '\0';
        SDL_RenderDebugText(renderer, x, y, line);
        y += 12.0f;
        p += n;
        while (*p == ' ' || *p == '\n') ++p;
    }
    SDL_SetRenderScale(renderer, 1.0f, 1.0f);
    SDL_RenderPresent(renderer);
}
