#pragma once
// Built from quartz27.pig. Keep the full block layout in both programs.
namespace Slop {
inline bool matches(const float (&block)[GLASS_QUARTZ_FLOATS]) {
    return block[73] == 0.0f /* shadow_opacity */ &&
           block[82] == 0.0f /* ring_shadow_opacity */ &&
           block[74] == 0.0f /* refraction_opacity */ &&
           block[12] == 0.0f /* edge_bleed_amount */ &&
           block[94] == 0.0f /* blur_fill_normal_opacity */ &&
           block[92] == 0.0f /* blur_fill_lighten_opacity */ &&
           block[93] == 0.0f /* blur_fill_darken_opacity */ &&
           block[75] == 0.0f /* holding_tone_opacity */;
}
inline constexpr char tunedSource[] = R"VETRO(#version 300 es
precision highp float;
uniform sampler2D tex;
uniform sampler2D maskTex;
uniform sampler2D seedTex;
uniform sampler2D fieldTex;
uniform sampler2D blurTex;
uniform int preBlurred;
uniform int edgeless;
uniform vec2 quadOrigin;
uniform vec2 quadSize;
uniform vec2 boxSize;
uniform vec2 maskUvScale;
uniform float maskThreshold;
uniform vec2 fieldMargin;
uniform vec2 invFieldSize;
uniform vec2 seedMargin;
uniform ivec2 seedHigh;
uniform float pointScale;
uniform int analytic;
uniform vec2 rectCenter;
uniform vec2 rectHalf;
uniform float rectRadius;
uniform float rectPower;
uniform float lightGain;
uniform vec2 pageOrigin;
uniform vec2 pageSize;
uniform float opacity;
layout(std140) uniform GlassParams27 {
    vec4 displacement_mat;
    float inner_refraction_amount;
    float inner_refraction_inv_height;
    float outer_refraction_amount;
    float outer_refraction_inv_height;
    float refraction_threshold0;
    float refraction_threshold1;
    float blur_radius;
    float edge_bleed_blur_radius;
    float edge_bleed_amount;
    float edge_bleed_inv_height;
    float shadow_amount;
    float shadow_inv_height;
    vec2 shadow_offset;
    float shadow_blur_radius;
    float shadow_inv_radius;
    vec4 face_cm0;
    vec4 face_cm1;
    vec4 face_cm2;
    vec4 bleed_cm0;
    vec4 bleed_cm1;
    vec4 bleed_cm2;
    vec4 shadow_cm0;
    vec4 shadow_cm1;
    vec4 shadow_cm2;
    float shadow_contribution;
    float shadow_face_opacity;
    float blur_alpha0;
    float blur_alpha1;
    float blur_alpha2;
    float blur_alpha3;
    float blur_dist0;
    float blur_dist1;
    float blur_dist2;
    float blur_dist3;
    float edge_bleed_dist0;
    float edge_bleed_dist1;
    float edge_bleed_opacity;
    float face_opacity;
    vec2 bleed_darken;
    float shadow_dist_offset;
    float shadow_opacity;
    float refraction_opacity;
    float holding_tone_opacity;
    float sdr_shadow_dist0;
    float sdr_shadow_inv;
    vec2 ring_shadow_offset;
    float ring_shadow_stroke_width;
    float ring_shadow_radius;
    float ring_shadow_opacity;
    float ring_shadow_mask;
    vec2 key_fill_highlight_dir;
    float key_fill_highlight_height;
    float key_fill_highlight_spread;
    float key_fill_highlight_amount;
    float key_fill_highlight_effect_offset;
    float key_fill_highlight_color_bias;
    float blur_fill_blur_radius;
    float blur_fill_lighten_opacity;
    float blur_fill_darken_opacity;
    float blur_fill_normal_opacity;
    float aberration_amount;
    vec2 aberration_dir;
    float bright_layer;
    float hairline;
    vec3 tint;
    float tint_amount;
    float tint_adaptive;
    float saturation;
    float rim_glow;
    float rim_glow_depth;
    vec2 light_dir;
    vec2 hairline_dir;
    float side_light;
    float lift;
    float body_bend;
};
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;
const float EPS = 1.0e-4;
const float TINY = 1.0e-6;
const vec3 LUMA709 = vec3(0.212646, 0.715332, 0.072205);
const float NONE = 65535.0;
const float EXACT_FULL = 2.5;
const float EXACT_NONE = 4.0;

vec2 unpackSeed(vec4 c) {
    vec4 b = floor(c * 255.0 + 0.5);
    return vec2(b.x * 256.0 + b.y, b.z * 256.0 + b.w);
}

float lensCurve(float t) {
    t = clamp(t, 0.0, 1.0);
    return clamp(sqrt(max((2.0 - t) * t, 0.0)), 0.0, 1.0);
}

float refractLobe(float d, float amount, float invH, float offset) {
    return amount - lensCurve(clamp((-d - offset) * invH, 0.0, 1.0)) * amount;
}

float blurLOD(float r) {
    r = (r < 2.0) ? (r * 0.5 + 1.0) : r;
    return max(0.0, log2(max(r, TINY)));
}

vec4 tap(vec2 uv, float radius) {
    return textureLod(tex, uv, blurLOD(radius));
}

vec4 faceTap(vec2 uv, float radius, vec2 texel) {
    if (preBlurred == 1) {
        return textureLod(blurTex, uv, 0.0);
    }
    float lod = blurLOD(radius);
    if (lod < 1.0) {
        return textureLod(tex, uv, lod);
    }
    vec2 s = texel * exp2(lod - 1.0) * 0.75;
    float fine = lod - 1.0;
    return 0.25 * (textureLod(tex, uv + s * vec2(0.35, 1.0), fine) + textureLod(tex, uv + s * vec2(1.0, -0.35), fine) + textureLod(tex, uv + s * vec2(-0.35, -1.0), fine) + textureLod(tex, uv + s * vec2(-1.0, 0.35), fine));
}

float blurRamp(float d, float S) {
    vec3 lo = vec3(blur_dist0, blur_dist1, blur_dist2);
    vec3 hi = vec3(blur_dist1, blur_dist2, blur_dist3);
    vec3 sp = hi - lo;
    vec3 inv = 1.0 / mix(sp, vec3(TINY), step(abs(sp), vec3(TINY)));
    vec3 t = clamp((vec3(d) - lo) * inv, 0.0, 1.0);
    vec3 w = vec3(blur_alpha1, blur_alpha2, blur_alpha3) * t;
    return (blur_alpha0 - (w.x + w.y + w.z)) * blur_radius * S;
}

float erfcHalf(float d, float invR) {
    float u = clamp(0.25 * (d * invR) + 0.5, 0.0, 1.0);
    float x = 4.0 * u - 2.0;
    float x2 = x * x;
    float p = 0.002954;
    p = p * x2 - 0.034460;
    p = p * x2 + 0.168210;
    p = p * x2 - 0.560550;
    return p * x + 0.5;
}

vec3 grade(vec4 c, vec4 r0, vec4 r1, vec4 r2) {
    float a = max(c.a, TINY);
    vec3 rgb = c.rgb / a;
    rgb *= step(vec3(TINY), abs(rgb));
    return vec3(dot(rgb, r0.xyz) + r0.w, dot(rgb, r1.xyz) + r1.w, dot(rgb, r2.xyz) + r2.w);
}

float keyFill(vec2 n, float depth, float height, vec2 dir, float offset, float spreadCos, float curve, float softness, float aa, float opposite) {
    float z = depth - offset;
    float ramp = 1.0 - clamp(z / max(height, 1.0e-4), 0.0, 1.0);
    float core = mix(ramp > 0.0 ? 1.0 : 0.0, ramp, softness);
    float radial = core * clamp((height - z) / aa + 0.5, 0.0, 1.0) * clamp(z / aa + 0.5, 0.0, 1.0);
    float facing = dot(n, dir);
    vec2 lobes = clamp((vec2(facing, -facing) - vec2(spreadCos)) / max(1.0 - spreadCos, 1.0e-6), 0.0, 1.0) * radial;
    vec2 shaped = lobes / (1.0 + curve * (1.0 - lobes));
    return shaped.x + opposite * shaped.y;
}
const float SHARP_HEIGHT = 1.0;
const float SHARP_CURVE = 0.0;
const float SHARP_SPREAD = 0.17364818;
const float SOFT_HEIGHT = 8.0;
const float SOFT_CURVE = 11.333333;
const float SOFT_SPREAD = 0.6156615;
const float HAIRLINE_WIDTH = 1.0;
const float HAIRLINE_FLOOR = 0.34;
const float LENS_SHARE = 0.45;
const float BODY_PUSH = 0.12;

vec3 brightLayer(vec3 color, float mask) {
    vec3 target = vec3(dot(color, vec3(1.1201999, -0.1894, -0.019)), dot(color, vec3(-0.0563, 0.98709995, -0.0191)), dot(color, vec3(-0.0563, -0.1893, 1.1574))) + vec3(0.1471);
    return mix(color, clamp(target, 0.0, 1.0), clamp(mask, 0.0, 1.0));
}

void roundedRect(vec2 p, vec2 halfSize, float radius, float power, out float dist, out vec2 nrm) {
    float r = clamp(radius, 0.0, min(halfSize.x, halfSize.y));
    float n = max(power, 1.01);
    vec2 q = abs(p) - halfSize + vec2(r);
    if (min(q.x, q.y) <= 0.0) {
        dist = max(q.x, q.y) - r;
        nrm = sign(p + vec2(TINY)) * (q.x > q.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0));
        return;
    }
    vec2 m = max(q, vec2(0.0));
    float corner = pow(pow(m.x, n) + pow(m.y, n), 1.0 / n);
    dist = corner + min(max(q.x, q.y), 0.0) - r;
    vec2 g = (m.x > 0.0 || m.y > 0.0) ? vec2(pow(m.x, n - 1.0), pow(m.y, n - 1.0)) : (q.x > q.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0));
    float gl = length(g);
    nrm = gl > TINY ? sign(p + vec2(TINY)) * g / gl : vec2(0.0, 1.0);
}

float alphaAt(vec2 p) {
    if (p.x < 0.0 || p.y < 0.0 || p.x >= boxSize.x || p.y >= boxSize.y) {
        return 0.0;
    }
    return texture(maskTex, p / boxSize * maskUvScale).a;
}

float edgeAlong(vec2 c, vec2 n) {
    float body = max(alphaAt(c - 2.5 * n), maskThreshold);
    float half_ = 0.5 * body;
    float prevT = -1.5;
    float prevA = alphaAt(c + prevT * n);
    if (prevA < half_) {
        return NONE;
    }
    for (int i = 1; i < 7; i += 1) {
        float t = -1.5 + 0.5 * float(i);
        float a = alphaAt(c + t * n);
        if (a < half_) {
            float span = prevA - a;
            return prevT + 0.5 * (span > TINY ? (prevA - half_) / span : 0.5);
        }
        prevT = t;
        prevA = a;
    }
    return NONE;
}

void outline(vec2 p, bool inside, out float dist, out vec2 nrm, out float exact) {
    exact = 0.0;
    ivec2 at = clamp(ivec2(floor(p + seedMargin)), ivec2(0), seedHigh);
    vec2 seed = unpackSeed(texelFetch(seedTex, at, 0));
    if (seed.x >= NONE) {
        dist = inside ? -1.0e4 : 1.0e4;
        nrm = vec2(0.0, 1.0);
        return;
    }
    vec2 d = p - (seed + 0.5 - seedMargin);
    float L = length(d);
    float halfT = 0.5;
    dist = inside ? -(L + halfT) : (L - halfT);
    vec2 outward = L > TINY ? (inside ? -d : d) / L : vec2(0.0);
    if (L >= EXACT_NONE) {
        float magnitude = length(outward);
        nrm = magnitude > TINY ? outward / magnitude : vec2(0.0, 1.0);
        return;
    }
    vec2 inward = textureLod(fieldTex, (p + fieldMargin) * invFieldSize, 0.0).rg * 2.0 - 1.0;
    float l2 = dot(inward, inward);
    float near = l2 > 1.0e-4 ? 1.0 - smoothstep(1.0, 3.0, L) : 0.0;
    vec2 n = mix(outward, l2 > 1.0e-4 ? -inward * inversesqrt(l2) : outward, near);
    float nl = length(n);
    nrm = nl > TINY ? n / nl : vec2(0.0, 1.0);
    float trust = 1.0 - smoothstep(EXACT_FULL, EXACT_NONE, L);
    if (trust > 0.0) {
        vec2 c = seed + 0.5 - seedMargin;
        float e = edgeAlong(c, nrm);
        if (e < NONE) {
            dist = mix(dist, dot(p - c, nrm) - e, trust);
            exact = trust;
        }
    }
}

vec3 finishFace(vec3 face) {
    if (abs(saturation - 1.0) > 0.001) {
        float grey = dot(face, LUMA709);
        face = max(mix(vec3(grey), face, saturation), vec3(0.0));
    }
    if (tint_amount > 0.0 || tint_adaptive > 0.0) {
        float L = dot(face, LUMA709);
        float amount = clamp(tint_amount + tint_adaptive * max(L - 0.12, 0.0), 0.0, 0.9);
        face = mix(face, tint, amount);
    }
    if (lift > 0.0) {
        face = brightLayer(face, lift);
    }
    return face;
}

void main() {
    vec2 p = quadOrigin + v_texcoord * quadSize;
    float S = pointScale;
    vec2 texel = 1.0 / pageSize;
    vec2 uv = (p - pageOrigin) * texel;
    float drawn;
    float dist;
    vec2 nrm;
    float maskOpacity = 1.0;
    if (analytic != 0) {
        roundedRect(p - rectCenter, rectHalf, rectRadius, rectPower, dist, nrm);
        drawn = clamp(0.5 - dist, 0.0, 1.0);
        if (analytic == 2) {
            maskOpacity = clamp(alphaAt(p) / max(2.0 * maskThreshold, EPS), 0.0, 1.0);
            drawn = 1.0;
        }
    }
    else {
        float own = alphaAt(p);
        drawn = clamp((own - 0.5 * maskThreshold) / max(maskThreshold, EPS), 0.0, 1.0);
        float exact;
        outline(p, own >= maskThreshold, dist, nrm, exact);
        drawn = mix(drawn, clamp(0.5 - dist, 0.0, 1.0), exact);
    }
    float aaWidth = max(fwidth(dist), 0.5);
    float reach = max(SOFT_HEIGHT, rim_glow_depth) * S + aaWidth;
    if (analytic == 0 && drawn == 1.0 && -dist >= reach && -dist * (inner_refraction_inv_height / S) >= 1.0 && 0.0 == 0.0 && 0.0 == 0.0 && 0.0 == 0.0 && 0.0 == 0.0 && 0.0 == 0.0 && 0.0 == 0.0 && 0.0 == 0.0 && 0.0 == 0.0) {
        if (opacity < TINY) {
            discard;
        }
        vec4 base = faceTap(uv, blurRamp(dist, S), texel);
        vec3 graded = grade(base, face_cm0, face_cm1, face_cm2) * face_opacity;
        fragColor = vec4(clamp(finishFace(graded), 0.0, 1.0) * opacity, opacity);
        return;
    }
    vec2 rot = vec2(dot(nrm, vec2(1.0, 0.0)), dot(nrm, vec2(0.0, 1.0)));
    vec2 disp = vec2(dot(rot, displacement_mat.xy), dot(rot, displacement_mat.zw));
    vec3 outRGB = vec3(0.0);
    float cover = 0.0;
    if (0.0 > 0.0) {
        float smag = refractLobe(dist, shadow_amount * S, shadow_inv_height / S, shadow_dist_offset);
        vec4 scol = tap(uv + (smag * disp + shadow_offset) * texel, shadow_blur_radius * S);
        vec3 sh = grade(scol, shadow_cm0, shadow_cm1, shadow_cm2) * shadow_contribution;
        float smask = erfcHalf(dist, shadow_inv_radius / S) * 0.0 * step(0.0, dist);
        outRGB = mix(outRGB, sh, smask);
        cover = max(cover, smask * shadow_face_opacity);
    }
    if (0.0 > 0.0) {
        float invR = 1.0 / max(ring_shadow_radius * S, TINY);
        float d = -dist - ring_shadow_offset.x;
        float inner = d * invR;
        float outer = inner + (ring_shadow_stroke_width * S) * invR;
        const float INV_SQRT2 = 0.70710678;
        float ring = clamp(erfcHalf(inner * INV_SQRT2, 1.0) - erfcHalf(outer * INV_SQRT2, 1.0), 0.0, 1.0) * 0.0 * clamp(ring_shadow_mask, 0.0, 1.0);
        outRGB *= (1.0 - ring);
    }
    float halfMin = analytic == 1 ? min(rectHalf.x, rectHalf.y) : 0.5 * min(boxSize.x, boxSize.y);
    float lensDepth = 1.0 / max(inner_refraction_inv_height, TINY);
    float lensScale = clamp(LENS_SHARE * halfMin / max(lensDepth * S, TINY), 0.05, 1.0);
    float innerMag = edgeless == 1 ? 0.0 : refractLobe(dist, inner_refraction_amount * lensScale * S, inner_refraction_inv_height / (lensScale * S), 0.0);
    vec2 bodyShift = vec2(0.0);
    if (body_bend > 0.0 && analytic == 1 && edgeless == 0) {
        vec2 q = clamp((p - rectCenter) / max(rectHalf, vec2(1.0)), -1.0, 1.0);
        bodyShift = -body_bend * BODY_PUSH * rectHalf * q * abs(q);
    }
    vec2 faceUV = uv + (innerMag * disp + bodyShift) * texel;
    float faceLod = blurRamp(innerMag + dist, S);
    vec4 faceCol = faceTap(faceUV, faceLod, texel);
    vec2 offA = vec2(0.0);
    if (aberration_amount > 0.0 && edgeless == 0) {
        vec2 rotA = vec2(dot(nrm, vec2(aberration_dir.x, -aberration_dir.y)), dot(nrm, vec2(aberration_dir.y, aberration_dir.x)));
        vec2 dispA = vec2(dot(rotA, displacement_mat.zw), dot(rotA, displacement_mat.xy));
        offA = dispA * refractLobe(dist, aberration_amount * lensScale * S, inner_refraction_inv_height / (lensScale * S), 0.0);
    }
    if (dot(offA, offA) >= 0.25) {
        vec3 acc = vec3(0.0);
        float aSum = 0.0;
        float w = 1.0;
        for (int i = 0; i < 3; i += 1) {
            vec4 s = faceTap(faceUV + offA * w * texel, faceLod, texel);
            float a = max(s.a, TINY);
            acc.r += (s.r / a) * w;
            acc.g += (s.g / a) * (1.0 - w);
            aSum += s.a;
            w -= 1.0 / 3.0;
        }
        acc.g += faceCol.g / max(faceCol.a, TINY);
        aSum += faceCol.a;
        float st = 1.0 / 3.0;
        for (int i = 1; i < 4; i += 1) {
            vec4 s = faceTap(faceUV - offA * st * texel, faceLod, texel);
            float a = max(s.a, TINY);
            acc.g += (s.g / a) * (1.0 - st);
            acc.b += (s.b / a) * st;
            aSum += s.a;
            st += 1.0 / 3.0;
        }
        acc *= vec3(0.5, 1.0 / 3.0, 0.5);
        faceCol = vec4(acc, aSum * (1.0 / 7.0));
    }
    if (0.0 > 0.0 || 0.0 > 0.0 || 0.0 > 0.0) {
        vec3 base = grade(faceCol, face_cm0, face_cm1, face_cm2);
        vec3 fill = grade(tap(uv, blur_fill_blur_radius * pointScale), face_cm0, face_cm1, face_cm2);
        float wBase = 1.0 - 0.0 - 0.0;
        vec3 mixed = 0.0 * max(base, fill) + 0.0 * min(base, fill) + wBase * base;
        faceCol.rgb = mix(mixed, fill, clamp(0.0, 0.0, 1.0));
        faceCol.a = 1.0;
    }
    float outerMag = 0.0 > 0.0 ? refractLobe(dist, outer_refraction_amount * S, outer_refraction_inv_height / S, 0.0) : 0.0;
    if (0.0 > 0.0 && abs(outerMag - innerMag) >= 0.25) {
        vec4 outerCol = tap(uv + outerMag * disp * texel, blurRamp(outerMag + dist, S));
        float span = refraction_threshold1 - refraction_threshold0;
        float t = clamp((dist - refraction_threshold0) / (abs(span) < TINY ? TINY : span), 0.0, 1.0);
        faceCol = mix(faceCol, outerCol, t * 0.0);
    }
    vec3 face = grade(faceCol, face_cm0, face_cm1, face_cm2) * face_opacity;
    float rimDark = 0.0;
    if (key_fill_highlight_color_bias < 0.0 && dist > -aaWidth) {
        float H = keyFill(nrm, -dist, key_fill_highlight_height * pointScale, key_fill_highlight_dir, key_fill_highlight_effect_offset * pointScale, key_fill_highlight_spread, key_fill_highlight_amount, 0.75, aaWidth, 1.0);
        float under = dot(textureLod(tex, uv, 0.0).rgb, LUMA709);
        rimDark = clamp(-key_fill_highlight_color_bias * H * (3.0 - 2.0 * under), 0.0, 1.0);
    }
    float bleedBand = 0.0 > 0.0 ? (1.0 - smoothstep(edge_bleed_dist0 * S, edge_bleed_dist1 * S, -dist)) * edge_bleed_opacity : 0.0;
    if (bleedBand > 1.0 / 512.0) {
        float bt = clamp(-dist * (edge_bleed_inv_height / S), 0.0, 1.0);
        float bmag = (0.0 - lensCurve(bt) * 0.0) * S;
        vec3 bleed = grade(tap(uv + bmag * disp * texel, edge_bleed_blur_radius * S), bleed_cm0, bleed_cm1, bleed_cm2);
        bleed = bleed * bleed_darken.x + vec3(bleed_darken.y);
        face = mix(face, bleed, bleedBand);
    }
    face = finishFace(face);
    if (bright_layer > 0.0 && edgeless == 0 && dist < aaWidth && -dist < SOFT_HEIGHT * pointScale + aaWidth) {
        float depth = -dist;
        vec2 across = vec2(-light_dir.y, light_dir.x);
        float mask = keyFill(nrm, depth, SHARP_HEIGHT * pointScale, light_dir, 0.0, SHARP_SPREAD, SHARP_CURVE, 0.75, aaWidth, 1.0) + keyFill(nrm, depth, SOFT_HEIGHT * pointScale, light_dir, 0.0, SOFT_SPREAD, SOFT_CURVE, 1.0, aaWidth, 1.0) + side_light * keyFill(nrm, depth, SHARP_HEIGHT * pointScale, across, 0.0, SHARP_SPREAD, SHARP_CURVE, 0.75, aaWidth, 1.0);
        face = brightLayer(face, mask * lightGain * bright_layer);
    }
    if (rim_glow > 0.0 && edgeless == 0 && dist < aaWidth && -dist < rim_glow_depth * pointScale + aaWidth) {
        float g = 1.0 - smoothstep(0.0, rim_glow_depth * pointScale, -dist);
        float facing = abs(dot(nrm, hairline_dir));
        face += vec3(rim_glow * g * g * mix(0.25, 1.0, facing * facing) * lightGain);
    }
    if (hairline > 0.0 && edgeless == 0 && dist < aaWidth && -dist < HAIRLINE_WIDTH * pointScale + aaWidth) {
        float edge = 1.0 - smoothstep(0.0, HAIRLINE_WIDTH * pointScale, -dist);
        float facing = abs(dot(nrm, hairline_dir));
        float lit = mix(HAIRLINE_FLOOR, 1.0, facing * facing);
        face += vec3(hairline * edge * lit * lightGain);
    }
    float aa = drawn;
    outRGB = mix(outRGB, face, aa);
    cover = max(cover, aa);
    if (0.0 > 0.0) {
        float hold = erfcHalf(dist - sdr_shadow_dist0 * S, sdr_shadow_inv / S);
        float L = dot(outRGB, LUMA709);
        outRGB = mix(outRGB, vec3(L), 0.0 * hold);
    }
    float rim = rimDark * (1.0 - cover);
    float alpha = (cover + rim) * opacity * maskOpacity;
    if (alpha < TINY) {
        discard;
    }
    fragColor = vec4(clamp(outRGB, 0.0, 1.0) * opacity * maskOpacity, alpha);
}
)VETRO";
}
