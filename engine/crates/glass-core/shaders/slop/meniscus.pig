fragment {
uniform tex:image2d;  # frosted copy of what lies behind this pane; or, layered, its cloud
uniform fieldTex:image2d;  # rg inward normal, b blurred coverage
uniform maskTex:image2d;  # the layer's surface, premultiplied
uniform lensTable:image2d;  # LensModel::buildLensTable
uniform fitTex:image2d;  # per cell of the pane map: its pane's short side over four bezel widths, at most 1

uniform quadOrigin:f32x2;  # box-local device pixels of the quad's top left
uniform quadSize:f32x2;
uniform boxSize:f32x2;  # layer box, device pixels
uniform maskUvScale:f32x2;  # box uv to surface texture uv
uniform fieldMargin:f32x2;  # device pixels of field left and above the box
uniform invFieldSize:f32x2;  # 1 / device pixels the field spans
uniform invFitSize:f32x2;  # 1 / device pixels the fit texture spans
uniform frostOrigin:f32x2;  # box-local device pixels of the frost texture's top left
uniform invFrostSize:f32x2;  # 1 / device pixels the frost texture spans
uniform frostUvLow:f32x2;  # centre of the first and last frost texel that hold data
uniform frostUvHigh:f32x2;

uniform maskThreshold:f32;  # alpha from which the layer's pixels are pane
uniform maskFeather:f32;  # alpha range above it over which a faint pane gets its glass
uniform interiorCoverage:f32;  # blurred coverage above which the lens has ended
uniform solidCoverage:f32;  # blurred coverage above which a pixel is whole pane, well clear of the outline
uniform outerCoverage:f32;  # blurred coverage of a point a pixel and a half outside the outline
uniform rimCoverage:f32;  # blurred coverage below which a pixel can be on the rim line

uniform bezelWidth:f32;  # rim width of the whole lens, device pixels
uniform thickness:f32;  # slab thickness of the whole lens, device pixels
uniform thicknessPerFit:f32;  # slab thickness that brings the bend to the centre line of a pane of fit 1
uniform deviationScale:f32;  # the table's scale times the refraction multiplier
uniform tableTexels:f32;  # texels in a row of the lens table
uniform dispersive:i32;  # 1 when red and blue bend differently from green
uniform opacity:f32;  # glass_opacity times the layer's fade

uniform faceApplied:i32;  # 1 when the frost already holds the face (it was blurred)
uniform layered:i32;  # 1 when the frost is the current material's two copies
uniform noiseStrength:f32;

uniform lightDirection:f32x2;  # unit vector from the pane toward the light, y down
uniform lightIntensity:f32;
uniform counterLight:f32;
uniform rimWidth:f32;  # device pixels
uniform rimGlow:f32;
uniform innerShadow:f32;

# The current material's rim (crate::material): each term is off at 0.
uniform rimLight:f32;  # strength of the lobes of light at the two ends of the light's axis
uniform rimShade:f32;  # strength of the dark hairline on the outline
uniform rimShadeEnds:f32;  # share of the hairline left at the ends of the axis
uniform edgeAbsorption:f32;  # how much the rim's glass darkens what it shows
uniform third:f32;  # device pixels in a third of a point, which the rim's lengths are counted in

input v_texcoord:f32x2;
output fragColor:f32x4;

let LUMA:f32x3 = param LUMA;

use LAYERED;

# hash12 from "Hash without Sine" (Dave Hoskins)
proc pixelHash(p:f32x2):f32 {
    var p3:f32x3 = fract(f32x3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

# The layer's own alpha at a point of its box, 0 outside it.
proc alphaAt(p:f32x2):f32 {
    if p.x < 0.0 || p.y < 0.0 || p.x >= boxSize.x || p.y >= boxSize.y
        return 0.0;
    return sample(maskTex, p / boxSize * maskUvScale).a;
}

proc frostAt(p:f32x2):f32x3 {
    var frost:f32x3 = sample(tex, clamp((p - frostOrigin) * invFrostSize, frostUvLow, frostUvHigh)).rgb;
    return layered == 1 ? layeredFrost(p, frost) : frost;
}

proc main() {
    var p:f32x2     = quadOrigin + v_texcoord * quadSize;
    var field:f32x4 = sample(fieldTex, (p + fieldMargin) * invFieldSize);
    var v:f32     = field.b;

    var inward:f32x2 = field.rg * 2.0 - 1.0;
    var length2:f32 = dot(inward, inward);
    inward = length2 > 1e-6 ? inward * inversesqrt(length2) : f32x2(0.0);

    # How much of this pixel is pane. Well inside a pane all of it, and far
    # outside none: the layer's own alpha is read only near the outline. There
    # the pixel's alpha over the alpha two pixels further in is the share of the
    # pixel the layer covered when it drew its edge, whatever the alpha of its
    # fill, so the glass ends as smoothly as the layer does. A stroke or a glyph
    # much thinner than the blur stays under a tenth of full coverage, where even
    # the tip of a sharp corner has more: it is drawn on the layer, not a pane.

    # A layer may draw something fainter than a pane around it: a dim over the
    # whole screen behind a menu, or its own soft shadow. That is not pane, so
    # the alpha found beyond the rim line, when it is under the threshold, is
    # taken off both before the share is worked out: the glass then ends on the
    # card's outline, and the dim beside it lies on the bare page.
    var coverage:f32 = 0.0;
    var solid:f32    = 1.0;  # the layer's alpha just inside this pixel, for the rim line
    var beside:f32   = 0.0;  # the layer's alpha just outside the pane
    if v >= solidCoverage {
        coverage = 1.0;
    } else if v > 0.09 {
        var own:f32 = alphaAt(p);
        if own >= 0.5 * maskThreshold {
            solid = max(alphaAt(p + inward * 2.0), own);
            var outside:f32 = alphaAt(p - inward * (rimWidth + 1.5));
            beside = outside < maskThreshold ? min(outside, own) : 0.0;
            var share:f32 = clamp((own - beside) / max(solid - beside, param ALPHA_SPAN_FLOOR), 0.0, 1.0);
            if own >= maskThreshold
                coverage = smoothstep(0.10, 0.18, v) * share;
            else if v >= outerCoverage && solid >= maskThreshold
                coverage = share;
            # a pane whose own fill is faint gets glass in proportion
            if maskFeather > 0.0
                coverage *= clamp((solid - maskThreshold) / maskFeather, 0.0, 1.0);
        }
    }

    # Beside the pane there is only its shadow, which shadow.frag has drawn already.
    if coverage <= 0.0
        discard;

    # Refraction. In the rim the ray that reaches the eye left the page further
    # inside the pane, by (B h(t) + T) times the tangent of its lean (LensModel.hpp).
    # A pane too small for the whole lens refracts with one that fits it: the rim
    # at most a quarter of its short side, the bend at most to its centre line.
    var color:f32x3;
    var band:f32 = 1.0;
    var fit:f32  = 1.0;
    if v < interiorCoverage {
        # how far inside the outline, in bezel widths of the whole lens
        var depth:f32 = sample(lensTable, f32x2(sqrt(clamp(2.0 * (1.0 - v), 0.0, 1.0)), param LENS_ROW_DEPTH)).r;
        fit  = max(sample(fitTex, (p + fieldMargin) * invFitSize).r, param FIT_FLOOR);
        band = clamp(depth / fit, 0.0, 1.0);
    }
    if band < 1.0 {
        var lens:f32x4 = sample(lensTable, f32x2((band * (tableTexels - 1.0) + 0.5) / tableTexels, param LENS_ROW_LEAN));
        var bend:f32x3 = (bezelWidth * fit * lens.a + min(thickness, thicknessPerFit * fit)) * deviationScale * lens.rgb;
        if dispersive == 1 {
            color.r = frostAt(p + inward * bend.r).r;
            color.g = frostAt(p + inward * bend.g).g;
            color.b = frostAt(p + inward * bend.b).b;
        } else {
            color = frostAt(p + inward * bend.g);
        }
    } else {
        color = frostAt(p);
    }

    # The face, where the frost pass has not applied it already (frostblur.frag).
    if faceApplied == 0
        color = faceOf(color);

    if noiseStrength > 0.001
        color += (pixelHash(floor(p)) - 0.5) * noiseStrength * 0.1;

    # The rim. edge is 1 on the outline and falls to 0 a bezel inside it.
    var edge:f32 = clamp(2.0 * (1.0 - v), 0.0, 1.0);
    if edge > param EDGE_FLOOR {
        # both walls along the light's axis catch it, the far one by counterLight
        var facing:f32 = dot(-inward, lightDirection);
        var lit:f32    = facing * facing * (facing > 0.0 ? 1.0 : counterLight);
        var glow:f32   = edge * edge * edge;
        # a line rimWidth wide: pixels whose neighbour that far outward is no longer pane
        var line:f32   = v < rimCoverage
            ? 1.0 - clamp((alphaAt(p - inward * rimWidth) - beside) / max(max(solid, maskThreshold) - beside, param ALPHA_SPAN_FLOOR), 0.0, 1.0)
            : 0.0;
        color *= 1.0 - innerShadow * glow;
        color += lightIntensity * lit * (line + rimGlow * glow);

        # The current material's rim, measured against the system's own control
        # (liquid_glass_render.frag of liquid_glass_widgets, see NOTICE). The line is
        # a hairline: the page as it is just outside the pane, neither frosted nor
        # tinted, a fixed step darker across the light's axis, which is how the
        # system's outline stays the same step under any page. Just inside it, at
        # the two ends of the axis, a lobe of light: a sharp core and a soft tail a
        # few points into the body, fainter over a bright body. And the rim's glass
        # itself darkens a little what it shows, more on the far side than the lit.
        if rimShade > 0.0 || rimLight > 0.0 || edgeAbsorption > 0.0 {
            # the same axis seen from the wall: 1 where the wall faces the light
            var along:f32 = facing;
            if edgeAbsorption > 0.0 && band < 1.0 {
                # the glass of a quarter-circle rim, thick at the outline and gone where the pane is flat
                var rise:f32  = sqrt(max(0.0, 1.0 - (1.0 - band) * (1.0 - band)));
                var glass:f32 = 1.0 - sqrt(max(0.0, 1.0 - (1.0 - rise) * (1.0 - rise)));
                color *= max(0.0, 1.0 - sqrt(glass) * edgeAbsorption * mix(1.4, 0.6, along * 0.5 + 0.5));
            }
            var hairline:f32 = rimShade > 0.0 ? line : 0.0;
            if hairline > 0.0
                color = mix(color, shadeOf(sharpAt(p - inward * (param HAIRLINE_READ * third))), hairline);
            if rimLight > 0.0 {
                var lobe:f32  = pow(max(along, 0.0), 3.0) + param RIM_OPPOSITE * pow(max(-along, 0.0), 3.0);
                # device pixels inside the outline, then thirds of a point past the inset.
                # The lobes begin where the hairline has ended: three quarters of a point
                # in, and on a coarse screen no nearer than a pixel past the line's width,
                # so that the brightest of the light is not spent under the line.
                var inside:f32 = band * fit * bezelWidth;
                var inset:f32  = max(0.0, inside - max(param RIM_INSET * third, rimWidth + 1.0)) / max(third, 1e-3);
                var ease:f32   = pow(1.0 - clamp(dot(color, LUMA), 0.0, 1.0), param RIM_LUMA_POWER);
                color += rimLight * lobe * ease * (param RIM_CORE.x * exp(-inset / param RIM_CORE.y) + param RIM_TAIL.x * exp(-inset / param RIM_TAIL.y)) * (1.0 - hairline);
            }
            if hairline > 0.0 {
                var across:f32 = pow(max(1.0 - along * along, 0.0), param HAIRLINE_POWER);
                color = max(color - rimShade * param HAIRLINE_SHADE * mix(rimShadeEnds, 1.0, across) * hairline, 0.0);
            }
        }
    }

    color = clamp(color, 0.0, 1.0);

    # Premultiplied, for Hyprland's (ONE, ONE_MINUS_SRC_ALPHA) blend: where the pane
    # covers a pixel only in part, the shadow drawn before shows through the rest.
    var glassAlpha:f32 = coverage * opacity;
    fragColor        = f32x4(color * glassAlpha, glassAlpha);
}
}
