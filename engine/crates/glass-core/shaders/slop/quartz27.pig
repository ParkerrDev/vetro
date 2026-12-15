fragment {
# Apple's own glass shader as transcribed: macOS 27's glass_background_all_lpf
# (QuartzCore default.metallib, build 26A5388g), its 63 uniforms in Apple's
# order and its stages in Apple's order. Adapted from liquid_glass_27.glsl of
# liquid-glass-react-native (MIT, Copyright (c) 2026 liquid-glass
# contributors; see NOTICE). The numbers it is given are crate::quartz.

# What is changed from the transcription, and why:
#  * the shape is whatever the layer drew: distance and direction come from a
#    distance field of its outline (quartzseed.frag, quartzflood.frag), as
#    Apple's own come from the SDF texture CASDFLayer makes of a view's shape,
#    and not from a superellipse over the whole panel, which only a capsule
#    would fit;
#  * every length is in points, the same on every pane: the transcription
#    scaled them with the panel's size, so a small bar and a large window were
#    two different materials (2026-10-18: "I want them all to look
#    identical");
#  * the key and fill light is as gpui-glass-demo decoded it from macOS 27.0's
#    QuartzCore (BSD 3-Clause, Copyright (c) 2026 GPUI glass contributors; see
#    NOTICE), not the transcription's model of it: the background's key and
#    fill darken a rim a point outside the face, and the bright light is a
#    separate layer of a sharp and a soft lobe through vibrantColorMatrix
#    (brightLayer); their lengths, and the blur fill's, are points;
#  * a window's pane has no layer to trace: its shape is its own rounded
#    rectangle, with the corners Hyprland draws (rounding and rounding_power),
#    worked out here (analytic);
#  * the page is a copy of what lies around the pane, with a mip chain, in
#    box-local device pixels with row 0 at the top;
#  * the glass ends where the layer drew its pane, as the rest of the engine's
#    glass does, and the result is premultiplied for Hyprland's blend.
# One pass draws the whole pane: Apple's shader has no separate face and rim.

uniform tex:image2d;  # the page around the pane, with its mip chain
uniform maskTex:image2d;  # the layer's surface, premultiplied
uniform seedTex:image2d;  # per field texel, the nearest point of the outline (packed)
uniform fieldTex:image2d;  # rg inward normal, b blurred coverage
uniform blurTex:image2d;  # the backdrop blurred for the face, when preBlurred
uniform preBlurred:i32;
uniform edgeless:i32;  # 1 for a pane over the whole monitor: it has no edge to bend or light

uniform quadOrigin:f32x2;  # box-local device pixels of the quad's top left
uniform quadSize:f32x2;
uniform boxSize:f32x2;  # layer box, device pixels
uniform maskUvScale:f32x2;  # box uv to surface texture uv
uniform maskThreshold:f32;  # alpha from which the layer's pixels are pane
uniform fieldMargin:f32x2;  # device pixels of field left and above the box
uniform invFieldSize:f32x2;  # 1 / device pixels the field texture spans
uniform seedMargin:f32x2;  # device pixels of the outline's field left and above the box, one texel a pixel
uniform seedHigh:i32x2;  # the last texel of the outline's field that holds data
uniform pointScale:f32;  # device pixels in a point
uniform analytic:i32;  # 0 for a layer, 1 for a window, 2 for a masked bar popup
uniform rectCenter:f32x2;  # box-local device pixels
uniform rectHalf:f32x2;
uniform rectRadius:f32;  # device pixels
uniform rectPower:f32;  # Hyprland's rounding_power: 2 is a circle
uniform lightGain:f32;  # the bright layer's share: a window without the focus is lit less
uniform pageOrigin:f32x2;  # box-local device pixels of the copy's top left
uniform pageSize:f32x2;  # device pixels the copy spans
uniform opacity:f32;  # the glass's opacity times the layer's fade

block GlassParams27 {
    displacement_mat:f32x4;
    inner_refraction_amount:f32;
    inner_refraction_inv_height:f32;
    outer_refraction_amount:f32;
    outer_refraction_inv_height:f32;
    refraction_threshold0:f32;
    refraction_threshold1:f32;
    blur_radius:f32;
    edge_bleed_blur_radius:f32;
    edge_bleed_amount:f32;
    edge_bleed_inv_height:f32;
    shadow_amount:f32;
    shadow_inv_height:f32;
    shadow_offset:f32x2;
    shadow_blur_radius:f32;
    shadow_inv_radius:f32;
    face_cm0:f32x4;
    face_cm1:f32x4;
    face_cm2:f32x4;
    bleed_cm0:f32x4;
    bleed_cm1:f32x4;
    bleed_cm2:f32x4;
    shadow_cm0:f32x4;
    shadow_cm1:f32x4;
    shadow_cm2:f32x4;
    shadow_contribution:f32;
    shadow_face_opacity:f32;
    blur_alpha0:f32;
    blur_alpha1:f32;
    blur_alpha2:f32;
    blur_alpha3:f32;
    blur_dist0:f32;
    blur_dist1:f32;
    blur_dist2:f32;
    blur_dist3:f32;
    edge_bleed_dist0:f32;
    edge_bleed_dist1:f32;
    edge_bleed_opacity:f32;
    face_opacity:f32;
    bleed_darken:f32x2;
    shadow_dist_offset:f32;
    shadow_opacity:f32;
    refraction_opacity:f32;
    holding_tone_opacity:f32;
    sdr_shadow_dist0:f32;
    sdr_shadow_inv:f32;
    ring_shadow_offset:f32x2;
    ring_shadow_stroke_width:f32;
    ring_shadow_radius:f32;
    ring_shadow_opacity:f32;
    ring_shadow_mask:f32;
    key_fill_highlight_dir:f32x2;
    key_fill_highlight_height:f32;
    key_fill_highlight_spread:f32;
    key_fill_highlight_amount:f32;
    key_fill_highlight_effect_offset:f32;
    key_fill_highlight_color_bias:f32;
    blur_fill_blur_radius:f32;
    blur_fill_lighten_opacity:f32;
    blur_fill_darken_opacity:f32;
    blur_fill_normal_opacity:f32;
    aberration_amount:f32;
    aberration_dir:f32x2;
    bright_layer:f32;  # the engine's: 1 to draw macOS 27's bright layer
    hairline:f32;  # the engine's: white the lit hairline adds
    tint:f32x3;  # the engine's: the dark glass colour
    tint_amount:f32;  #   how far the face goes toward it
    tint_adaptive:f32;  #   and how much further for each step of brightness
    saturation:f32;  # the engine's: colour behind saturated by this (0 = 1)
    rim_glow:f32;  # the engine's: soft light inside the lit edges
    rim_glow_depth:f32;  #   and how deep it reaches, in points
    light_dir:f32x2;  # the engine's: where the bright layer's key light comes from (y down)
    hairline_dir:f32x2;  # the engine's: the light the hairline and the glow face
    side_light:f32;  # the engine's: the share of the key the edges across it catch
    lift:f32;  # the engine's: the bright layer's matrix over the whole face, iOS 27's light of its own
    body_bend:f32;  # the engine's: how far a window's whole face bends, as a gently curved sheet
}

# Specialize only draws with these stages disabled.
zero shadow_opacity;
zero ring_shadow_opacity;
zero refraction_opacity;
zero edge_bleed_amount;
zero blur_fill_normal_opacity;
zero blur_fill_lighten_opacity;
zero blur_fill_darken_opacity;
zero holding_tone_opacity;

input v_texcoord:f32x2;
output fragColor:f32x4;

let EPS:f32  = 1.0e-4;
let TINY:f32 = 1.0e-6;
# Rec.709, as tile_average_luma's fp16 immediates have it
let LUMA709:f32x3 = f32x3(0.212646, 0.715332, 0.072205);

let NONE:f32 = 65535.0;
# Within EXACT_FULL pixels of the outline's nearest point the distance is the
# sub-pixel one, past EXACT_NONE the flood's, and between them a blend.
let EXACT_FULL:f32 = 2.5;
let EXACT_NONE:f32 = 4.0;

proc unpackSeed(c:f32x4):f32x2 {
    var b:f32x4 = floor(c * 255.0 + 0.5);
    return f32x2(b.x * 256.0 + b.y, b.z * 256.0 + b.w);
}

# Upper arc of a unit circle, spelled sqrt((2-t)*t) as macOS 27 does.
proc lensCurve(t:f32):f32 {
    t = clamp(t, 0.0, 1.0);
    return clamp(sqrt(max((2.0 - t) * t, 0.0)), 0.0, 1.0);
}
proc refractLobe(d:f32, amount:f32, invH:f32, offset:f32):f32 {
    return amount - lensCurve(clamp((-d - offset) * invH, 0.0, 1.0)) * amount;
}

proc blurLOD(r:f32):f32 {
    r = (r < 2.0) ? (r * 0.5 + 1.0) : r;
    return max(0.0, log2(max(r, TINY)));
}
proc tap(uv:f32x2, radius:f32):f32x4 {
    return sampleLevel(tex, uv, blurLOD(radius));
}

# The face's read. With the backdrop blurred for it (a true Gaussian, made once
# per wallpaper), one bilinear tap. From a mip chain, four reads a level finer
# on a rotated grid, which smooths the blocks one level would show.
proc faceTap(uv:f32x2, radius:f32, texel:f32x2):f32x4 {
    if preBlurred == 1
        return sampleLevel(blurTex, uv, 0.0);
    var lod:f32 = blurLOD(radius);
    if lod < 1.0
        return sampleLevel(tex, uv, lod);
    var s:f32x2 = texel * exp2(lod - 1.0) * 0.75;
    var fine:f32 = lod - 1.0;
    return 0.25 * (sampleLevel(tex, uv + s * f32x2(0.35, 1.0), fine) + sampleLevel(tex, uv + s * f32x2(1.0, -0.35), fine)
                 + sampleLevel(tex, uv + s * f32x2(-0.35, -1.0), fine) + sampleLevel(tex, uv + s * f32x2(-1.0, 0.35), fine));
}

# 4-point piecewise-linear ramp: distance -> blur radius (the transcription's
# orientation, which its author fitted).
proc blurRamp(d:f32, S:f32):f32 {
    var lo:f32x3 = f32x3(blur_dist0, blur_dist1, blur_dist2);
    var hi:f32x3 = f32x3(blur_dist1, blur_dist2, blur_dist3);
    var sp:f32x3 = hi - lo;
    var inv:f32x3 = 1.0 / mix(sp, f32x3(TINY), step(abs(sp), f32x3(TINY)));
    var t:f32x3 = clamp((f32x3(d) - lo) * inv, 0.0, 1.0);
    var w:f32x3 = f32x3(blur_alpha1, blur_alpha2, blur_alpha3) * t;
    return (blur_alpha0 - (w.x + w.y + w.z)) * blur_radius * S;
}

# Degree-7 minimax 0.5*erfc(x) over [-2,2], from the fp16 immediates.
proc erfcHalf(d:f32, invR:f32):f32 {
    var u:f32 = clamp(0.25 * (d * invR) + 0.5, 0.0, 1.0);
    var x:f32 = 4.0 * u - 2.0;
    var x2:f32 = x * x;
    var p:f32 = 0.002954;
    p = p * x2 - 0.034460;
    p = p * x2 + 0.168210;
    p = p * x2 - 0.560550;
    return p * x + 0.5;
}

proc grade(c:f32x4, r0:f32x4, r1:f32x4, r2:f32x4):f32x3 {
    var a:f32 = max(c.a, TINY);
    var rgb:f32x3 = c.rgb / a;
    rgb *= step(f32x3(TINY), abs(rgb));
    return f32x3(dot(rgb, r0.xyz) + r0.w,
                dot(rgb, r1.xyz) + r1.w,
                dot(rgb, r2.xyz) + r2.w);
}

# sdf_key_fill_highlight as decoded from macOS 27.0 (gpui-glass-demo,
# RESEARCH.md): a band `height` deep from `offset` in, with a radial core whose
# softness is 0.75 for the sharp lobe and 1 (linear) for the soft one, both
# edges antialiased; two opposing lobes past the spread's cosine; and the
# rational shoulder lobes / (1 + curve * (1 - lobes)), where the curve is the
# host's 1 / CA amount - 2.
proc keyFill(n:f32x2, depth:f32, height:f32, dir:f32x2, offset:f32, spreadCos:f32, curve:f32, softness:f32, aa:f32, opposite:f32):f32 {
    var z:f32      = depth - offset;
    var ramp:f32   = 1.0 - clamp(z / max(height, 1.0e-4), 0.0, 1.0);
    var core:f32   = mix(ramp > 0.0 ? 1.0 : 0.0, ramp, softness);
    var radial:f32 = core * clamp((height - z) / aa + 0.5, 0.0, 1.0) * clamp(z / aa + 0.5, 0.0, 1.0);
    var facing:f32 = dot(n, dir);
    var lobes:f32x2  = clamp((f32x2(facing, -facing) - f32x2(spreadCos)) / max(1.0 - spreadCos, 1.0e-6), 0.0, 1.0) * radial;
    var shaped:f32x2 = lobes / (1.0 + curve * (1.0 - lobes));
    return shaped.x + opposite * shaped.y;
}

# The bright layer's values an NSGlassEffectView sets on macOS 27.0, through the
# host's conversions: key angle 0 (up) and fill pi (down), here light_dir; the
# sharp lobe a point deep, CA amount 0.5 (curve 0), spread 80 degrees; the soft
# one eight times as deep, amount 0.5 x 0.15 (curve 11 1/3), spread 0.65 of the
# sharp's.
let SHARP_HEIGHT:f32 = 1.0;
let SHARP_CURVE:f32  = 0.0;
let SHARP_SPREAD:f32 = 0.17364818;  # cos(80 degrees)
let SOFT_HEIGHT:f32  = 8.0;
let SOFT_CURVE:f32   = 11.333333;
let SOFT_SPREAD:f32  = 0.6156615;  # cos(52 degrees)
# Vetro's, not Apple's: the edges across the key light catch side_light of it
# in the sharp lobe (a half for the older kinds), so that the edge reads as lit
# glass all round, and never as a dark line between a lit top and bottom.
# Vetro's hairline: the outline itself, a point wide, lit by how squarely it
# faces hairline_dir (both ends of that axis, as Kyant0's highlight is: the top
# left for the older kinds), and never below a third on the edges across it.
let HAIRLINE_WIDTH:f32 = 1.0;
let HAIRLINE_FLOOR:f32 = 0.34;
# A lens is never deeper than this share of the pane's shorter half: on a
# strip as thin as the bar a full bezel would bend all of it.
let LENS_SHARE:f32 = 0.45;
# The body bend at its fullest: at the edge, the face reads this share of its
# half size in toward the centre (a gentle magnifier), on a window's glass only.
let BODY_PUSH:f32 = 0.12;

# vibrant_color_matrix_sover: the face under the mask goes to M * face + b,
# which lifts dark glass more than light (black to 0.147, grey 0.5 to 0.603).
proc brightLayer(color:f32x3, mask:f32):f32x3 {
    var target:f32x3 = f32x3(dot(color, f32x3(1.1201999, -0.1894, -0.019)),
                       dot(color, f32x3(-0.0563, 0.98709995, -0.0191)),
                       dot(color, f32x3(-0.0563, -0.1893, 1.1574))) + f32x3(0.1471);
    return mix(color, clamp(target, 0.0, 1.0), clamp(mask, 0.0, 1.0));
}

# A rectangle with Hyprland's corners: within a corner's square the outline is
# |x|^n + |y|^n = r^n. Signed distance (negative inside) and outward normal.
proc roundedRect(p:f32x2, halfSize:f32x2, radius:f32, power:f32, out dist:f32, out nrm:f32x2) {
    var r:f32 = clamp(radius, 0.0, min(halfSize.x, halfSize.y));
    var n:f32 = max(power, 1.01);
    var q:f32x2 = abs(p) - halfSize + f32x2(r);
    # Along straight edges the distance and normal need no powers.
    if min(q.x, q.y) <= 0.0 {
        dist = max(q.x, q.y) - r;
        nrm = sign(p + f32x2(TINY)) * (q.x > q.y ? f32x2(1.0, 0.0) : f32x2(0.0, 1.0));
        return;
    }
    var m:f32x2 = max(q, f32x2(0.0));
    var corner:f32 = pow(pow(m.x, n) + pow(m.y, n), 1.0 / n);
    dist = corner + min(max(q.x, q.y), 0.0) - r;
    var g:f32x2 = (m.x > 0.0 || m.y > 0.0) ? f32x2(pow(m.x, n - 1.0), pow(m.y, n - 1.0))
                                      : (q.x > q.y ? f32x2(1.0, 0.0) : f32x2(0.0, 1.0));
    var gl:f32 = length(g);
    nrm = gl > TINY ? sign(p + f32x2(TINY)) * g / gl : f32x2(0.0, 1.0);
}

# The layer's own alpha at a point of its box, 0 outside it.
proc alphaAt(p:f32x2):f32 {
    if p.x < 0.0 || p.y < 0.0 || p.x >= boxSize.x || p.y >= boxSize.y
        return 0.0;
    return sample(maskTex, p / boxSize * maskUvScale).a;
}

# Where the outline really crosses the line from c along n, in pixels from c:
# the point at which the layer's own alpha falls to half the body's. The
# flood knows the outline only to the pixel, and a rim a point wide drawn from
# that steps along every curve (2026-11-26: "the corners of all the vetro
# widgets ... look kinda pixelated"); the alpha the layer drew, smoothed at its
# edge by the client, holds the rest. Seven taps from 1.5 inside to 1.5
# outside; NONE when the profile has no crossing there.
proc edgeAlong(c:f32x2, n:f32x2):f32 {
    var body:f32 = max(alphaAt(c - 2.5 * n), maskThreshold);
    var half_:f32 = 0.5 * body;
    var prevT:f32 = -1.5;
    var prevA:f32 = alphaAt(c + prevT * n);
    if prevA < half_
        return NONE;
    for i from 1 until 7 {
        var t:f32 = -1.5 + 0.5 * f32(i);
        var a:f32 = alphaAt(c + t * n);
        if a < half_ {
            var span:f32 = prevA - a;
            return prevT + 0.5 * (span > TINY ? (prevA - half_) / span : 0.5);
        }
        prevT = t;
        prevA = a;
    }
    return NONE;
}

# Signed distance from the outline (negative inside) and the outward normal at
# p: the nearest point of the outline the flood found, which lies half a field
# texel inside it, and near the outline the field's smoother normal. Within a
# few pixels of the outline the distance is measured to the sub-pixel edge
# (edgeAlong) instead, and exact is how much it was.
proc outline(p:f32x2, inside:bool, out dist:f32, out nrm:f32x2, out exact:f32) {
    exact = 0.0;
    var at:i32x2   = clamp(i32x2(floor(p + seedMargin)), i32x2(0), seedHigh);
    var seed:f32x2 = unpackSeed(fetch(seedTex, at, 0));
    if seed.x >= NONE {
        dist = inside ? -1.0e4 : 1.0e4;
        nrm  = f32x2(0.0, 1.0);
        return;
    }
    var d:f32x2     = p - (seed + 0.5 - seedMargin);
    var L:f32     = length(d);
    var halfT:f32 = 0.5;
    dist = inside ? -(L + halfT) : (L - halfT);
    var outward:f32x2 = L > TINY ? (inside ? -d : d) / L : f32x2(0.0);
    # The field weight vanishes at three pixels. Past the precision band
    # neither the normal nor the distance needs the mask profile.
    if L >= EXACT_NONE {
        var magnitude:f32 = length(outward);
        nrm = magnitude > TINY ? outward / magnitude : f32x2(0.0, 1.0);
        return;
    }
    var inward:f32x2  = sampleLevel(fieldTex, (p + fieldMargin) * invFieldSize, 0.0).rg * 2.0 - 1.0;
    var l2:f32     = dot(inward, inward);
    var near:f32   = l2 > 1.0e-4 ? 1.0 - smoothstep(1.0, 3.0, L) : 0.0;
    var n:f32x2 = mix(outward, l2 > 1.0e-4 ? -inward * inversesqrt(l2) : outward, near);
    var nl:f32 = length(n);
    nrm = nl > TINY ? n / nl : f32x2(0.0, 1.0);

    var trust:f32 = 1.0 - smoothstep(EXACT_FULL, EXACT_NONE, L);
    if trust > 0.0 {
        var c:f32x2 = seed + 0.5 - seedMargin;
        var e:f32 = edgeAlong(c, nrm);
        if e < NONE {
            dist  = mix(dist, dot(p - c, nrm) - e, trust);
            exact = trust;
        }
    }
}

proc finishFace(face:f32x3):f32x3 {
    # 7b. Vetro's colour and tint: what is behind saturated, as Apple's glass
    #     makes it, then the face toward a dark glass colour, further over a
    #     bright backdrop, so that text on the glass reads on any wallpaper
    if abs(saturation - 1.0) > 0.001 {
        var grey:f32 = dot(face, LUMA709);
        face = max(mix(f32x3(grey), face, saturation), f32x3(0.0));
    }
    if tint_amount > 0.0 || tint_adaptive > 0.0 {
        var L:f32 = dot(face, LUMA709);
        var amount:f32 = clamp(tint_amount + tint_adaptive * max(L - 0.12, 0.0), 0.0, 0.9);
        face = mix(face, tint, amount);
    }
    # 7c. Vetro's inner light (iOS 27): the glass gives off light of its own,
    #     the bright layer's matrix over the whole face, so it lifts off a dark
    #     backdrop instead of blending into it
    if lift > 0.0
        face = brightLayer(face, lift);

    return face;
}

proc main() {
    var p:f32x2     = quadOrigin + v_texcoord * quadSize;
    var S:f32     = pointScale;
    var texel:f32x2 = 1.0 / pageSize;
    var uv:f32x2    = (p - pageOrigin) * texel;

    # How much of this pixel the layer drew as pane: the share of the way from
    # half the cut-off to the cut-off past it, so that a dim around a card
    # (under half the cut-off) is never glass.
    var drawn:f32;
    var dist:f32; var nrm:f32x2;
    var maskOpacity:f32 = 1.0;
    if analytic != 0 {
        roundedRect(p - rectCenter, rectHalf, rectRadius, rectPower, dist, nrm);
        drawn = clamp(0.5 - dist, 0.0, 1.0);
        if analytic == 2 {
            # Keep the real card silhouette as it scales and fades. The
            # analytical outline supplies only the lens and its lighting.
            maskOpacity = clamp(alphaAt(p) / max(2.0 * maskThreshold, EPS), 0.0, 1.0);
            drawn = 1.0;
        }
    } else {
        var own:f32 = alphaAt(p);
        drawn = clamp((own - 0.5 * maskThreshold) / max(maskThreshold, EPS), 0.0, 1.0);
        var exact:f32;
        outline(p, own >= maskThreshold, dist, nrm, exact);
        drawn = mix(drawn, clamp(0.5 - dist, 0.0, 1.0), exact);
    }

    # Compute derivatives before splitting lanes. Where the lens is flat,
    # the displacement is exactly zero and all three channels coincide.
    var aaWidth:f32 = max(widthOf(dist), 0.5);
    var reach:f32 = max(SOFT_HEIGHT, rim_glow_depth) * S + aaWidth;
    if analytic == 0 && drawn == 1.0 && -dist >= reach && -dist * (inner_refraction_inv_height / S) >= 1.0
        && shadow_opacity == 0.0 && ring_shadow_opacity == 0.0 && refraction_opacity == 0.0
        && edge_bleed_amount == 0.0 && holding_tone_opacity == 0.0
        && blur_fill_normal_opacity == 0.0 && blur_fill_lighten_opacity == 0.0 && blur_fill_darken_opacity == 0.0 {
        if opacity < TINY { discard; }
        var base:f32x4 = faceTap(uv, blurRamp(dist, S), texel);
        var graded:f32x3 = grade(base, face_cm0, face_cm1, face_cm2) * face_opacity;
        fragColor = f32x4(clamp(finishFace(graded), 0.0, 1.0) * opacity, opacity);
        return;
    }

    var rot:f32x2  = f32x2(dot(nrm, f32x2(1.0, 0.0)), dot(nrm, f32x2(0.0, 1.0)));
    var disp:f32x2 = f32x2(dot(rot, displacement_mat.xy), dot(rot, displacement_mat.zw));

    var outRGB:f32x3 = f32x3(0.0);
    var cover:f32  = 0.0;

    # 1. shadow, then ring shadow: macOS 27 draws these first, and the face's
    #    colour matrix then works on a surface that carries them
    if shadow_opacity > 0.0 {
        var smag:f32 = refractLobe(dist, shadow_amount * S, shadow_inv_height / S, shadow_dist_offset);
        var scol:f32x4 = tap(uv + (smag * disp + shadow_offset) * texel, shadow_blur_radius * S);
        var sh:f32x3   = grade(scol, shadow_cm0, shadow_cm1, shadow_cm2) * shadow_contribution;
        var smask:f32 = erfcHalf(dist, shadow_inv_radius / S) * shadow_opacity * step(0.0, dist);
        outRGB = mix(outRGB, sh, smask);
        cover  = max(cover, smask * shadow_face_opacity);
    }
    if ring_shadow_opacity > 0.0 {
        var invR:f32  = 1.0 / max(ring_shadow_radius * S, TINY);
        var d:f32     = -dist - ring_shadow_offset.x;
        var inner:f32 = d * invR;
        var outer:f32 = inner + (ring_shadow_stroke_width * S) * invR;
        let INV_SQRT2:f32 = 0.70710678;
        var ring:f32 = clamp(erfcHalf(inner * INV_SQRT2, 1.0) - erfcHalf(outer * INV_SQRT2, 1.0), 0.0, 1.0)
                   * ring_shadow_opacity * clamp(ring_shadow_mask, 0.0, 1.0);
        outRGB *= (1.0 - ring);
    }

    # 2. the face: inner refraction and the blur ramp. The lens is kept within
    #    the pane: its depth (and its push with it) shrinks on a thin pane.
    var halfMin:f32   = analytic == 1 ? min(rectHalf.x, rectHalf.y) : 0.5 * min(boxSize.x, boxSize.y);
    var lensDepth:f32 = 1.0 / max(inner_refraction_inv_height, TINY);
    var lensScale:f32 = clamp(LENS_SHARE * halfMin / max(lensDepth * S, TINY), 0.05, 1.0);
    var innerMag:f32 = edgeless == 1 ? 0.0 : refractLobe(dist, inner_refraction_amount * lensScale * S, inner_refraction_inv_height / (lensScale * S), 0.0);
    # 2a. Vetro's body bend: a window's whole face as a thick sheet curved
    #     gently over it, flat at the centre and bending more toward each edge
    #     (q * |q| along each axis), so that a big window is glass all through
    #     and not a blur inside a band of lens. The read moves toward the
    #     centre, as through a magnifier, and never past the outline.
    var bodyShift:f32x2 = f32x2(0.0);
    if body_bend > 0.0 && analytic == 1 && edgeless == 0 {
        var q:f32x2 = clamp((p - rectCenter) / max(rectHalf, f32x2(1.0)), -1.0, 1.0);
        bodyShift = -body_bend * BODY_PUSH * rectHalf * q * abs(q);
    }
    var faceUV:f32x2   = uv + (innerMag * disp + bodyShift) * texel;
    var faceLod:f32  = blurRamp(innerMag + dist, S);
    var faceCol:f32x4  = faceTap(faceUV, faceLod, texel);

    # 3. chromatic aberration: 7 taps, 3 forward feeding red and green, 4 back
    #    feeding green and blue, weights normalised to exactly 1
    # Outside its band the offset is nothing and the seven reads are one: they
    # are made only where they would differ by half a pixel or more.
    var offA:f32x2 = f32x2(0.0);
    if aberration_amount > 0.0 && edgeless == 0 {
        var rotA:f32x2  = f32x2(dot(nrm, f32x2(aberration_dir.x, -aberration_dir.y)),
                          dot(nrm, f32x2(aberration_dir.y,  aberration_dir.x)));
        var dispA:f32x2 = f32x2(dot(rotA, displacement_mat.zw), dot(rotA, displacement_mat.xy));
        offA = dispA * refractLobe(dist, aberration_amount * lensScale * S, inner_refraction_inv_height / (lensScale * S), 0.0);
    }
    if dot(offA, offA) >= 0.25 {
        var acc:f32x3 = f32x3(0.0); var aSum:f32 = 0.0;
        var w:f32 = 1.0;
        for i from 0 until 3 {
            var s:f32x4 = faceTap(faceUV + offA * w * texel, faceLod, texel);
            var a:f32 = max(s.a, TINY);
            acc.r += (s.r / a) * w;
            acc.g += (s.g / a) * (1.0 - w);
            aSum  += s.a;  w -= 1.0 / 3.0;
        }
        # At zero displacement the reverse sweep reads the face we already have.
        acc.g += faceCol.g / max(faceCol.a, TINY);
        aSum += faceCol.a;
        var st:f32 = 1.0 / 3.0;
        for i from 1 until 4 {
            var s:f32x4 = faceTap(faceUV - offA * st * texel, faceLod, texel);
            var a:f32 = max(s.a, TINY);
            acc.g += (s.g / a) * (1.0 - st);
            acc.b += (s.b / a) * st;
            aSum  += s.a;  st += 1.0 / 3.0;
        }
        acc *= f32x3(0.5, 1.0 / 3.0, 0.5);
        faceCol = f32x4(acc, aSum * (1.0 / 7.0));
    }

    # 4. blur fill (new in 27): lighten, darken and base partition unity, then
    #    a lerp toward the plain fill
    if blur_fill_normal_opacity > 0.0 || blur_fill_lighten_opacity > 0.0 || blur_fill_darken_opacity > 0.0 {
        var base:f32x3 = grade(faceCol, face_cm0, face_cm1, face_cm2);
        var fill:f32x3 = grade(tap(uv, blur_fill_blur_radius * pointScale), face_cm0, face_cm1, face_cm2);
        var wBase:f32 = 1.0 - blur_fill_lighten_opacity - blur_fill_darken_opacity;
        var mixed:f32x3  = blur_fill_lighten_opacity * max(base, fill)
                    + blur_fill_darken_opacity  * min(base, fill)
                    + wBase * base;
        faceCol.rgb = mix(mixed, fill, clamp(blur_fill_normal_opacity, 0.0, 1.0));
        faceCol.a = 1.0;
    }

    # 5. outer refraction, cross-faded across the threshold band
    var outerMag:f32 = refraction_opacity > 0.0
        ? refractLobe(dist, outer_refraction_amount * S, outer_refraction_inv_height / S, 0.0) : 0.0;
    # deep inside both lobes are nothing, and the outer read would be the face's
    if refraction_opacity > 0.0 && abs(outerMag - innerMag) >= 0.25 {
        var outerCol:f32x4 = tap(uv + outerMag * disp * texel, blurRamp(outerMag + dist, S));
        var span:f32 = refraction_threshold1 - refraction_threshold0;
        var t:f32 = clamp((dist - refraction_threshold0) / (abs(span) < TINY ? TINY : span), 0.0, 1.0);
        faceCol = mix(faceCol, outerCol, t * refraction_opacity);
    }

    var face:f32x3 = grade(faceCol, face_cm0, face_cm1, face_cm2) * face_opacity;

    # 6. the background's key and fill (macOS 27, decoded): a rim of two
    #    opposing lobes a point outside the face, which darkens what is there
    #    by the colour bias through 1 + bias * H * (3 - 2 * colour). It lies
    #    beyond the outline, so it is worked out here and laid down in 10.

    var rimDark:f32 = 0.0;
    if key_fill_highlight_color_bias < 0.0 && dist > -aaWidth {
        var H:f32 = keyFill(nrm, -dist, key_fill_highlight_height * pointScale, key_fill_highlight_dir,
                          key_fill_highlight_effect_offset * pointScale, key_fill_highlight_spread,
                          key_fill_highlight_amount, 0.75, aaWidth, 1.0);
        var under:f32 = dot(sampleLevel(tex, uv, 0.0).rgb, LUMA709);
        rimDark = clamp(-key_fill_highlight_color_bias * H * (3.0 - 2.0 * under), 0.0, 1.0);
    }

    # 7. edge bleed: its band grows toward the centre
    # only within its band of the edge
    var bleedBand:f32 = edge_bleed_amount > 0.0
        ? (1.0 - smoothstep(edge_bleed_dist0 * S, edge_bleed_dist1 * S, -dist)) * edge_bleed_opacity : 0.0;
    if bleedBand > 1.0 / 512.0 {
        var bt:f32   = clamp(-dist * (edge_bleed_inv_height / S), 0.0, 1.0);
        var bmag:f32 = (edge_bleed_amount - lensCurve(bt) * edge_bleed_amount) * S;
        var bleed:f32x3 = grade(tap(uv + bmag * disp * texel, edge_bleed_blur_radius * S), bleed_cm0, bleed_cm1, bleed_cm2);
        bleed = bleed * bleed_darken.x + f32x3(bleed_darken.y);
        face = mix(face, bleed, bleedBand);
    }

    face = finishFace(face);

    # 8. macOS 27's bright layer: a sharp lobe a point wide and a soft one
    #    eight wide, keyed from above and filled from below, one mask for both,
    #    and through it the face goes to vibrantColorMatrix of itself
    if bright_layer > 0.0 && edgeless == 0 && dist < aaWidth && -dist < SOFT_HEIGHT * pointScale + aaWidth {
        var depth:f32 = -dist;
        var across:f32x2 = f32x2(-light_dir.y, light_dir.x);
        var mask:f32  = keyFill(nrm, depth, SHARP_HEIGHT * pointScale, light_dir, 0.0, SHARP_SPREAD, SHARP_CURVE, 0.75, aaWidth, 1.0)
                    + keyFill(nrm, depth, SOFT_HEIGHT * pointScale, light_dir, 0.0, SOFT_SPREAD, SOFT_CURVE, 1.0, aaWidth, 1.0)
                    + side_light * keyFill(nrm, depth, SHARP_HEIGHT * pointScale, across, 0.0, SHARP_SPREAD, SHARP_CURVE, 0.75, aaWidth, 1.0);
        face = brightLayer(face, mask * lightGain * bright_layer);
    }

    # 8a. Vetro's glow: light inside the edge, falling off over its depth,
    #     strongest where the edge faces the light, as on a thick pane of glass
    if rim_glow > 0.0 && edgeless == 0 && dist < aaWidth && -dist < rim_glow_depth * pointScale + aaWidth {
        var g:f32      = 1.0 - smoothstep(0.0, rim_glow_depth * pointScale, -dist);
        var facing:f32 = abs(dot(nrm, hairline_dir));
        face += f32x3(rim_glow * g * g * mix(0.25, 1.0, facing * facing) * lightGain);
    }

    # 8b. Vetro's hairline, white added along the outline where it meets the light
    if hairline > 0.0 && edgeless == 0 && dist < aaWidth && -dist < HAIRLINE_WIDTH * pointScale + aaWidth {
        var edge:f32   = 1.0 - smoothstep(0.0, HAIRLINE_WIDTH * pointScale, -dist);
        var facing:f32 = abs(dot(nrm, hairline_dir));
        var lit:f32    = mix(HAIRLINE_FLOOR, 1.0, facing * facing);
        face += f32x3(hairline * edge * lit * lightGain);
    }

    # 9. over the shadow layer; the edge's antialiasing is the layer's own
    var aa:f32 = drawn;
    outRGB = mix(outRGB, face, aa);
    cover  = max(cover, aa);

    # 10. SDR holding tone
    if holding_tone_opacity > 0.0 {
        var hold:f32 = erfcHalf(dist - sdr_shadow_dist0 * S, sdr_shadow_inv / S);
        var L:f32 = dot(outRGB, LUMA709);
        outRGB = mix(outRGB, f32x3(L), holding_tone_opacity * hold);
    }

    # 11. the dark rim beside the face: black over what is there, as much as
    #     the bias takes away
    var rim:f32   = rimDark * (1.0 - cover);
    var alpha:f32 = (cover + rim) * opacity * maskOpacity;
    if alpha < TINY
        discard;
    # outRGB is the face weighted by its coverage already (it was mixed over black)
    fragColor = f32x4(clamp(outRGB, 0.0, 1.0) * opacity * maskOpacity, alpha);
}
}
