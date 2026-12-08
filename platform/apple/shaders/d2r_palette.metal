// d2r_palette.metal — d2-recomp palette pipeline (Metal Shading Language)
//
// Diablo II renders in software into an 8-bit palettized framebuffer. On
// Metal that maps to (docs/research/apple-targets.md §2.3):
//
//   texture 0 — index texture: framebuffer-sized (640x480 / 800x600), one
//               byte per pixel = palette index. Uploaded with dirty-rect
//               replaceRegion() from the recompiled software renderer.
//   texture 1 — palette texture: 256x1 RGBA8. Re-uploaded when the game
//               animates palettes (fire, menus) — a 1 KB upload per frame.
//
// The fragment shaders below do the classic two-step lookup:
// index byte -> palette row -> RGBA8 on screen.
//
// STATUS: MSL compilation and GPU output await Apple tools. CMake builds a
// named d2r_palette.metallib; the current synthetic shell uses SDL's renderer.

#include <metal_stdlib>
using namespace metal;

// ---------------------------------------------------------------------------
// Vertex: pass-through full-screen quad (as one triangle, no vertex buffer).
//
// Three vertices at clip-space (-1,-1), (3,-1), (-1,3) cover the whole
// viewport, so the shell draws a single triangle with vid [[vertex_id]] and
// no MTLBuffer at all. D2's framebuffer is top-left-origin while Metal clip
// space is bottom-left-origin, hence the V flip.
// ---------------------------------------------------------------------------
struct D2RVertexOut {
    float4 position [[position]];
    float2 uv;
};

vertex D2RVertexOut d2r_vertex(uint vid [[vertex_id]])
{
    // xy = (0,0), (2,0), (0,2) for vid 0,1,2.
    float2 xy = float2((vid << 1u) & 2u, vid & 2u);

    D2RVertexOut v;
    v.position = float4(xy * 2.0 - 1.0, 0.0, 1.0); // covers [-1,3]^2 ⊇ viewport
    // The oversized triangle has UVs (0,1), (2,1), (0,-1). Interpolating
    // across the visible [-1,1] viewport then covers the full [0,1] image.
    v.uv       = float2(xy.x, 1.0 - xy.y);
    return v;
}

// ---------------------------------------------------------------------------
// Fragment, variant 1 — exact/nearest (default).
//
// For the native-res path and integer upscaling (640x480 -> 2x/3x, research
// §2.4). Uses texture.read() on an R8Uint texture — exact indices, zero
// filtering anywhere.
// ---------------------------------------------------------------------------
fragment float4 d2r_fragment_palette_nearest(D2RVertexOut in [[stage_in]],
                                             texture2d<uint>  index_tex   [[texture(0)]],
                                             texture2d<float> palette_tex [[texture(1)]])
{
    uint2 size = uint2(index_tex.get_width(), index_tex.get_height());
    // Pixel centers at (x+0.5)/size must resolve to x, not x+1.
    uint2 texel = min(uint2(clamp(in.uv, 0.0, 1.0) * float2(size)), size - 1u);

    uint index = index_tex.read(texel).r;          // palette index, 0..255
    return palette_tex.read(uint2(index, 0u));     // RGBA8 out
}

// ---------------------------------------------------------------------------
// Fragment, variant 2 — scaled/linear (optional "smooth" mode).
//
// Both variants use R8Uint indices + a 256x1 RGBA8Unorm palette. Resolve
// four neighboring indices into colors BEFORE interpolating: interpolating
// indices would select unrelated palette entries. No sampler/buffer binding.
// ---------------------------------------------------------------------------
fragment float4 d2r_fragment_palette_linear(D2RVertexOut in [[stage_in]],
                                            texture2d<uint> index_tex   [[texture(0)]],
                                            texture2d<float> palette_tex [[texture(1)]])
{
    int2 last = int2(index_tex.get_width(), index_tex.get_height()) - 1;
    float2 p = clamp(in.uv, 0.0, 1.0) * float2(last + 1) - 0.5;
    int2 base = int2(floor(p));
    float2 weight = fract(p);
    uint2 p00 = uint2(clamp(base, int2(0), last));
    uint2 p10 = uint2(clamp(base + int2(1, 0), int2(0), last));
    uint2 p01 = uint2(clamp(base + int2(0, 1), int2(0), last));
    uint2 p11 = uint2(clamp(base + int2(1, 1), int2(0), last));
    float4 c00 = palette_tex.read(uint2(index_tex.read(p00).r, 0u));
    float4 c10 = palette_tex.read(uint2(index_tex.read(p10).r, 0u));
    float4 c01 = palette_tex.read(uint2(index_tex.read(p01).r, 0u));
    float4 c11 = palette_tex.read(uint2(index_tex.read(p11).r, 0u));
    return mix(mix(c00, c10, weight.x), mix(c01, c11, weight.x), weight.y);
}
