#include "apple_controls.h"
#include <math.h>
#include <string.h>

static const uint32_t keys[D2R_APPLE_ACTION_COUNT] = {
    0, 0, D2R_VK_SHIFT, '1', '2', '3', '4',
    D2R_VK_F1, D2R_VK_F1 + 1, D2R_VK_F1 + 2, D2R_VK_F1 + 3,
    D2R_VK_ESCAPE, D2R_VK_RETURN, D2R_VK_TAB, 'I',
    D2R_VK_MENU, 'C', 'T', 'Q', 'W', 'R', 0,
    D2R_VK_F1 + 4, D2R_VK_F1 + 5, D2R_VK_F1 + 6, D2R_VK_F1 + 7,
    D2R_VK_UP, D2R_VK_DOWN, D2R_VK_SPACE
};
/* What the two mouse buttons should be right now. The primary contact's left
 * press yields to a second contact (right button at the same spot), to a
 * right button held by another source (aim a held Cast) and to HOVER. */
static uint32_t buttons_now(const d2r_apple_controls *c) {
    const uint32_t touch = 1u << D2R_APPLE_SOURCE_TOUCH;
    uint32_t left = c->held[D2R_APPLE_LEFT], right = c->held[D2R_APPLE_RIGHT];
    int second = c->finger_active && c->finger2_active;
    if (second || c->held[D2R_APPLE_HOVER] || (right & ~touch)) left &= ~touch;
    return (left ? D2R_MK_LBUTTON : 0) | ((right || second) ? D2R_MK_RBUTTON : 0);
}
void d2r_apple_controls_init(d2r_apple_controls *c, const d2r_apple_control_sink *sink) {
    memset(c, 0, sizeof *c);
    if (sink) c->sink = *sink;
}
void d2r_apple_controls_flush(d2r_apple_controls *c) {
    for (int i = D2R_APPLE_SHIFT; i < D2R_APPLE_ACTION_COUNT; ++i) {
        int down = c->held[i] != 0;
        if (!keys[i]) continue; /* state-only action (HOVER) */
        if (down != c->sent[i] && c->sink.key && c->sink.key(c->sink.user, keys[i], down))
            c->sent[i] = (uint8_t)down;
    }
    /* A target change goes out before the click that relies on it; while the
     * sink cannot take it, the pointer waits behind it. */
    if (c->target_dirty) {
        if (c->sink.target && !c->sink.target(c->sink.user, c->target[0], c->target[1])) return;
        c->target_dirty = 0;
    }
    uint32_t buttons = buttons_now(c);
    if ((c->pointer_dirty || c->x != c->sent_x || c->y != c->sent_y ||
         buttons != c->sent_buttons) && c->sink.pointer &&
        c->sink.pointer(c->sink.user, c->x, c->y, buttons)) {
        c->sent_x = c->x; c->sent_y = c->y;
        c->sent_buttons = buttons; c->pointer_dirty = 0;
    }
}
void d2r_apple_controls_view(d2r_apple_controls *c, const d2r_host_view *view) {
    /* Bound dimensions to exact float integers and the host surface limit. */
    if (!view || view->dst_w <= 0 || view->dst_h <= 0 || view->game_w <= 0 || view->game_h <= 0 ||
        view->game_w > 16384 || view->game_h > 16384) return;
    if (!c->view.game_w) { c->cursor_x = (float)view->game_w / 2; c->cursor_y = (float)view->game_h / 2; }
    c->view = *view;
    if (c->cursor_x >= (float)view->game_w) c->cursor_x = (float)view->game_w - 1;
    if (c->cursor_y >= (float)view->game_h) c->cursor_y = (float)view->game_h - 1;
    c->x = (int)c->cursor_x; c->y = (int)c->cursor_y;
    if (!c->pointer_dirty && !buttons_now(c)) {
        c->sent_x = c->x; c->sent_y = c->y;
    }
}
void d2r_apple_controls_action(d2r_apple_controls *c, d2r_apple_action action,
                              unsigned source, int down) {
    if (action < 0 || action >= D2R_APPLE_ACTION_COUNT || source >= 32) return;
    if (down) c->held[action] |= 1u << source;
    else c->held[action] &= ~(1u << source);
    d2r_apple_controls_flush(c);
}
void d2r_apple_controls_touch(d2r_apple_controls *c, int64_t finger, int phase,
                             int wx, int wy) {
    if (c->view.game_w <= 0) return;
    int x = 0, y = 0;
    int inside = d2r_host_map_pointer(&c->view, wx, wy, &x, &y);
    if (phase > 0) {
        if (c->finger_active) {
            /* Second contact on the image: right button where the primary
             * contact points. Further contacts are ignored. */
            if (inside && !c->finger2_active && finger != c->finger) {
                c->finger2_active = 1; c->finger2 = finger;
                d2r_apple_controls_flush(c);
            }
            return;
        }
        if (!inside) return;
        c->finger_active = 1; c->finger = finger;
    } else if (c->finger_active && c->finger2_active && c->finger2 == finger) {
        if (phase < 0) { c->finger2_active = 0; d2r_apple_controls_flush(c); }
        return;
    } else if (!c->finger_active || c->finger != finger) return;
    c->x = x; c->y = y;
    c->cursor_x = (float)x; c->cursor_y = (float)y;
    c->pointer_dirty = 1;
    if (phase < 0) c->finger_active = c->finger2_active = 0;
    d2r_apple_controls_action(c, D2R_APPLE_LEFT, D2R_APPLE_SOURCE_TOUCH, phase >= 0);
}
void d2r_apple_controls_pointer(d2r_apple_controls *c, int x, int y) {
    if (c->view.game_w <= 0) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > c->view.game_w - 1) x = c->view.game_w - 1;
    if (y > c->view.game_h - 1) y = c->view.game_h - 1;
    c->x = x; c->y = y;
    c->cursor_x = (float)x; c->cursor_y = (float)y;
    c->pointer_dirty = 1;
    d2r_apple_controls_flush(c);
}
void d2r_apple_controls_target(d2r_apple_controls *c, uint32_t word0, uint32_t word1) {
    if (c->target[0] != word0 || c->target[1] != word1) {
        c->target[0] = word0; c->target[1] = word1;
        c->target_dirty = 1;
    }
    d2r_apple_controls_flush(c);
}
static float axis(float value) {
    if (!isfinite(value)) return 0;
    if (value < -1) value = -1;
    if (value > 1) value = 1;
    if (value > 0.18f) return (value - 0.18f) / 0.82f;
    if (value < -0.18f) return (value + 0.18f) / 0.82f;
    return 0;
}
void d2r_apple_controls_stick(d2r_apple_controls *c, float x, float y, float dt) {
    if (c->view.game_w <= 0 || !isfinite(dt) || dt <= 0) return;
    if (dt > 0.05f) dt = 0.05f;
    c->cursor_x += axis(x) * 550.0f * dt;
    c->cursor_y += axis(y) * 550.0f * dt;
    if (c->cursor_x < 0) c->cursor_x = 0;
    if (c->cursor_y < 0) c->cursor_y = 0;
    if (c->cursor_x > (float)c->view.game_w - 1) c->cursor_x = (float)c->view.game_w - 1;
    if (c->cursor_y > (float)c->view.game_h - 1) c->cursor_y = (float)c->view.game_h - 1;
    c->x = (int)c->cursor_x; c->y = (int)c->cursor_y;
    c->pointer_dirty = 1;
    d2r_apple_controls_flush(c);
}
void d2r_apple_controls_keyboard(d2r_apple_controls *c, int visible) {
    visible = !!visible;
    if (visible == c->keyboard) return;
    c->keyboard = visible;
    if (c->sink.keyboard) c->sink.keyboard(c->sink.user, visible);
}
void d2r_apple_controls_release(d2r_apple_controls *c, unsigned source) {
    if (source >= 32) return;
    for (int i = 0; i < D2R_APPLE_ACTION_COUNT; ++i) c->held[i] &= ~(1u << source);
    if (source == D2R_APPLE_SOURCE_TOUCH) c->finger_active = c->finger2_active = 0;
    d2r_apple_controls_flush(c);
}
void d2r_apple_controls_cancel(d2r_apple_controls *c) {
    ++c->cancels;
    memset(c->held, 0, sizeof c->held);
    c->finger_active = c->finger2_active = 0;
    if (c->target[0] || c->target[1]) {
        c->target[0] = c->target[1] = 0;
        c->target_dirty = 1;
    }
    d2r_apple_controls_keyboard(c, 0);
    d2r_apple_controls_flush(c);
}
