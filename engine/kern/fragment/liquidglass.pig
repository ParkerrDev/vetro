fragment {
#
# Apple-style Liquid Glass Fragment Shader, Thick-glass refraction model
#
# The window is modeled as a thick convex glass slab:
# - Center: flat surface → clean frosted blur, no distortion
# - Edges: curved surface → refraction pulls in content from beyond
# the window boundary, creating natural color bleeding
#
# Rendering layers:
# 1. Edge refraction via smooth outward direction (optionally along the edges,
# optionally rim-only) + exponential proximity
# 2. Chromatic aberration (per-channel refraction scale)
# 3. Edge raw-sample blend for vivid color pickup
# 4. Subtle center dome lens magnification
# 5. Frosted tint (brightness boost + desaturation)
# 6. Configurable color tint overlay, then frosted grain
# 7. Bevel (thin lit line at the edge)
# 8. Fresnel edge glow (white or tinted by the background)
# 9. Specular highlight (top)
# 10. Inner shadow (bottom rim)
#

uniform tex:image2d;
uniform fullSize:f32x2;
uniform invFullSize:f32x2;  # = 1.0 / fullSize, hoisted out of the per-pixel divisions below
uniform radii:f32x4;  # per-corner radius: top-left, top-right, bottom-right, bottom-left
uniform uvPadding:f32x2;

uniform refractionStrength:f32;
uniform noiseStrength:f32;
uniform chromaticAberration:f32;
uniform fresnelStrength:f32;
uniform specularStrength:f32;
uniform glassOpacity:f32;
uniform edgeThickness:f32;
uniform invBezelWidthPx:f32;  # = 1.0 / (edgeThickness * minDim), hoisted per-draw
uniform tintColor:f32x3;
uniform tintAlpha:f32;
uniform lensDistortion:f32;
uniform lensMaxPx:f32;  # = lensDistortion * minDim * 0.006, hoisted per-draw
uniform brightness:f32;
uniform contrast:f32;
uniform saturation:f32;
uniform vibrancy:f32;
uniform vibrancyDarkness:f32;
uniform adaptiveDim:f32;
uniform adaptiveBoost:f32;
uniform tonePeakAt:f32;  # where the dim and boost first stop rising (glass_tone_peak)
uniform tonePeak:f32;  # and the luminance they come to there
uniform roundingPower:f32;
uniform invRoundingPower:f32;  # = 1.0 / roundingPower, hoisted per-draw
uniform refractionFlow:f32;
uniform refractionSpread:f32;
uniform fresnelTint:f32;
uniform bevelStrength:f32;
uniform bevelSize:f32;
uniform monitorScale:f32;
uniform fresnelColor:f32x3;
uniform fresnelColorAlpha:f32;
uniform bevelColor:f32x3;
uniform bevelColorAlpha:f32;
uniform bevelTint:f32;
uniform bevelAngle:f32;
uniform bevelShadow:f32;
uniform specularAngle:f32;

uniform maskTex:image2d;
uniform useMask:i32;
uniform maskUVOffset:f32x2;
uniform maskUVScale:f32x2;
uniform maskAlphaThreshold:f32;
uniform maskCoverage:f32;  # alpha mask: glass fades in over this alpha range above the threshold (0 = hard mask)
uniform maskMode:i32;  # 0 = alpha threshold, 1 = protocol region
uniform regionRectCount:i32;  # 0..64
uniform regionRects:f32x4[64];  # box-local pixels: xy = offset from box top-left, zw = size

# Subsurface item glass only: the rounded-box SDF (getCornerSDF below) is
# evaluated over this sub-rect of the drawn box instead of the full box,
# the item's blur-region extents, which can be smaller than its own surface
# box (e.g. a capsule pill inside a wider hit-test area). Box-local pixels,
# same space as regionRects. Windows and alpha-mask layers pass offset (0,0)
# and size == fullSize, so the SDF is unchanged from the old whole-box math.
uniform glassBoxOffsetPx:f32x2;
uniform glassBoxSizePx:f32x2;

# Maps this fragment's own box UV into the sample texture's normalized space
# before uvPadding is applied. Identity (offset 0, scale 1) unless the sample
# texture covers a smaller area than this box, PROTOCOL_REGION layers only,
# where the background is only ever sampled/blurred inside the blur region's
# bounding box (see GlassRenderer::sampleBackground callers in GlassLayerSurface.cpp).
uniform sampleUVOffset:f32x2;
uniform sampleUVScale:f32x2;

# The current material on a window's pane (the model's layered.glsl says what
# each term is; the numbers come from the model through these). tex is then
# the page as it is, at half resolution, and cloudTex its wide soft copy over
# the same rectangle.
uniform layered:i32;
uniform cloudTex:image2d;
uniform lFrost:f32x2;  # share of the cloud over the held page; how far the page is held from the cloud, signed
uniform lTone:f32x4;  # saturation, how much it follows the page, the shade over what is bright, the tint's share
uniform lTint:f32x3;
uniform lRim:f32x4;  # strength of the lobes of light, of the hairline, what is left of the hairline at the ends, absorption
uniform lLens:f32x3;  # width of the rim and reach of the bend on the outline, device pixels; device pixels in a third of a point
uniform lLight:f32x2;  # toward the light, y down
uniform lK:f32[12];  # the rim's measured constants (glass_rim_constants), in the order of that structure

input v_texcoord:f32x2;
output fragColor:f32x4;

# ============================================================================
# TEXTURE SAMPLING (window UV -> padded texture UV)
# ============================================================================

# Box UV -> sample-texture-local UV (undoes sampleUVOffset/uvScale's
# shrink before the padding remap below sees it).
proc toSampleBoxUV(wuv:f32x2):f32x2 {
    return (wuv - sampleUVOffset) / sampleUVScale;
}

proc toTexUV(wuv:f32x2):f32x2 {
    return wuv * (1.0 - 2.0 * uvPadding) + uvPadding;
}

proc sampleBlurred(wuv:f32x2):f32x4 {
    var tuv:f32x2 = toTexUV(toSampleBoxUV(wuv));
    return sample(tex, clamp(tuv, 0.001, 0.999));
}

proc sampleCloud(wuv:f32x2):f32x3 {
    var tuv:f32x2 = toTexUV(toSampleBoxUV(wuv));
    return sample(cloudTex, clamp(tuv, 0.001, 0.999)).rgb;
}

# hash12 from "Hash without Sine" (Dave Hoskins), tuned for integer pixel coordinates
proc pixelHash(p:f32x2):f32 {
    var p3:f32x3 = fract(f32x3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

# ============================================================================
# SDF
# ============================================================================

proc lpNorm(v:f32x2, p:f32, invP:f32):f32 {
    # Exact identity: pow(x^2+y^2, 0.5) == length(v) when p == 2.0 (the
    # Hyprland default). Native sqrt is a single correctly-rounded hardware
    # op vs. two pow()s (exp2/log2-based) + a third pow() for the outer root.
    if (p == 2.0) return length(v);
    return pow(pow(abs(v.x), p) + pow(abs(v.y), p), invP);
}

# Quadrant lookup for the per-corner radius. p is measured from the box
# center (as getRoundedBoxSDF/getBevelSDF compute it below): negative y is
# the top half (v_texcoord grows downward, see the specular highlight's
# 1.0 - uv.y), negative x is the left half. cornerRadii is (top-left,
# top-right, bottom-right, bottom-left).
proc pickCornerRadius(p:f32x2, cornerRadii:f32x4):f32 {
    var top:f32    = p.x < 0.0 ? cornerRadii.x : cornerRadii.y;
    var bottom:f32 = p.x < 0.0 ? cornerRadii.w : cornerRadii.z;
    return p.y < 0.0 ? top : bottom;
}

# posPx/boxSizePx: pixel-space position relative to (and size of) the box the
# SDF is measured against, the glass box (see glassBoxOffsetPx/SizePx above),
# not necessarily the fragment's full drawn box.
proc getRoundedBoxSDF(posPx:f32x2, boxSizePx:f32x2, cornerRadii:f32x4):f32 {
    var p:f32x2 = posPx - boxSizePx * 0.5;
    var halfSize:f32x2 = boxSizePx * 0.5;
    var r:f32 = pickCornerRadius(p, cornerRadii);
    var clampedR:f32 = min(r, min(halfSize.x, halfSize.y));
    var q:f32x2 = abs(p) - halfSize + clampedR;
    return min(max(q.x, q.y), 0.0) + lpNorm(max(q, 0.0), roundingPower, invRoundingPower) - clampedR;
}

proc getCornerSDF(uv:f32x2):f32 {
    var boxLocalPx:f32x2 = uv * fullSize - glassBoxOffsetPx;
    return getRoundedBoxSDF(boxLocalPx, glassBoxSizePx, radii);
}

# Edge distance for the bevel, crease-free. Inside the window, getCornerSDF is
# max(q.x, q.y) - r: the distance to whichever edge is nearer. That has a crease
# along each corner's 45-degree diagonal, so the edge refraction (and anything
# else driven by edgeProximity) shows a straight seam in all four corners.

# Here the contour lines are rounded rectangles that match the window outline
# exactly at the edge (depth 0) and get rounder going inward: at depth d the box
# is inset by d and its corner radius is r + d. The radius only grows, so the
# top and side bevels always blend round the corner. Per pixel the depth is a
# closed-form quadratic in the corner zone:
#   |a + 2d| = r + d,  a = |p| - halfSize + r   =>   7d^2 + (4(ax+ay) - 2r) d + |a|^2 - r^2 = 0
# and the plain straight-edge distance elsewhere. Past depth (h - r) / 2, with h
# the smaller half-size, the radius would outgrow the inset box: from there the
# contours are stadiums, i.e. the plain distance to the box rounded by h (so a
# capsule gets its exact distance everywhere).
proc getBevelSDF(uv:f32x2):f32 {
    var H:f32x2 = glassBoxSizePx * 0.5;
    var h:f32 = min(H.x, H.y);
    var signedP:f32x2 = uv * fullSize - glassBoxOffsetPx - H;
    var r:f32 = min(pickCornerRadius(signedP, radii), h);
    var p:f32x2 = abs(signedP);
    var a:f32x2 = p - H + r;
    var d:f32 = min(r - a.x, r - a.y);  # straight-edge depth
    var B:f32 = 4.0 * (a.x + a.y) - 2.0 * r;
    var C:f32 = dot(a, a) - r * r;
    var disc:f32 = B * B - 28.0 * C;
    if disc >= 0.0 {
        var dc:f32 = (-B + sqrt(disc)) / 14.0;
        if a.x + 2.0 * dc >= 0.0 && a.y + 2.0 * dc >= 0.0
            d = dc;  # in a corner zone: the rounded contour
    }
    var s:f32x2 = p - H + h;
    return -max(d, h - length(max(s, 0.0)) - min(max(s.x, s.y), 0.0));
}

# ============================================================================
# REFRACTION DIRECTION
# Pixel-space direction toward window center, perfectly smooth everywhere,
# no SDF gradient needed (optional edge-following blend below). On straight edges the perpendicular pixel distance
# dominates, giving approximately edge-normal direction. At corners it
# naturally follows the diagonal.
# ============================================================================

proc refractionDir(uv:f32x2):f32x2 {
    var toCenterPx:f32x2 = (f32x2(0.5) - uv) * fullSize;
    var len:f32 = length(toCenterPx);
    return len > 0.1 ? toCenterPx / len : f32x2(0.0);
}

# Smooth edge-following field: points into the box, hugging each edge's normal
# away from the corners and blending crease-free through the diagonals.
proc edgeDir(posPx:f32x2):f32x2 {
    var halfSize:f32x2 = fullSize * 0.5;
    var n:f32x2 = abs(posPx) / halfSize;
    var g:f32x2 = sign(posPx) * pow(n, f32x2(7.0)) / halfSize;
    var len:f32 = length(g);
    return len > 0.0 ? -g / len : f32x2(0.0);  # points INTO the box
}

# light direction for a clockwise angle in degrees, 0 = from the top (screen y grows downward)
proc lightDir(angleDeg:f32):f32x2 {
    var a:f32 = radians(angleDeg);
    return f32x2(sin(a), -cos(a));
}

# exact outward normal from the SDF gradient; only meaningful right at the edge
proc sdfOutwardNormal(uv:f32x2):f32x2 {
    var h:f32x2 = f32x2(1.0) / fullSize;
    var grad:f32x2 = f32x2(
        getCornerSDF(uv + f32x2(h.x, 0.0)) - getCornerSDF(uv - f32x2(h.x, 0.0)),
        getCornerSDF(uv + f32x2(0.0, h.y)) - getCornerSDF(uv - f32x2(0.0, h.y))
    );
    var len:f32 = length(grad);
    return len > 0.0 ? grad / len : f32x2(0.0, -1.0);
}

# ============================================================================
# MAIN, Thick-glass refraction model
# ============================================================================

proc main() {
    var uv:f32x2 = v_texcoord;

    # Layers only: sample the temp FBO to get the rendered surface pixel.
    # Glass only covers visible content: layer pixels under the mask threshold get none.
    # For windows, hasMask is false and this block is skipped entirely.
    var surfacePixel:f32x4 = f32x4(0.0);
    var maskRamp:f32 = 1.0;
    var hasMask:bool = (useMask == 1);
    if hasMask {
        var maskUV:f32x2 = uv * maskUVScale + maskUVOffset;
        surfacePixel = sample(maskTex, clamp(maskUV, 0.001, 0.999));

        if maskMode == 1 {
            var pixelPos:f32x2 = uv * fullSize;
            var insideRegion:bool = false;
            for i from 0 until regionRectCount {
                var r:f32x4 = regionRects[i];
                if (pixelPos.x >= r.x && pixelPos.y >= r.y &&
                    pixelPos.x <= r.x + r.z && pixelPos.y <= r.y + r.w) {
                    insideRegion = true;
                    break;
                }
            }
            if (!insideRegion) { fragColor = surfacePixel; return; }  # premultiplied, output as-is
        } else {
            # Below the threshold the content gets no glass but is still drawn
            # (shadows, faint fills), like outside a region.
            if (surfacePixel.a < maskAlphaThreshold) { fragColor = surfacePixel; return; }  # premultiplied, output as-is
            # Antialiased edges get proportionally less glass, so rounded corners fade
            # out instead of ending on a hard, stepped edge. Not smoothstep(): it is undefined
            # when threshold + coverage rounds to threshold in float.
            if maskCoverage > 0.0 {
                var t:f32 = clamp((surfacePixel.a - maskAlphaThreshold) / maskCoverage, 0.0, 1.0);
                maskRamp = t * t * (3.0 - 2.0 * t);
            }
        }
    }

    var cornerSdf:f32    = getCornerSDF(uv);
    var cornerAlpha:f32  = 1.0 - smoothstep(-1.5, 0.5, cornerSdf);

    if maskMode == 1 {
        # Subsurface items: the glass box (glassBoxOffsetPx/SizePx) can be
        # smaller than the item's own drawn box/region, e.g. a capsule glass
        # shape inside a rectangular blur region. Outside it, fall back to the
        # plain surface pixel instead of dropping it (a hard discard here would
        # silently delete client content, like an icon, that simply isn't under
        # the glass). cornerAlpha fades smoothly across the boundary (the same
        # curve already used for glassA below), so this is an antialiased
        # "glass * coverage, surface over" blend, not a hard cutover, the
        # actual blend happens in the hasMask composite at the bottom of main().
        if cornerAlpha < 0.001 {
            fragColor = surfacePixel;
            return;
        }
    } else {
        # Windows, and alpha-mask layers: no surface pixel to fall back to
        # outside the glass shape, so this is exactly the old hard-edged cutoff.
        if (cornerSdf > 0.0) discard;
        if (cornerAlpha < 0.001) discard;
    }

    var minDim:f32 = min(fullSize.x, fullSize.y);
    var bezelWidthPx:f32 = edgeThickness * minDim;

    # ========================================
    # EDGE PROXIMITY + DIRECTION
    # edgeProximity: 1.0 at boundary, exponential decay inward
    # inwardDir: pixel-space direction toward center (smooth everywhere)
    # Clamped to 1.0: cornerSdf can be positive here (maskMode==1's glass box
    # can be smaller than fullSize, so fragments just outside it still reach
    # this code with cornerAlpha > 0.001), and exp() of a positive value would
    # otherwise overshoot every effect that scales off edgeProximity.
    # ========================================
    # crease-free bevel distance, so the edge has no seam along the corner diagonals;
    # it assumes circular corners, so a superellipse outline keeps the exact SDF
    var bevelSdf:f32 = roundingPower == 2.0 ? getBevelSDF(uv) : cornerSdf;
    var edgeProximity:f32 = min(exp(bevelSdf * invBezelWidthPx), 1.0);
    var inwardDir:f32x2 = refractionDir(uv);
    var posPx:f32x2 = (uv - 0.5) * fullSize;  # pixel-space position for the edge-flow direction below

    # ========================================
    # THE CURRENT MATERIAL (windows only: a pane with no mask)
    # The page comes through twice, as it is and as a wide soft cloud laid
    # over that; the face lifts it a little and pulls down what is bright; the
    # rim bends by the thin-prism law, shows the page beside the pane as a
    # hairline a fixed step darker at the sides, and carries a lobe of light
    # at the two ends of the light's axis. The outline's own antialiasing
    # takes the first pixel and a half, so the rim is counted from there.
    # ========================================
    if layered == 1 {
        let LUMA:f32x3 = f32x3(0.2126, 0.7152, 0.0722);
        var inside:f32  = max(-cornerSdf, 0.0);
        var outward:f32x2 = sdfOutwardNormal(uv);
        var rimPx:f32   = max(min(lLens.x, 0.25 * minDim), 1.0);
        var band:f32    = clamp(inside / rimPx, 0.0, 1.0);
        var bend:f32    = min(lLens.y, 0.5 * minDim) * (1.0 - band) * (1.0 - band);
        var at:f32x2      = uv - outward * bend * invFullSize;

        var cloud:f32x3 = sampleCloud(at);
        var page:f32x3  = sampleBlurred(at).rgb;
        var held:f32x3  = lFrost.y > 0.0 ? max(page, cloud - lFrost.y) : lFrost.y < 0.0 ? min(page, cloud - lFrost.y) : page;
        var color:f32x3 = mix(held, cloud, lFrost.x);

        var lum:f32 = dot(color, LUMA);
        color = mix(f32x3(lum), color, lTone.x * (1.0 + lTone.y * (1.0 - 2.0 * clamp(lum, 0.0, 1.0))));
        color = mix(color, lTint, lTone.w);
        var lit:f32 = clamp(dot(color, LUMA), 0.0, 1.0);
        color *= 1.0 - lTone.z * lit * lit;

        var third:f32 = max(lLens.z, 0.001);
        var along:f32 = dot(outward, lLight);
        if lRim.w > 0.0 && band < 1.0 {
            var rise:f32  = sqrt(max(0.0, 1.0 - (1.0 - band) * (1.0 - band)));
            var glass:f32 = 1.0 - sqrt(max(0.0, 1.0 - (1.0 - rise) * (1.0 - rise)));
            color *= max(0.0, 1.0 - sqrt(glass) * lRim.w * mix(1.4, 0.6, along * 0.5 + 0.5));
        }
        var past:f32     = inside - 1.5;
        var hairline:f32 = lRim.y > 0.0 ? 1.0 - smoothstep(lK[9] * third, lK[10] * third, past) : 0.0;
        if hairline > 0.0 {
            var beside:f32x3 = sampleBlurred(uv + outward * (inside + lK[11] * third) * invFullSize).rgb;
            var bright:f32 = clamp(dot(beside, LUMA), 0.0, 1.0);
            color = mix(color, beside * (1.0 - lTone.z * bright * bright), hairline);
        }
        if lRim.x > 0.0 {
            var lobe:f32  = pow(max(along, 0.0), 3.0) + lK[0] * pow(max(-along, 0.0), 3.0);
            # the lobes begin where the hairline has ended
            var inset:f32 = max(0.0, past - max(lK[6], lK[10]) * third) / third;
            var ease:f32  = pow(1.0 - clamp(dot(color, LUMA), 0.0, 1.0), lK[1]);
            color += lRim.x * lobe * ease * (lK[2] * exp(-inset / lK[3]) + lK[4] * exp(-inset / lK[5])) * (1.0 - hairline);
        }
        if hairline > 0.0 {
            var across:f32 = pow(max(1.0 - along * along, 0.0), lK[8]);
            color = max(color - lRim.y * lK[7] * mix(lRim.z, 1.0, across) * hairline, 0.0);
        }

        color = clamp(color, 0.0, 1.0);
        var layeredA:f32 = clamp(glassOpacity * cornerAlpha * maskRamp, 0.0, 1.0);
        fragColor = f32x4(color * layeredA, layeredA);
        return;
    }

    # ========================================
    # EDGE REFRACTION
    # Offset sampling UV inward (toward center) at edges, like looking
    # through the curved thick edge of a glass slab. This compresses
    # and distorts what's already behind the window, without reaching
    # beyond the window boundary.
    # ========================================
    var refractionPx:f32 = refractionStrength * 50.0;
    var lensFalloff:f32 = edgeProximity;
    if refractionSpread < 0.999 {
        # rim-only lens: window the exponential tail so the centre stays flat
        var depth:f32 = -bevelSdf;
        var tailWindow:f32 = 1.0 - smoothstep(1.5 * bezelWidthPx, 3.0 * bezelWidthPx, depth);
        lensFalloff = mix(edgeProximity * tailWindow, edgeProximity, refractionSpread);
    }
    var refractionMag:f32 = lensFalloff * refractionPx;
    var dir:f32x2 = inwardDir;
    if refractionFlow > 0.001 {
        # pull along the edges instead of toward the centre
        var mixedDir:f32x2 = mix(inwardDir, edgeDir(posPx), refractionFlow);
        var mixedLen:f32 = length(mixedDir);
        dir = mixedLen > 0.0001 ? mixedDir / mixedLen : inwardDir;
    }
    var baseOffset:f32x2 = dir * refractionMag * invFullSize;

    # ========================================
    # CHROMATIC ABERRATION, per-channel refraction scale
    # Blue refracts more than red → natural spectral fringing at edges.
    # ========================================
    var chromaSpread:f32 = chromaticAberration * 0.35;
    var offsetR:f32x2 = baseOffset * (1.0 - chromaSpread);
    var offsetG:f32x2 = baseOffset;
    var offsetB:f32x2 = baseOffset * (1.0 + chromaSpread);

    # ========================================
    # CENTER DOME LENS (subtle magnification in the flat interior)
    # Fades near edges so it doesn't interfere with edge refraction.
    # ========================================
    var domeUV:f32x2 = f32x2(0.0);
    if lensDistortion > 0.001 {
        var c:f32x2 = (uv - 0.5) * 2.0;
        var dGrad:f32x2 = f32x2(
            -4.0 * c.x * (1.0 - c.y * c.y),
            -4.0 * c.y * (1.0 - c.x * c.x)
        );
        var lensFade:f32 = 1.0 - edgeProximity;
        domeUV = dGrad * lensMaxPx * lensFade * invFullSize;
    }

    # ========================================
    # BACKGROUND SAMPLING (frosted blur only)
    # Nearby color influence comes naturally from the Gaussian blur
    # kernel crossing the window boundary, no explicit raw sampling.
    # ========================================
    var color:f32x3;
    var uvR:f32x2 = uv + offsetR + domeUV;
    var uvG:f32x2 = uv + offsetG + domeUV;
    var uvB:f32x2 = uv + offsetB + domeUV;

    if chromaticAberration > 0.001 && edgeProximity > 0.01 {
        color.r = sampleBlurred(uvR).r;
        color.g = sampleBlurred(uvG).g;
        color.b = sampleBlurred(uvB).b;
    } else {
        color = sampleBlurred(uvG).rgb;
    }

    # ========================================
    # FROSTED TINT (per-theme tone mapping)
    # ========================================
    var blurredLum:f32 = dot(color, f32x3(0.2126, 0.7152, 0.0722));

    # Frosted desaturation
    color = mix(f32x3(blurredLum), color, saturation);

    # Tight smoothstep range maps the blur-compressed luminance (~0.3-0.7)
    # to the full [0,1] adaptive range, creating visible per-region differentiation
    var lumCurve:f32 = smoothstep(0.25, 0.55, blurredLum);

    # Dim: multiplicative, effective at darkening bright areas
    color *= brightness * (1.0 - adaptiveDim * lumCurve);

    # Boost: additive lift, multiplicative can't brighten near-black content
    color += f32x3(adaptiveBoost * (1.0 - lumCurve) * 0.5);

    # A strong dim falls as it goes: white would come out darker than grey,
    # and blurred white letters behind the glass dark inside a light rim.
    # Past where the curve stops rising, nothing brighter behind comes out
    # darker than it was there; its colour is kept, only raised.
    if blurredLum > tonePeakAt {
        var shown:f32 = dot(color, f32x3(0.2126, 0.7152, 0.0722));
        if shown < tonePeak
            color *= tonePeak / max(shown, 1e-6);
    }

    # Contrast (pivot around midpoint)
    color = mix(f32x3(0.5), color, contrast);

    # Vibrancy (selective saturation boost scaled by existing saturation)
    var currentLum:f32 = dot(color, f32x3(0.2126, 0.7152, 0.0722));
    var sat:f32 = max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
    var darkFactor:f32 = 1.0 - vibrancyDarkness * (1.0 - blurredLum);
    color = mix(f32x3(currentLum), color, 1.0 + vibrancy * sat * darkFactor);

    # ========================================
    # COLOR TINT OVERLAY
    # ========================================
    color = mix(color, tintColor, tintAlpha);

    # grain-free copy for the rim tints, so the grain does not speckle their hue
    var tintSource:f32x3 = color;

    # ========================================
    # FROSTED GRAIN
    # Hashed on box-local pixels so the grain moves with the glass and keeps
    # its size on any window; after the tint so the tint does not fade it.
    # ========================================
    if noiseStrength > 0.001
        color += (pixelHash(floor(uv * fullSize)) - 0.5) * noiseStrength * 0.1;

    # ========================================
    # BEVEL, thin lit line hugging the edge, brightest on the side facing the light
    # ========================================
    if bevelStrength > 0.001 {
        var sizePx:f32 = max(bevelSize * monitorScale, 1.0);  # logical px, uniform across monitor scales
        var core:f32 = 0.25 * sizePx;
        var tail:f32 = sizePx;
        var ring:f32 = (1.0 - smoothstep(-core, 0.0, cornerSdf)) * smoothstep(-tail, -core, cornerSdf);

        # lit side faces the light, the far side fades out and can be shadowed
        var facing:f32 = clamp(dot(sdfOutwardNormal(uv), lightDir(bevelAngle)) * 0.5 + 0.5, 0.0, 1.0);

        var bevelLight:f32x3 = f32x3(1.0);
        if (bevelColorAlpha > 0.001) bevelLight = mix(f32x3(1.0), bevelColor, bevelColorAlpha);  # a dark colour gives a dark line
        if bevelTint > 0.001 {
            var maxC:f32 = max(max(tintSource.r, tintSource.g), tintSource.b);
            bevelLight = mix(bevelLight, maxC > 0.001 ? tintSource / maxC : f32x3(1.0), bevelTint);
        }

        # the fresnel tint below reads the bevelled colour, so bevel the copy too
        var bevelLit:f32 = ring * facing * bevelStrength;
        var bevelDark:f32 = bevelShadow > 0.001 ? ring * (1.0 - facing) * bevelShadow : 0.0;
        color = mix(mix(color, bevelLight, bevelLit), f32x3(0.0), bevelDark);
        tintSource = mix(mix(tintSource, bevelLight, bevelLit), f32x3(0.0), bevelDark);
    }

    # ========================================
    # FRESNEL RIM GLOW (edge zone)
    # ========================================
    if fresnelStrength > 0.001 {
        var fresnel:f32 = edgeProximity * edgeProximity * fresnelStrength * 0.15;
        var fresnelLight:f32x3 = f32x3(1.0);
        if (fresnelColorAlpha > 0.001) fresnelLight = mix(f32x3(1.0), fresnelColor, fresnelColorAlpha);  # chosen colour, then the tint below
        if fresnelTint > 0.001 {
            # rim light in the background's own hue, at full brightness so the gain matches white
            var maxC:f32 = max(max(tintSource.r, tintSource.g), tintSource.b);
            fresnelLight = mix(fresnelLight, maxC > 0.001 ? tintSource / maxC : f32x3(1.0), fresnelTint);
        }
        color += fresnelLight * fresnel;
    }

    # ========================================
    # SPECULAR, subtle top highlight (edge zone)
    # ========================================
    if specularStrength > 0.001 {
        var specT:f32 = max(1.0 - uv.y, 0.0);
        if abs(specularAngle) > 0.001 {
            # rotate the highlight gradient toward the light: at angle 0, lightDir gives
            # (0,-1) and dot(uv-0.5, L) = 0.5-uv.y, so 0.5+dot(...) reduces to 1-uv.y exactly
            var L:f32x2 = lightDir(specularAngle);
            specT = clamp(0.5 + dot(uv - 0.5, L), 0.0, 1.0);
        }
        var topBias:f32 = pow(specT, 2.0);
        var spec:f32 = topBias * edgeProximity * edgeProximity * specularStrength * 0.08;
        color += f32x3(1.0, 0.99, 0.97) * spec;
    }

    # ========================================
    # INNER SHADOW (bottom rim)
    # ========================================
    {
        var bottomBias:f32 = pow(uv.y, 2.0);
        var shadow:f32 = bottomBias * edgeProximity * edgeProximity * 0.06;
        color *= 1.0 - shadow;
    }

    # float framebuffers (FP16 under wide-gamut cm) store unbounded values and
    # the glass re-samples its own output: unclamped color diverges over frames
    color = clamp(color, 0.0, 1.0);
    var glassA:f32 = clamp(glassOpacity * cornerAlpha * maskRamp, 0.0, 1.0);

    if hasMask {
        # Layers only: composite the rendered surface over the glass effect
        # in a single pass. surfacePixel is premultiplied alpha from Hyprland's
        # surface rendering, so we unpremultiply before the 'over' blend.
        var surfA:f32 = surfacePixel.a;
        var surfRGB:f32x3 = surfA > 0.001 ? surfacePixel.rgb / surfA : f32x3(0.0);

        var compA:f32 = surfA + glassA * (1.0 - surfA);
        var compRGB:f32x3 = compA > 0.001
            ? (surfRGB * surfA + color * glassA * (1.0 - surfA)) / compA
            : f32x3(0.0);

        # Hyprland's compositor expects premultiplied alpha (blend GL_ONE, GL_ONE_MINUS_SRC_ALPHA).
        fragColor = f32x4(compRGB * compA, compA);
    } else {
        # Windows: output the glass effect alone, surface is rendered separately by Hyprland.
        # Premultiplied: without this, a fading window's glass keeps full RGB contribution
        # because the GL_ONE source factor adds raw color regardless of alpha.
        fragColor = f32x4(color * glassA, glassA);
    }
}
}
