// d2r_palette.metal — d2-recomp native Metal Mode A/B + MetalFX + EDR shader suite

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

struct D2RDecodeUniforms {
    uint4 src_rect;           // (x, y, w, h) source crop in game pixels
    uint2 tex_size;           // full source surface size (w, h)
    uint  bottom_up;          // non-zero: flip Y when reading source texture
    uint  enable_deband;      // non-zero: edge-preserving shadow deband
    float deband_threshold;   // max linear channel delta treated as smooth band
    float emissive_threshold; // chroma-weighted luminance threshold for bloom/EDR
    float gamma_exp;          // optional normalized gamma exponent (1.0 = neutral)
    uint  use_gamma_lut;      // non-zero: sample 256-entry RGB gamma/contrast LUT
};

struct D2RBloomUniforms {
    float2 inv_src_size;
    float  radius;
    float  intensity;
};

struct D2RCompositeUniforms {
    float4 uv_rect;           // clipped crop inside [0,1] for current pass
    float2 src_size;          // logical source crop dimensions
    float2 dst_size;          // destination viewport size (pixels)
    uint   bottom_up;
    uint   mode;              // 0=classic, 1=enhanced, 2=pixelart, 3=crt
    uint   use_upscaled_tex;  // non-zero: sample texture(0) already at dst resolution
    uint   output_linear;     // non-zero: Extended Linear sRGB (RGBA16Float)
    float  edr_headroom;      // display maximumEDR headroom (>= 1.0)
    float  bloom_strength;    // additive emissive bloom weight
    float  sharpen_strength;  // RCAS micro-contrast strength
    float  vignette_strength; // subtle corner vignette weight
    float  time_sec;
    uint   frame_index;
    uint   _pad0;
    uint   _pad1;
};

struct D2RVertexOut {
    float4 position [[position]];
    float2 uv;
};

static inline float3 d2r_srgb_to_linear(float3 c) {
    float3 lo = c / 12.92f;
    float3 hi = pow(max((c + 0.055f) / 1.055f, 0.0f), float3(2.4f));
    return select(hi, lo, c <= 0.04045f);
}

static inline float3 d2r_linear_to_srgb(float3 c) {
    c = max(c, 0.0f);
    float3 lo = c * 12.92f;
    float3 hi = 1.055f * pow(c, float3(1.0f / 2.4f)) - 0.055f;
    return select(hi, lo, c <= 0.0031308f);
}

static inline float d2r_luma(float3 c) {
    return dot(c, float3(0.2126f, 0.7152f, 0.0722f));
}

static inline float d2r_max3(float3 c) {
    return max(c.r, max(c.g, c.b));
}

static inline float d2r_min3(float3 c) {
    return min(c.r, min(c.g, c.b));
}

static inline float d2r_emissive_weight(float3 lin, float threshold) {
    float mx = d2r_max3(lin);
    float mn = d2r_min3(lin);
    float sat = (mx > 1e-4f) ? ((mx - mn) / mx) : 0.0f;
    // Neutral white text/parchment has low saturation and receives minimal weight;
    // fire, torches, portals, lightning, orbs and spells have strong saturated emission.
    float score = mx * mix(0.16f, 1.35f, smoothstep(0.16f, 0.60f, sat));
    return smoothstep(threshold, threshold + 0.36f, score);
}

static inline uint2 d2r_clamp_src(int2 p, uint4 rect, uint2 tex_size) {
    int2 lo = int2(rect.xy);
    int2 hi = min(int2(rect.xy + rect.zw), int2(tex_size)) - 1;
    hi = max(hi, lo);
    return uint2(clamp(p, lo, hi));
}

static inline uint2 d2r_src_coord(int2 local_xy, constant D2RDecodeUniforms &u) {
    int sx = int(u.src_rect.x) + local_xy.x;
    int sy = int(u.src_rect.y) + local_xy.y;
    int y = (u.bottom_up != 0u) ? (int(u.tex_size.y) - 1 - sy) : sy;
    int2 lo_raw = int2(0);
    int2 hi_raw = max(int2(u.tex_size) - 1, int2(0));
    if (u.bottom_up != 0u) {
        int y_min = max(int(u.tex_size.y) - int(u.src_rect.y + u.src_rect.w), 0);
        int y_max = max(int(u.tex_size.y) - 1 - int(u.src_rect.y), y_min);
        return uint2(
            uint(clamp(sx, int(u.src_rect.x), min(int(u.src_rect.x + u.src_rect.w), int(u.tex_size.x)) - 1)),
            uint(clamp(y, y_min, y_max))
        );
    }
    uint2 clamped = d2r_clamp_src(int2(sx, sy), u.src_rect, u.tex_size);
    return uint2(clamp(int2(clamped), lo_raw, hi_raw));
}

static inline float d2r_ign(float2 pos) {
    return fract(52.9829189f * fract(dot(pos, float2(0.06711056f, 0.00583715f))));
}

// -----------------------------------------------------------------------------
// Legacy / Classic single-pass shaders (preserved intact for Classic & fallback)
// -----------------------------------------------------------------------------

vertex D2RVertexOut d2r_vertex(uint vid [[vertex_id]],
                               constant D2RPresentUniforms &u [[buffer(0)]])
{
    float2 xy = float2((vid << 1u) & 2u, vid & 2u);
    D2RVertexOut v;
    v.position = float4(xy * 2.0f - 1.0f, 0.0f, 1.0f);
    float u_x = u.uv_rect.x + xy.x * u.uv_rect.z;
    float v_top = 1.0f - xy.y;
    float v_crop = u.uv_rect.y + v_top * u.uv_rect.w;
    float v_y = (u.bottom_up != 0u) ? (1.0f - v_crop) : v_crop;
    v.uv = float2(u_x, v_y);
    return v;
}

fragment float4 d2r_fragment_palette_nearest(D2RVertexOut in [[stage_in]],
                                             texture2d<uint>  index_tex   [[texture(0)]],
                                             texture2d<float> palette_tex [[texture(1)]])
{
    uint2 size = uint2(index_tex.get_width(), index_tex.get_height());
    uint2 texel = min(uint2(clamp(in.uv, 0.0f, 1.0f) * float2(size)), size - 1u);
    uint index = index_tex.read(texel).r;
    return palette_tex.read(uint2(index, 0u));
}

fragment float4 d2r_fragment_palette_linear(D2RVertexOut in [[stage_in]],
                                            texture2d<uint>  index_tex   [[texture(0)]],
                                            texture2d<float> palette_tex [[texture(1)]])
{
    int2 last = int2(index_tex.get_width(), index_tex.get_height()) - 1;
    float2 p = clamp(in.uv, 0.0f, 1.0f) * float2(last + 1) - 0.5f;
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

fragment float4 d2r_fragment_palette_pixelart(D2RVertexOut in [[stage_in]],
                                              constant D2RPresentUniforms &u [[buffer(0)]],
                                              texture2d<uint>  index_tex   [[texture(0)]],
                                              texture2d<float> palette_tex [[texture(1)]])
{
    int2 dims = int2(index_tex.get_width(), index_tex.get_height());
    int2 last = dims - 1;
    float2 texel = clamp(in.uv, 0.0f, 1.0f) * float2(dims);
    float2 p = texel - 0.5f;
    int2 base = int2(floor(p));
    float2 f = fract(p);
    float2 fw = clamp((u.uv_rect.zw * float2(dims)) / max(u.dst_size, 1.0f), 1e-4f, 1.0f);
    float2 w = clamp((f - 0.5f) / fw + 0.5f, 0.0f, 1.0f);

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
    return rgba_tex.sample(s, clamp(in.uv, 0.0f, 1.0f));
}

// -----------------------------------------------------------------------------
// Pass 1: Palette Decode -> Linear RGBA16Float + Dark Debanding + Emissive Mask
// -----------------------------------------------------------------------------

kernel void d2r_kernel_decode_palette(
    texture2d<uint,  access::read>  index_tex   [[texture(0)]],
    texture2d<float, access::read>  palette_tex [[texture(1)]],
    texture2d<float, access::write> out_tex     [[texture(2)]],
    constant D2RDecodeUniforms      &u          [[buffer(0)]],
    uint2                           gid         [[thread_position_in_grid]])
{
    if (gid.x >= u.src_rect.z || gid.y >= u.src_rect.w) return;

    int2 lc = int2(gid);
    float3 c = d2r_srgb_to_linear(palette_tex.read(uint2(index_tex.read(d2r_src_coord(lc, u)).r, 0u)).rgb);
    float y = d2r_luma(c);

    // Edge-preserving dark-region debanding: softens smooth 8-bit light-radius steps
    // in dark dungeons/caves while leaving sharp sprite edges, UI, and pure OLED black intact.
    if (u.enable_deband != 0u && y > 0.0004f && y < 0.16f) {
        const int2 offs[4] = { int2(-3, -1), int2(3, -1), int2(-1, 3), int2(1, 3) };
        float3 sum = c;
        float weight_sum = 1.0f;
        float thresh = max(u.deband_threshold, 0.004f);
        for (int i = 0; i < 4; ++i) {
            float3 n = d2r_srgb_to_linear(
                palette_tex.read(uint2(index_tex.read(d2r_src_coord(lc + offs[i], u)).r, 0u)).rgb);
            float nl = d2r_luma(n);
            float diff = max(d2r_max3(abs(n - c)), abs(nl - y));
            if (nl > 0.0002f && diff < thresh) {
                float w = (1.0f - smoothstep(thresh * 0.25f, thresh, diff)) * 0.55f;
                sum += n * w;
                weight_sum += w;
            }
        }
        c = sum / weight_sum;
    }

    float emissive = d2r_emissive_weight(c, u.emissive_threshold);
    out_tex.write(float4(c, emissive), gid);
}

kernel void d2r_kernel_decode_rgba32(
    texture2d<float, access::read>  rgba_tex      [[texture(0)]],
    texture2d<float, access::write> out_tex       [[texture(1)]],
    texture2d<float, access::read>  gamma_lut_tex [[texture(2)]],
    constant D2RDecodeUniforms      &u            [[buffer(0)]],
    uint2                           gid           [[thread_position_in_grid]])
{
    if (gid.x >= u.src_rect.z || gid.y >= u.src_rect.w) return;
    float3 raw = max(rgba_tex.read(d2r_src_coord(int2(gid), u)).rgb, 0.0f);
    if (u.use_gamma_lut != 0u) {
        float3 c_sdr = clamp(raw, 0.0f, 1.0f);
        float3 hdr = max(raw - 1.0f, 0.0f);
        float fr = c_sdr.r * 255.0f;
        float fg = c_sdr.g * 255.0f;
        float fb = c_sdr.b * 255.0f;
        uint r0 = uint(fr), r1 = min(r0 + 1u, 255u);
        uint g0 = uint(fg), g1 = min(g0 + 1u, 255u);
        uint b0 = uint(fb), b1 = min(b0 + 1u, 255u);
        float out_r = mix(gamma_lut_tex.read(uint2(r0, 0u)).r, gamma_lut_tex.read(uint2(r1, 0u)).r, fr - float(r0));
        float out_g = mix(gamma_lut_tex.read(uint2(g0, 0u)).g, gamma_lut_tex.read(uint2(g1, 0u)).g, fg - float(g0));
        float out_b = mix(gamma_lut_tex.read(uint2(b0, 0u)).b, gamma_lut_tex.read(uint2(b1, 0u)).b, fb - float(b0));
        raw = float3(out_r, out_g, out_b) + hdr;
    } else if (u.gamma_exp > 0.01f && abs(u.gamma_exp - 1.0f) > 0.005f) {
        raw = pow(min(raw, 1.0f), float3(u.gamma_exp)) + max(raw - 1.0f, 0.0f);
    }
    float3 c = d2r_srgb_to_linear(min(raw, 1.0f)) + max(raw - 1.0f, 0.0f) * 1.4f;
    float emissive = d2r_emissive_weight(c, u.emissive_threshold);
    out_tex.write(float4(c, emissive), gid);
}

// -----------------------------------------------------------------------------
// Pass 2: Dual-Kawase Emissive Bloom (Compute, quarter + eighth resolution)
// -----------------------------------------------------------------------------

kernel void d2r_kernel_bloom_downsample_prefilter(
    texture2d<float, access::sample> src_tex [[texture(0)]],
    texture2d<float, access::write>  dst_tex [[texture(1)]],
    constant D2RBloomUniforms        &u      [[buffer(0)]],
    uint2                            gid     [[thread_position_in_grid]])
{
    uint w = dst_tex.get_width();
    uint h = dst_tex.get_height();
    if (gid.x >= w || gid.y >= h) return;

    constexpr sampler s(coord::normalized, filter::linear, address::clamp_to_edge);
    float2 uv = (float2(gid) + 0.5f) / float2(w, h);
    float2 d = u.inv_src_size * max(u.radius, 0.5f);

    float4 s0 = src_tex.sample(s, uv + float2(-d.x, -d.y));
    float4 s1 = src_tex.sample(s, uv + float2( d.x, -d.y));
    float4 s2 = src_tex.sample(s, uv + float2(-d.x,  d.y));
    float4 s3 = src_tex.sample(s, uv + float2( d.x,  d.y));

    float3 b = (s0.rgb * s0.a + s1.rgb * s1.a + s2.rgb * s2.a + s3.rgb * s3.a) * 0.25f;
    dst_tex.write(float4(b, 1.0f), gid);
}

kernel void d2r_kernel_bloom_downsample(
    texture2d<float, access::sample> src_tex [[texture(0)]],
    texture2d<float, access::write>  dst_tex [[texture(1)]],
    constant D2RBloomUniforms        &u      [[buffer(0)]],
    uint2                            gid     [[thread_position_in_grid]])
{
    uint w = dst_tex.get_width();
    uint h = dst_tex.get_height();
    if (gid.x >= w || gid.y >= h) return;

    constexpr sampler s(coord::normalized, filter::linear, address::clamp_to_edge);
    float2 uv = (float2(gid) + 0.5f) / float2(w, h);
    float2 d = u.inv_src_size * max(u.radius, 0.5f);

    float3 b = src_tex.sample(s, uv).rgb * 0.5f;
    b += (src_tex.sample(s, uv + float2(-d.x, -d.y)).rgb +
          src_tex.sample(s, uv + float2( d.x, -d.y)).rgb +
          src_tex.sample(s, uv + float2(-d.x,  d.y)).rgb +
          src_tex.sample(s, uv + float2( d.x,  d.y)).rgb) * 0.125f;
    dst_tex.write(float4(b, 1.0f), gid);
}

kernel void d2r_kernel_bloom_upsample(
    texture2d<float, access::sample> base_tex [[texture(0)]],
    texture2d<float, access::sample> low_tex  [[texture(1)]],
    texture2d<float, access::write>  dst_tex  [[texture(2)]],
    constant D2RBloomUniforms        &u       [[buffer(0)]],
    uint2                            gid      [[thread_position_in_grid]])
{
    uint w = dst_tex.get_width();
    uint h = dst_tex.get_height();
    if (gid.x >= w || gid.y >= h) return;

    constexpr sampler s(coord::normalized, filter::linear, address::clamp_to_edge);
    float2 uv = (float2(gid) + 0.5f) / float2(w, h);
    float2 d = u.inv_src_size * max(u.radius, 1.0f);

    float3 up = low_tex.sample(s, uv + float2(-d.x, 0.0f)).rgb +
                low_tex.sample(s, uv + float2( d.x, 0.0f)).rgb +
                low_tex.sample(s, uv + float2(0.0f, -d.y)).rgb +
                low_tex.sample(s, uv + float2(0.0f,  d.y)).rgb;
    up *= 0.125f;
    up += (low_tex.sample(s, uv + float2(-d.x, -d.y)).rgb +
           low_tex.sample(s, uv + float2( d.x, -d.y)).rgb +
           low_tex.sample(s, uv + float2(-d.x,  d.y)).rgb +
           low_tex.sample(s, uv + float2( d.x,  d.y)).rgb) * 0.0625f;
    up += low_tex.sample(s, uv).rgb * 0.25f;

    float3 combined = mix(base_tex.sample(s, uv).rgb, up, 0.55f) * u.intensity;
    dst_tex.write(float4(combined, 1.0f), gid);
}

// -----------------------------------------------------------------------------
// Pass 3: Display Composite (Linear PixelArt / MetalFX + RCAS + Bloom + CRT + EDR)
// -----------------------------------------------------------------------------

vertex D2RVertexOut d2r_vertex_composite(uint vid [[vertex_id]],
                                         constant D2RCompositeUniforms &u [[buffer(0)]])
{
    float2 xy = float2((vid << 1u) & 2u, vid & 2u);
    D2RVertexOut v;
    v.position = float4(xy * 2.0f - 1.0f, 0.0f, 1.0f);
    float u_x = u.uv_rect.x + xy.x * u.uv_rect.z;
    float v_top = 1.0f - xy.y;
    float v_crop = u.uv_rect.y + v_top * u.uv_rect.w;
    float v_y = (u.bottom_up != 0u) ? (1.0f - v_crop) : v_crop;
    v.uv = float2(u_x, v_y);
    return v;
}

static inline float3 sample_sharp_pixelart(texture2d<float> tex, sampler s,
                                           float2 uv, float2 src_size,
                                           float2 uv_span, float2 dst_size)
{
    float2 texel = clamp(uv, 0.0f, 1.0f) * src_size;
    float2 p = texel - 0.5f;
    float2 base = floor(p);
    float2 f = fract(p);
    float2 fw = clamp((uv_span * src_size) / max(dst_size, 1.0f), 1e-4f, 1.0f);
    float2 w = clamp((f - 0.5f) / fw + 0.5f, 0.0f, 1.0f);
    float2 sample_uv = (base + 0.5f + w) / src_size;
    return tex.sample(s, clamp(sample_uv, 0.0f, 1.0f)).rgb;
}

static inline float3 rcas_contrast(texture2d<float> tex, sampler s,
                                   float2 uv, float3 center, float strength)
{
    float2 tex_size = float2(tex.get_width(), tex.get_height());
    float2 step = 1.0f / max(tex_size, 1.0f);
    float3 n = tex.sample(s, clamp(uv + float2(0.0f, -step.y), 0.0f, 1.0f)).rgb;
    float3 b = tex.sample(s, clamp(uv + float2(0.0f,  step.y), 0.0f, 1.0f)).rgb;
    float3 w = tex.sample(s, clamp(uv + float2(-step.x, 0.0f), 0.0f, 1.0f)).rgb;
    float3 e = tex.sample(s, clamp(uv + float2( step.x, 0.0f), 0.0f, 1.0f)).rgb;

    float3 mn = min(center, min(min(n, b), min(w, e)));
    float3 mx = max(center, max(max(n, b), max(w, e)));
    float3 avg = 0.25f * (n + b + w + e);
    float3 sharp = center + clamp(strength, 0.0f, 0.6f) * (center - avg);
    return clamp(sharp, mn, mx);
}

static inline float3 apply_crt_mask(float3 color, float2 uv, float2 pos_px,
                                    float2 src_size, float2 dst_size)
{
    // Subtle Trinitron scanline & aperture grille when scaled >= 1.5x
    if (dst_size.y >= src_size.y * 1.45f) {
        float scan = sin(uv.y * src_size.y * 3.14159265f);
        float beam = mix(0.76f, 1.08f, scan * scan);
        color *= beam;
    }
    int triad = int(pos_px.x) % 3;
    float3 grille = (triad == 0) ? float3(1.06f, 0.96f, 0.96f)
                  : (triad == 1) ? float3(0.96f, 1.06f, 0.96f)
                                 : float3(0.96f, 0.96f, 1.06f);
    color *= mix(float3(1.0f), grille, 0.55f);
    return color * 1.12f;
}

fragment float4 d2r_fragment_composite(D2RVertexOut in [[stage_in]],
                                       constant D2RCompositeUniforms &u [[buffer(0)]],
                                       texture2d<float> color_tex [[texture(0)]],
                                       texture2d<float> bloom_tex [[texture(1)]])
{
    constexpr sampler linSampler(coord::normalized, filter::linear, address::clamp_to_edge);
    float2 uv = clamp(in.uv, 0.0f, 1.0f);

    float3 color;
    if (u.use_upscaled_tex != 0u) {
        color = color_tex.sample(linSampler, uv).rgb;
    } else {
        color = sample_sharp_pixelart(color_tex, linSampler, uv,
                                      u.src_size, u.uv_rect.zw, u.dst_size);
    }

    if (u.sharpen_strength > 0.001f && u.use_upscaled_tex != 0u) {
        color = rcas_contrast(color_tex, linSampler, uv, color, u.sharpen_strength);
    }

    if (u.mode == 3u) {
        color = apply_crt_mask(color, uv, in.position.xy, u.src_size, u.dst_size);
    }

    if (u.bloom_strength > 0.001f) {
        float3 bloom = bloom_tex.sample(linSampler, uv).rgb;
        color += bloom * u.bloom_strength;
    }

    if (u.vignette_strength > 0.001f) {
        float2 centered = (uv - 0.5f) * 1.41421356f;
        float vig = 1.0f - clamp(u.vignette_strength, 0.0f, 0.25f) * dot(centered, centered);
        color *= max(vig, 0.85f);
    }

    // OLED Extended Dynamic Range (EDR): lift saturated lights, campfires, spells & portals
    // cleanly above 1.0 while keeping SDR UI & darks completely unaffected.
    if (u.edr_headroom > 1.02f && u.mode != 0u) {
        float glow = d2r_emissive_weight(color, 0.34f);
        float extra = clamp(u.edr_headroom - 1.0f, 0.0f, 1.65f);
        float boost = 1.0f + glow * extra * 0.72f;
        color *= boost;
    }

    if (u.output_linear != 0u) {
        return float4(max(color, 0.0f), 1.0f);
    }

    // Soft highlight roll-off + exact linear->sRGB + 1-LSB IGN dither for 8-bit targets.
    float mx = d2r_max3(color);
    if (mx > 1.0f) {
        color = color / (1.0f + (mx - 1.0f) * 0.65f);
    }
    float3 srgb = d2r_linear_to_srgb(clamp(color, 0.0f, 1.0f));
    float dither = (d2r_ign(in.position.xy + float(u.frame_index & 63u)) - 0.5f) / 255.0f;
    return float4(clamp(srgb + dither, 0.0f, 1.0f), 1.0f);
}

// -----------------------------------------------------------------------------
// Hardware Glide3 Rasterizer -> RGBA16Float Perceptual Render Target
// -----------------------------------------------------------------------------

struct D2RGlideUniforms {
    float2 fb_size;
    uint   flags; // bit0=textured, bit1=rgb565, bit2=bilinear, bit3=chromakey
    uint   _pad0;
};

struct D2RGlideVertex {
    float2 pos;
    float2 uv;
    float  q;
    uint   color;
};

struct D2RGlideOut {
    float4 position [[position]];
    float2 uv_q;
    float  inv_q;
    float4 color;
};

vertex D2RGlideOut d2r_glide_vertex(uint vid [[vertex_id]],
                                    device const D2RGlideVertex *verts [[buffer(0)]],
                                    constant D2RGlideUniforms &u [[buffer(1)]])
{
    D2RGlideVertex v = verts[vid];
    D2RGlideOut out;
    float2 ndc = float2((v.pos.x / max(u.fb_size.x, 1.0f)) * 2.0f - 1.0f,
                        1.0f - (v.pos.y / max(u.fb_size.y, 1.0f)) * 2.0f);
    out.position = float4(ndc, 0.0f, 1.0f);
    float q = (v.q > 1e-5f) ? v.q : 1.0f;
    out.uv_q = v.uv;
    out.inv_q = q;
    out.color = float4(float(v.color & 0xffu),
                       float((v.color >> 8u) & 0xffu),
                       float((v.color >> 16u) & 0xffu),
                       float((v.color >> 24u) & 0xffu)) * (1.0f / 255.0f);
    return out;
}

fragment float4 d2r_glide_fragment(D2RGlideOut in [[stage_in]],
                                   constant D2RGlideUniforms &u [[buffer(0)]],
                                   texture2d<uint>  idx_tex [[texture(0)]],
                                   texture2d<float> pal_tex [[texture(1)]],
                                   texture2d<float> rgb_tex [[texture(2)]])
{
    if ((u.flags & 1u) == 0u) {
        return in.color;
    }
    float2 uv = clamp(in.uv_q / max(in.inv_q, 1e-5f), 0.0f, 1.0f);
    if ((u.flags & 2u) != 0u) {
        constexpr sampler linS(coord::normalized, filter::linear, address::clamp_to_edge);
        constexpr sampler ptS(coord::normalized, filter::nearest, address::clamp_to_edge);
        float3 rgb = ((u.flags & 4u) != 0u)
            ? rgb_tex.sample(linS, uv).rgb
            : rgb_tex.sample(ptS, uv).rgb;
        return float4(rgb * in.color.rgb, in.color.a);
    }

    uint2 dims = uint2(idx_tex.get_width(), idx_tex.get_height());
    if (dims.x == 0u || dims.y == 0u) return in.color;
    bool ckey = (u.flags & 8u) != 0u;

    if ((u.flags & 4u) == 0u) {
        uint2 tc = min(uint2(uv * float2(dims)), dims - 1u);
        uint idx = idx_tex.read(tc).r;
        if (ckey && idx == 0u) discard_fragment();
        float3 trgb = pal_tex.read(uint2(idx, 0u)).rgb;
        return float4(trgb * in.color.rgb, in.color.a);
    }

    int2 last = int2(dims) - 1;
    float2 p = uv * float2(dims) - 0.5f;
    int2 base = int2(floor(p));
    float2 f = fract(p);

    uint2 p00 = uint2(clamp(base, int2(0), last));
    uint2 p10 = uint2(clamp(base + int2(1, 0), int2(0), last));
    uint2 p01 = uint2(clamp(base + int2(0, 1), int2(0), last));
    uint2 p11 = uint2(clamp(base + int2(1, 1), int2(0), last));

    uint i00 = idx_tex.read(p00).r;
    uint i10 = idx_tex.read(p10).r;
    uint i01 = idx_tex.read(p01).r;
    uint i11 = idx_tex.read(p11).r;

    float w00 = (ckey && i00 == 0u) ? 0.0f : (1.0f - f.x) * (1.0f - f.y);
    float w10 = (ckey && i10 == 0u) ? 0.0f : f.x * (1.0f - f.y);
    float w01 = (ckey && i01 == 0u) ? 0.0f : (1.0f - f.x) * f.y;
    float w11 = (ckey && i11 == 0u) ? 0.0f : f.x * f.y;

    float wsum = w00 + w10 + w01 + w11;
    if (ckey && wsum < 0.5f) discard_fragment();
    float3 c00 = (w00 > 0.0f) ? pal_tex.read(uint2(i00, 0u)).rgb : float3(0.0f);
    float3 c10 = (w10 > 0.0f) ? pal_tex.read(uint2(i10, 0u)).rgb : float3(0.0f);
    float3 c01 = (w01 > 0.0f) ? pal_tex.read(uint2(i01, 0u)).rgb : float3(0.0f);
    float3 c11 = (w11 > 0.0f) ? pal_tex.read(uint2(i11, 0u)).rgb : float3(0.0f);
    float3 trgb = (wsum > 1e-4f)
        ? ((c00 * w00 + c10 * w10 + c01 * w01 + c11 * w11) / wsum)
        : float3(0.0f);
    return float4(trgb * in.color.rgb, in.color.a);
}
