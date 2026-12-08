/* The image rectangle. The shell tells the video backend where the game image
 * goes (d2r_sdl_video_set_content_rect) and which part of it to show there
 * (d2r_sdl_video_set_source_rect, the zoom on an open panel); the touch layer
 * maps fingers through the view the backend reports, and the native overlay
 * frames that rectangle. This checks that the reported view and the pixels
 * that reach the window are that rectangle and that part, that the size of
 * the game's image is reported, and that controls drawn through the overlay
 * hook land on the frame, also when it is shown again without the game.
 * Run with SDL_VIDEO_DRIVER=offscreen. */
#include "host_video.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { GAME_W = 800, GAME_H = 600, WIN_W = 1000, WIN_H = 1400 };
enum { RED = 0xCC, GREEN = 0x66, BLUE = 0x33 };
/* A second colour fills the game's lower right quarter, less a 20 px strip
 * along the quarter's top and left: enough to tell which part is shown and
 * which way up, and clear of the middle row and column the edge probes use. */
enum { MARK_X = 420, MARK_Y = 320, RED2 = 0x22, GREEN2 = 0x88, BLUE2 = 0xDD };

static unsigned char *shot;
static int shot_w, shot_h;

static void capture(d2r_sdl_video *video, int surface, const char *path) {
    d2r_video_backend *backend = d2r_sdl_video_backend(video);
    backend->present(backend->ctx, surface);
    assert(d2r_sdl_video_save_screenshot(video, path));
    FILE *file = fopen(path, "rb");
    assert(file);
    int maximum = 0;
    assert(fscanf(file, "P6 %d %d %d", &shot_w, &shot_h, &maximum) == 3 && maximum == 255);
    assert(fgetc(file) == '\n' && shot_w == WIN_W && shot_h == WIN_H);
    free(shot);
    shot = malloc((size_t)shot_w * (size_t)shot_h * 3);
    assert(shot && fread(shot, 3, (size_t)shot_w * (size_t)shot_h, file) == (size_t)shot_w * (size_t)shot_h);
    fclose(file);
    remove(path);
}
static int near(int a, int b) { return abs(a - b) <= 2; }
/* 1 the game's colour, 2 its marked quarter, 3 what the overlay drew, 0 the
 * black around the picture, -1 anything else. */
static int pixel(int x, int y) {
    const unsigned char *p = shot + ((size_t)y * (size_t)shot_w + (size_t)x) * 3;
    if (near(p[0], RED) && near(p[1], GREEN) && near(p[2], BLUE)) return 1;
    if (near(p[0], RED2) && near(p[1], GREEN2) && near(p[2], BLUE2)) return 2;
    if (near(p[0], 255) && near(p[1], 0) && near(p[2], 255)) return 3;
    return p[0] <= 2 && p[1] <= 2 && p[2] <= 2 ? 0 : -1;
}
/* What the overlay hook draws: a magenta square in the window's corner. */
static int overlays;
static void draw_overlay(void *user) {
    SDL_Renderer *renderer = user;
    SDL_FRect square = {4, 4, 12, 12};
    ++overlays;
    SDL_SetRenderDrawColor(renderer, 255, 0, 255, 255);
    SDL_RenderFillRect(renderer, &square);
}
/* The picture is the rectangle x,y,w,h: full colour just inside every edge
 * and in the middle, black just outside. */
static void expect_image(int x, int y, int w, int h) {
    const int mx = x + w / 2, my = y + h / 2;
    assert(pixel(mx, my) == 1);
    assert(pixel(x + 1, my) == 1 && pixel(x + w - 2, my) == 1);
    assert(pixel(mx, y + 1) == 1 && pixel(mx, y + h - 2) == 1);
    if (x > 0) assert(pixel(x - 1, my) == 0);
    if (y > 0) assert(pixel(mx, y - 1) == 0);
    if (x + w < shot_w) assert(pixel(x + w, my) == 0);
    if (y + h < shot_h) assert(pixel(mx, y + h) == 0);
}
static void expect_view(d2r_sdl_video *video, int x, int y, int w, int h) {
    d2r_host_view view;
    d2r_sdl_video_get_view(video, &view);
    assert(view.dst_x == x && view.dst_y == y && view.dst_w == w && view.dst_h == h);
    assert(view.game_w == GAME_W && view.game_h == GAME_H);
    /* A finger in a corner of the picture is that corner of the game. */
    int gx = -1, gy = -1;
    assert(d2r_host_map_pointer(&view, x, y, &gx, &gy) && gx == 0 && gy == 0);
    assert(d2r_host_map_pointer(&view, x + w - 1, y + h - 1, &gx, &gy));
    assert(gx >= GAME_W - 3 && gx < GAME_W && gy >= GAME_H - 3 && gy < GAME_H);
    assert(!d2r_host_map_pointer(&view, x + w, y + h, &gx, &gy));
}

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : "content_rect_test.ppm";
    char error[256] = "";
    d2r_sdl_video *video = d2r_sdl_video_create_ex("image rect", GAME_W, GAME_H, WIN_W, WIN_H, 0,
                                                   error, sizeof error);
    if (!video || !d2r_sdl_video_init_renderer(video, 0, error, sizeof error)) {
        fprintf(stderr, "content rect: %s\n", error);
        return 1;
    }
    d2r_video_backend *backend = d2r_sdl_video_backend(video);
    /* Nothing to show yet: no size, and nothing to show again. */
    int frame_w = -1, frame_h = -1;
    assert(!d2r_sdl_video_frame_size(video, &frame_w, &frame_h) && !frame_w && !frame_h);
    assert(!d2r_sdl_video_redraw(video));
    int surface = backend->create_surface(backend->ctx, GAME_W, GAME_H);
    assert(surface);
    assert(d2r_sdl_video_frame_size(video, &frame_w, &frame_h) && frame_w == GAME_W && frame_h == GAME_H);
    assert(d2r_sdl_video_frame_size(video, NULL, NULL));
    uint32_t *frame = malloc(sizeof *frame * GAME_W * GAME_H);
    assert(frame);
    for (int i = 0; i < GAME_W * GAME_H; ++i) {
        int marked = i % GAME_W >= MARK_X && i / GAME_W >= MARK_Y;
        frame[i] = marked ? 0xFF000000u | (uint32_t)BLUE2 << 16 | (uint32_t)GREEN2 << 8 | RED2
                          : 0xFF000000u | (uint32_t)BLUE << 16 | (uint32_t)GREEN << 8 | RED;
    }
    d2r_rect whole = {0, 0, GAME_W, GAME_H};
    backend->upload_indices(backend->ctx, surface, frame, GAME_W, &whole);
    free(frame);

    /* No rectangle: whole-number letterbox in the middle of the window. */
    expect_view(video, 100, 400, 800, 600);
    capture(video, surface, path);
    expect_image(100, 400, 800, 600);

    /* A rectangle of the game's shape is filled exactly, at any scale. */
    d2r_sdl_video_set_content_rect(video, 0, 0, 764, 573);
    expect_view(video, 0, 0, 764, 573);
    capture(video, surface, path);
    expect_image(0, 0, 764, 573);
    d2r_sdl_video_set_content_rect(video, 118, 40, 400, 300);
    expect_view(video, 118, 40, 400, 300);
    capture(video, surface, path);
    expect_image(118, 40, 400, 300);

    /* So is one that lost a pixel to rounding: 382 wide wants 286.5 rows. The
     * overlay frames the rectangle it asked for, not a pixel less. */
    d2r_sdl_video_set_content_rect(video, 0, 0, 382, 286);
    expect_view(video, 0, 0, 382, 286);
    capture(video, surface, path);
    expect_image(0, 0, 382, 286);
    for (int side = 1; side <= 1400; ++side) {
        d2r_sdl_video_set_content_rect(video, 3, 5, side, side * GAME_H / GAME_W ? side * GAME_H / GAME_W : 1);
        d2r_host_view view;
        d2r_sdl_video_get_view(video, &view);
        assert(view.dst_x == 3 && view.dst_y == 5 && view.dst_w == side);
        assert(view.dst_h == (side * GAME_H / GAME_W ? side * GAME_H / GAME_W : 1));
        d2r_sdl_video_set_content_rect(video, 3, 5, side * GAME_W / GAME_H ? side * GAME_W / GAME_H : 1, side);
        d2r_sdl_video_get_view(video, &view);
        assert(view.dst_x == 3 && view.dst_y == 5 && view.dst_h == side);
        assert(view.dst_w == (side * GAME_W / GAME_H ? side * GAME_W / GAME_H : 1));
    }

    /* Any other shape: the largest fit, centred in it. */
    d2r_sdl_video_set_content_rect(video, 20, 100, 900, 1200);
    expect_view(video, 20, 362, 900, 675);
    capture(video, surface, path);
    expect_image(20, 362, 900, 675);
    d2r_sdl_video_set_content_rect(video, 0, 700, 1000, 300);
    expect_view(video, 300, 700, 400, 300);
    capture(video, surface, path);
    expect_image(300, 700, 400, 300);

    /* An empty rectangle is "no rectangle" again. */
    d2r_sdl_video_set_content_rect(video, 5, 5, 0, 300);
    expect_view(video, 100, 400, 800, 600);
    capture(video, surface, path);
    expect_image(100, 400, 800, 600);

    /* ---- zoom: a part of the image fills the rectangle ---- */
    d2r_host_view view;
    int gx = -1, gy = -1;
    /* The lower right quarter at life size. */
    d2r_sdl_video_set_content_rect(video, 10, 20, 400, 300);
    d2r_sdl_video_set_source_rect(video, 400, 300, 400, 300);
    d2r_sdl_video_get_view(video, &view);
    /* The view is where the WHOLE image would lie at this scale. */
    assert(view.dst_x == -390 && view.dst_y == -280 && view.dst_w == 800 && view.dst_h == 600);
    assert(view.game_w == GAME_W && view.game_h == GAME_H);
    assert(d2r_host_map_pointer(&view, 10, 20, &gx, &gy) && gx == 400 && gy == 300);
    assert(d2r_host_map_pointer(&view, 409, 319, &gx, &gy) && gx == 799 && gy == 599);
    assert(d2r_host_map_pointer(&view, 10 + 150, 20 + 40, &gx, &gy) && gx == 550 && gy == 340);
    capture(video, surface, path);
    assert(pixel(10 + 5, 20 + 150) == 1 && pixel(10 + 200, 20 + 5) == 1);    /* the strips */
    assert(pixel(10 + 30, 20 + 30) == 2 && pixel(10 + 398, 20 + 298) == 2);  /* the marked part */
    assert(pixel(9, 170) == 0 && pixel(410, 170) == 0 && pixel(200, 19) == 0 && pixel(200, 320) == 0);
    /* The same quarter two and a half times larger. */
    d2r_sdl_video_set_content_rect(video, 0, 0, 1000, 750);
    d2r_sdl_video_get_view(video, &view);
    assert(view.dst_x == -1000 && view.dst_y == -750 && view.dst_w == 2000 && view.dst_h == 1500);
    assert(d2r_host_map_pointer(&view, 0, 0, &gx, &gy) && gx == 400 && gy == 300);
    assert(d2r_host_map_pointer(&view, 500, 400, &gx, &gy) && gx == 600 && gy == 460);
    capture(video, surface, path);
    assert(pixel(20, 400) == 1 && pixel(500, 20) == 1);          /* 20 game px are 50 here */
    assert(pixel(60, 400) == 2 && pixel(500, 60) == 2 && pixel(998, 748) == 2);
    assert(pixel(500, 752) == 0);
    /* A panel's half (2:3) in an upright rectangle of that shape. */
    d2r_sdl_video_set_content_rect(video, 0, 0, 800, 1200);
    d2r_sdl_video_set_source_rect(video, 400, 0, 400, 600);
    d2r_sdl_video_get_view(video, &view);
    assert(view.dst_x == -800 && view.dst_y == 0 && view.dst_w == 1600 && view.dst_h == 1200);
    capture(video, surface, path);
    assert(pixel(400, 300) == 1 && pixel(400, 1000) == 2 && pixel(20, 1000) == 1 && pixel(400, 1201) == 0);
    /* A part that is not inside the image, or is all of it, shows everything. */
    d2r_sdl_video_set_content_rect(video, 118, 40, 400, 300);
    d2r_sdl_video_set_source_rect(video, 600, 0, 400, 600);
    expect_view(video, 118, 40, 400, 300);
    capture(video, surface, path);
    expect_image(118, 40, 400, 300);
    d2r_sdl_video_set_source_rect(video, -1, 0, 400, 600);
    expect_view(video, 118, 40, 400, 300);
    d2r_sdl_video_set_source_rect(video, 0, 0, GAME_W, GAME_H);
    expect_view(video, 118, 40, 400, 300);
    /* Zoom needs a rectangle to fill: without one, the letterbox as ever. */
    d2r_sdl_video_set_source_rect(video, 400, 300, 400, 300);
    d2r_sdl_video_set_content_rect(video, 0, 0, 0, 0);
    expect_view(video, 100, 400, 800, 600);
    capture(video, surface, path);
    expect_image(100, 400, 800, 600);
    /* And an empty part is "all of it" again. */
    d2r_sdl_video_set_content_rect(video, 118, 40, 400, 300);
    d2r_sdl_video_set_source_rect(video, 400, 300, 0, 300);
    expect_view(video, 118, 40, 400, 300);

    /* ---- the overlay hook: drawn on every frame, after the picture ---- */
    int count = 0;
    SDL_Window **windows = SDL_GetWindows(&count);
    assert(windows && count == 1);
    SDL_Renderer *renderer = SDL_GetRenderer(windows[0]);
    SDL_free(windows);
    assert(renderer);
    d2r_sdl_video_set_content_rect(video, 0, 0, 400, 300);    /* the square lies on the picture */
    d2r_sdl_video_set_overlay(video, draw_overlay, renderer);
    capture(video, surface, path);
    assert(overlays == 1);
    assert(pixel(10, 10) == 3 && pixel(4, 4) == 3 && pixel(15, 15) == 3);
    assert(pixel(2, 2) == 1 && pixel(17, 17) == 1 && pixel(200, 150) == 1);
    /* Shown again without the game drawing: the same frame, controls and all. */
    assert(d2r_sdl_video_redraw(video) && overlays == 2);
    assert(d2r_sdl_video_save_screenshot(video, path));
    remove(path);
    d2r_sdl_video_set_overlay(video, NULL, NULL);
    capture(video, surface, path);
    assert(overlays == 2 && pixel(10, 10) == 1);
    assert(d2r_sdl_video_redraw(video) && overlays == 2);

    /* The surface gone: nothing to size or to show again. */
    free(shot);
    backend->destroy_surface(backend->ctx, surface);
    assert(!d2r_sdl_video_frame_size(video, &frame_w, &frame_h) && !frame_w && !frame_h);
    assert(!d2r_sdl_video_redraw(video));
    d2r_sdl_video_destroy(video);
    puts("apple image rect: PASS (default letterbox, exact fill at two scales and of every rounded "
         "4:3 rectangle up to 1400, centred fit, reset; a part of the image at life size, enlarged "
         "and as a panel's half, refused parts; frame size; overlay drawn on presents and redraws; "
         "view, pointer mapping and pixels agree)");
    return 0;
}
