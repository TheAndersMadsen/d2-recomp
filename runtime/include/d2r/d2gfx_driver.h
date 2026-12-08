/* d2r/d2gfx_driver.h — native D2Gfx render driver for the lifted Game.exe.
 *
 * D2Gfx keeps one pointer to the active render-driver table at 0x7C0D48:
 * 54 __fastcall entry points chosen at D2Gfx init (0x4F2870) from the
 * per-video-mode table at 0x72C0D0. The four shipped backends (GDI,
 * DirectDraw, Glide, Direct3D) all implement that same table; see
 * docs/reversing/VIDEO_SEAM.md and metadata/video/driver_table.toml for the
 * per-slot ABI.
 *
 * This module is a fifth backend, written natively:
 *
 *   * every slot is a native function bound to a guest address inside the
 *     driver region (D2R_D2GFX_CODE_VA + 16*slot). The addresses are merged
 *     into the dispatcher's target table, so the game's existing
 *     `call [[0x7C0D48]+N]` sites reach them through d2r_dispatch exactly
 *     as they reach lifted code. Each native reads ECX/EDX and the stack
 *     like the original callee, writes EAX and returns with `ret imm16`
 *     semantics (callee pops);
 *   * the framebuffer is an 8-bit indexed surface in guest memory
 *     (D2R_D2GFX_FB_VA), so lifted D2CMP blitters and D2Gfx's software
 *     tile renderer — which the original software backends also call —
 *     draw into it directly;
 *   * present (slot 8) converts it through the current palette with the
 *     Mode A pipeline (palette.c) and drives a d2r_video_backend (the SDL3
 *     host backend or the headless mock);
 *   * d2r_d2gfx_install writes the native table into guest memory and
 *     points the selected video-mode entries of 0x72C0D0 at it, so D2Gfx
 *     init itself picks the native driver.
 *
 * Threading: like the original drivers, the slots run on the guest thread
 * that owns D2Gfx; the module keeps one process-wide driver state. Install,
 * uninstall and set_backend require guest quiescence.
 */
#ifndef D2R_D2GFX_DRIVER_H
#define D2R_D2GFX_DRIVER_H

#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/video_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- recovered facts (1.14b Game.exe) ------------------------------------- */

#define D2R_D2GFX_SLOT_COUNT     54u
#define D2R_D2GFX_ACTIVE_PTR     0x007C0D48u /* active driver table pointer */
#define D2R_D2GFX_MODE_TABLE     0x0072C0D0u /* dword[8]: mode -> table     */
#define D2R_D2GFX_MODE_COUNT     8u
#define D2R_D2GFX_GDI_TABLE      0x00747E00u /* mode 1 (-w)                 */
#define D2R_D2GFX_INIT_FN        0x004F2870u /* D2Gfx init / selector       */

/* Lifted guest functions the cel/tile slots call (stdcall), and the
 * offset of the cel's frame handle that the D2CMP getters take. */
#define D2R_D2GFX_D2CMP_TILE_CHECK  0x005FD120u
#define D2R_D2GFX_D2CMP_CEL_CHECK   0x005FF440u
#define D2R_D2GFX_D2CMP_CEL_WIDTH   0x00600AC0u
#define D2R_D2GFX_D2CMP_CEL_HEIGHT  0x00600AF0u
#define D2R_D2GFX_D2CMP_CEL_XOFF    0x00600B20u
#define D2R_D2GFX_D2CMP_CEL_YOFF    0x00600B50u
#define D2R_D2GFX_D2CMP_BLIT        0x00600670u /* 11 args */
#define D2R_D2GFX_D2CMP_BLIT_CROP   0x00600820u /* 13 args */
#define D2R_D2GFX_D2CMP_BLIT_SHADOW 0x00600920u /* 10 args */
#define D2R_D2GFX_PANEL_BLIT        0x00607D60u /*  2 args */
#define D2R_D2GFX_CEL_FRAME_OFF     0x3Cu /* cel context: current cell */

#define D2R_D2GFX_SHIFT_DWORDS      0x48u  /* slot 29 table size        */
#define D2R_D2GFX_PANEL_ROWS        47u    /* rows kept by clears        */

/* ---- native driver region (free-arena gap below the system region) ------- */

#define D2R_D2GFX_REGION       0x7F800000u
#define D2R_D2GFX_REGION_SIZE  0x00120000u
#define D2R_D2GFX_TABLE_VA     (D2R_D2GFX_REGION + 0x0000u) /* 54 dwords   */
#define D2R_D2GFX_CODE_VA      (D2R_D2GFX_REGION + 0x1000u) /* entry VAs   */
#define D2R_D2GFX_CODE_STRIDE  16u
#define D2R_D2GFX_SCRATCH_VA   (D2R_D2GFX_REGION + 0x2000u) /* call temps  */
#define D2R_D2GFX_FB_VA        (D2R_D2GFX_REGION + 0x10000u)
#define D2R_D2GFX_FB_MAX       0x00100000u /* >= 1344*700 */

static inline uint32_t d2r_d2gfx_native_va(uint32_t slot) {
    return D2R_D2GFX_CODE_VA + D2R_D2GFX_CODE_STRIDE * slot;
}

/* ---- per-slot ABI (mirrors metadata/video/driver_table.toml) -------------- */

typedef struct d2r_d2gfx_slot_abi {
    const char *name;
    uint8_t     stack_dwords; /* callee pops 4*stack_dwords bytes */
    uint8_t     returns;      /* 1 = meaningful EAX               */
} d2r_d2gfx_slot_abi;

const d2r_d2gfx_slot_abi *d2r_d2gfx_slot_info(uint32_t slot);

/* ---- install --------------------------------------------------------------- */

/* Video modes (D2MOO DisplayType): 1 GDI, 3 DirectDraw, 4 Glide, 5 OpenGL
 * (compiled out: entry 0x72C0E4 is NULL), 6 Direct3D. The game's selector
 * (0x401630) only produces 1 (-w), 3, 4 (-3dfx) and 6 (-d3d). Default:
 * the free OpenGL entry (prior-art install point) plus GDI, which is the
 * one `-w` reaches without patching lifted code. */
#define D2R_D2GFX_MODE_BIT(m)     (1u << (m))
#define D2R_D2GFX_MODES_DEFAULT   (D2R_D2GFX_MODE_BIT(1) | D2R_D2GFX_MODE_BIT(5))
#define D2R_D2GFX_MODES_ALL       0xFEu  /* every mode the selector accepts */

/* Requires the PE image loaded (0x72C0D0 is in .data) and the dispatcher
 * initialised; call before guest code reaches D2Gfx init. Maps the driver
 * region, writes the 54-entry native table at D2R_D2GFX_TABLE_VA, merges
 * the native entry points with `game_targets` (sorted, as passed to
 * d2r_dispatch_init) into a module-owned table installed with
 * d2r_set_targets, and replaces [0x72C0D0 + 4*m] for every m in mode_mask
 * (originally NULL entries included). Resets the driver state. Returns the
 * number of mode entries patched, or -1 (region unavailable, image not
 * loaded, allocation failure); on -1 nothing in guest memory or the target
 * table has been changed. Reinstalling is allowed. */
int d2r_d2gfx_install(d2r_memory *mem, const d2r_target *game_targets,
                      uint32_t game_count, uint32_t mode_mask);

/* Restore the original mode entries and the game target table given to
 * install; frees the merged table. The region stays mapped. */
void d2r_d2gfx_uninstall(d2r_memory *mem);

/* Backend for present (slot 8). NULL = frames are converted but not shown.
 * The previous backend's surface is destroyed through that backend.
 * create_surface must return a positive handle, or <= 0 on failure.
 * Slot 8 returns 0 for missing framebuffer, conversion allocation failure,
 * or backend surface allocation failure; failed allocation is retryable.
 * Success means conversion in NULL-backend mode or submission to all backend
 * hooks. The void upload/present hooks cannot acknowledge downstream failure. */
void d2r_d2gfx_set_backend(d2r_video_backend *vb);

/* ---- introspection (tests, diagnostics) ----------------------------------- */

typedef struct d2r_d2gfx_info {
    int         installed;
    uint32_t    patched_modes;  /* bit m = entry m points at the native table */
    uint32_t    hwnd;
    uint32_t    caps;           /* slot 1 ECX                                  */
    uint32_t    callbacks;      /* slot 1 EDX                                  */
    uint32_t    res_code;
    uint32_t    width, height;  /* 0 while no surface                          */
    uint32_t    fb_va;          /* 0 while no surface                          */
    int         minimized;
    int         in_scene;
    uint32_t    gamma, contrast;
    uint32_t    frames;         /* begin_scene calls that started a frame      */
    uint32_t    presents;       /* successful conversion (NULL backend) or submission */
    uint32_t    debug_texts;
    int         shift_loaded;
    uint32_t    shift[D2R_D2GFX_SHIFT_DWORDS];
    d2r_palette palette;        /* 0xAABBGGRR, alpha 0xFF                       */
    uint32_t    slot_calls[D2R_D2GFX_SLOT_COUNT];
} d2r_d2gfx_info;

void d2r_d2gfx_get_info(d2r_d2gfx_info *out);

/* The native body of a slot (also reachable through d2r_dispatch at
 * d2r_d2gfx_native_va(slot) once installed); NULL for slot >= 54. */
d2r_fn d2r_d2gfx_slot_fn(uint32_t slot);

#ifdef __cplusplus
}
#endif
#endif /* D2R_D2GFX_DRIVER_H */
