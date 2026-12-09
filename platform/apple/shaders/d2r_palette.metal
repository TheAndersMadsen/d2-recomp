// d2r_palette.metal — d2-recomp palette & Mode A/B Metal shaders

#include <metal_stdlib>
using namespace metal;

struct D2RPresentUniforms {
    float4 uv_rect;   // (x0, y0, width, height) in logical normalized [0,1]
    float2 tex_size;  // source texture width, height
    float2 dst_size;  // destination viewport width, height (pixels)
    uint   bottom_up; // non-zero: flip Y during sampling
    uint   _pad0;
    uint   _pad1;
    uint   _pad2;
};

struct D2RVertexOut {
    float4 position [[position]];
    float2 uv;
};

vertex D2RVertexOut d2r_vertex(uint vid [[vertex_id]],
                               constant D2RPresentUniforms &u [[buffer(0)]])
{
    float2 xy = float2((vid << 1u) & 2u, vid & 2u);
    D2RVertexOut v;
    v.position = float4(xy * 2.0 - 1.0, 0.0, 1.0);
    float u_x = u.uv_rect.x + xy.x * u.uv_rect.z;
    float v_top = 1.0 - xy.y;
    float v_crop = u.uv_rect.y + v_top * u.uv_rect.w;
    float v_y = (u.bottom_up != 0u) ? (1.0 - v_crop) : v_crop;
    v.uv = float2(u_x, v_y);
    return v;
}

fragment float4 d2r_fragment_palette_nearest(D2RVertexOut in [[stage_in]],
                                             texture2d<uint>  index_tex   [[texture(0)]],
                                             texture2d<float> palette_tex [[texture(1)]])
{
    uint2 size = uint2(index_tex.get_width(), index_tex.get_height());
    uint2 texel = min(uint2(clamp(in.uv, 0.0, 1.0) * float2(size)), size - 1u);
    uint index = index_tex.read(texel).r;
    return palette_tex.read(uint2(index, 0u));
}

fragment float4 d2r_fragment_palette_linear(D2RVertexOut in [[stage_in]],
                                            texture2d<uint>  index_tex   [[texture(0)]],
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

// Sharp pixel-art filter: keeps texel centers razor crisp and blends ONLY
// across single physical pixel edges after palette color lookup.
fragment float4 d2r_fragment_palette_pixelart(D2RVertexOut in [[stage_in]],
                                              constant D2RPresentUniforms &u [[buffer(0)]],
                                              texture2d<uint>  index_tex   [[texture(0)]],
                                              texture2d<float> palette_tex [[texture(1)]])
{
    int2 dims = int2(index_tex.get_width(), index_tex.get_height());
    int2 last = dims - 1;
    float2 texel = clamp(in.uv, 0.0, 1.0) * float2(dims);
    float2 p = texel - 0.5;
    int2 base = int2(floor(p));
    float2 f = fract(p);
    float2 fw = clamp((u.uv_rect.zw * float2(dims)) / max(u.dst_size, 1.0), 1e-4, 1.0);
    float2 w = clamp((f - 0.5) / fw + 0.5, 0.0, 1.0);

    uint2 p00 = uint2(clamp(base, int2(0), last));
    uint2 p10 = uint2(clamp(base + int2(1, 0), int2(0), last));
    uint2 p01 = uint2(clamp(base + int2(0, 1), int2(0), last));
    uint2 p11 = uint2(clamp(base + int2(1, 1), int2(0), last));
    float4 c00 = palette_tex.read(uint2(index_tex.read(p00).r, 0u));
    float4 c10 = palette_tex.read(uint2(index_tex.read(p10).r, 0u));
    float4 c01 = palette_tex.read(uint2(index_tex.read(p01).r, 0u));
    float4 c11 = palette_tex.read(uint2(index_tex.read(p11).r, 0u));
    return mix(mix(c00, c10, w.x), mix(c01, c11, w.x), w.y);
}

fragment float4 d2r_fragment_rgba32(D2RVertexOut in [[stage_in]],
                                    texture2d<float> rgba_tex [[texture(0)]])
{
    constexpr sampler s(coord::normalized, filter::linear, address::clamp_to_edge);
    return rgba_tex.sample(s, clamp(in.uv, 0.0, 1.0));
}
