#pragma once

#include <unordered_map>
#include <string>

// Built from kern/fragment by make fragment-rebuild.
inline const std::unordered_map<std::string, const char*> SHADERS = {
    {"liquidglass.frag", R"GLSL(
#version 300 es
precision highp float;
uniform sampler2D tex;
uniform vec2 fullSize;
uniform vec2 invFullSize;
uniform vec4 radii;
uniform vec2 uvPadding;
uniform float refractionStrength;
uniform float noiseStrength;
uniform float chromaticAberration;
uniform float fresnelStrength;
uniform float specularStrength;
uniform float glassOpacity;
uniform float edgeThickness;
uniform float invBezelWidthPx;
uniform vec3 tintColor;
uniform float tintAlpha;
uniform float lensDistortion;
uniform float lensMaxPx;
uniform float brightness;
uniform float contrast;
uniform float saturation;
uniform float vibrancy;
uniform float vibrancyDarkness;
uniform float adaptiveDim;
uniform float adaptiveBoost;
uniform float tonePeakAt;
uniform float tonePeak;
uniform float roundingPower;
uniform float invRoundingPower;
uniform float refractionFlow;
uniform float refractionSpread;
uniform float fresnelTint;
uniform float bevelStrength;
uniform float bevelSize;
uniform float monitorScale;
uniform vec3 fresnelColor;
uniform float fresnelColorAlpha;
uniform vec3 bevelColor;
uniform float bevelColorAlpha;
uniform float bevelTint;
uniform float bevelAngle;
uniform float bevelShadow;
uniform float specularAngle;
uniform sampler2D maskTex;
uniform int useMask;
uniform vec2 maskUVOffset;
uniform vec2 maskUVScale;
uniform float maskAlphaThreshold;
uniform float maskCoverage;
uniform int maskMode;
uniform int regionRectCount;
uniform vec4 regionRects[64];
uniform vec2 glassBoxOffsetPx;
uniform vec2 glassBoxSizePx;
uniform vec2 sampleUVOffset;
uniform vec2 sampleUVScale;
uniform int layered;
uniform sampler2D cloudTex;
uniform vec2 lFrost;
uniform vec4 lTone;
uniform vec3 lTint;
uniform vec4 lRim;
uniform vec3 lLens;
uniform vec2 lLight;
uniform float lK[12];
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;

vec2 toSampleBoxUV(vec2 wuv) {
    return (wuv - sampleUVOffset) / sampleUVScale;
}

vec2 toTexUV(vec2 wuv) {
    return wuv * (1.0 - 2.0 * uvPadding) + uvPadding;
}

vec4 sampleBlurred(vec2 wuv) {
    vec2 tuv = toTexUV(toSampleBoxUV(wuv));
    return texture(tex, clamp(tuv, 0.001, 0.999));
}

vec3 sampleCloud(vec2 wuv) {
    vec2 tuv = toTexUV(toSampleBoxUV(wuv));
    return texture(cloudTex, clamp(tuv, 0.001, 0.999)).rgb;
}

float pixelHash(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float lpNorm(vec2 v, float p, float invP) {
    if ((p == 2.0)) {
        return length(v);
    }
    return pow(pow(abs(v.x), p) + pow(abs(v.y), p), invP);
}

float pickCornerRadius(vec2 p, vec4 cornerRadii) {
    float top = p.x < 0.0 ? cornerRadii.x : cornerRadii.y;
    float bottom = p.x < 0.0 ? cornerRadii.w : cornerRadii.z;
    return p.y < 0.0 ? top : bottom;
}

float getRoundedBoxSDF(vec2 posPx, vec2 boxSizePx, vec4 cornerRadii) {
    vec2 p = posPx - boxSizePx * 0.5;
    vec2 halfSize = boxSizePx * 0.5;
    float r = pickCornerRadius(p, cornerRadii);
    float clampedR = min(r, min(halfSize.x, halfSize.y));
    vec2 q = abs(p) - halfSize + clampedR;
    return min(max(q.x, q.y), 0.0) + lpNorm(max(q, 0.0), roundingPower, invRoundingPower) - clampedR;
}

float getCornerSDF(vec2 uv) {
    vec2 boxLocalPx = uv * fullSize - glassBoxOffsetPx;
    return getRoundedBoxSDF(boxLocalPx, glassBoxSizePx, radii);
}

float getBevelSDF(vec2 uv) {
    vec2 H = glassBoxSizePx * 0.5;
    float h = min(H.x, H.y);
    vec2 signedP = uv * fullSize - glassBoxOffsetPx - H;
    float r = min(pickCornerRadius(signedP, radii), h);
    vec2 p = abs(signedP);
    vec2 a = p - H + r;
    float d = min(r - a.x, r - a.y);
    float B = 4.0 * (a.x + a.y) - 2.0 * r;
    float C = dot(a, a) - r * r;
    float disc = B * B - 28.0 * C;
    if (disc >= 0.0) {
        float dc = (-B + sqrt(disc)) / 14.0;
        if (a.x + 2.0 * dc >= 0.0 && a.y + 2.0 * dc >= 0.0) {
            d = dc;
        }
    }
    vec2 s = p - H + h;
    return -max(d, h - length(max(s, 0.0)) - min(max(s.x, s.y), 0.0));
}

vec2 refractionDir(vec2 uv) {
    vec2 toCenterPx = (vec2(0.5) - uv) * fullSize;
    float len = length(toCenterPx);
    return len > 0.1 ? toCenterPx / len : vec2(0.0);
}

vec2 edgeDir(vec2 posPx) {
    vec2 halfSize = fullSize * 0.5;
    vec2 n = abs(posPx) / halfSize;
    vec2 g = sign(posPx) * pow(n, vec2(7.0)) / halfSize;
    float len = length(g);
    return len > 0.0 ? -g / len : vec2(0.0);
}

vec2 lightDir(float angleDeg) {
    float a = radians(angleDeg);
    return vec2(sin(a), -cos(a));
}

vec2 sdfOutwardNormal(vec2 uv) {
    vec2 h = vec2(1.0) / fullSize;
    vec2 grad = vec2(getCornerSDF(uv + vec2(h.x, 0.0)) - getCornerSDF(uv - vec2(h.x, 0.0)), getCornerSDF(uv + vec2(0.0, h.y)) - getCornerSDF(uv - vec2(0.0, h.y)));
    float len = length(grad);
    return len > 0.0 ? grad / len : vec2(0.0, -1.0);
}

void main() {
    vec2 uv = v_texcoord;
    vec4 surfacePixel = vec4(0.0);
    float maskRamp = 1.0;
    bool hasMask = (useMask == 1);
    if (hasMask) {
        vec2 maskUV = uv * maskUVScale + maskUVOffset;
        surfacePixel = texture(maskTex, clamp(maskUV, 0.001, 0.999));
        if (maskMode == 1) {
            vec2 pixelPos = uv * fullSize;
            bool insideRegion = false;
            for (int i = 0; i < regionRectCount; i += 1) {
                vec4 r = regionRects[i];
                if ((pixelPos.x >= r.x && pixelPos.y >= r.y && pixelPos.x <= r.x + r.z && pixelPos.y <= r.y + r.w)) {
                    insideRegion = true;
                    break;
                }
            }
            if ((!insideRegion)) {
                fragColor = surfacePixel;
                return;
            }
        }
        else {
            if ((surfacePixel.a < maskAlphaThreshold)) {
                fragColor = surfacePixel;
                return;
            }
            if (maskCoverage > 0.0) {
                float t = clamp((surfacePixel.a - maskAlphaThreshold) / maskCoverage, 0.0, 1.0);
                maskRamp = t * t * (3.0 - 2.0 * t);
            }
        }
    }
    float cornerSdf = getCornerSDF(uv);
    float cornerAlpha = 1.0 - smoothstep(-1.5, 0.5, cornerSdf);
    if (maskMode == 1) {
        if (cornerAlpha < 0.001) {
            fragColor = surfacePixel;
            return;
        }
    }
    else {
        if ((cornerSdf > 0.0)) {
            discard;
        }
        if ((cornerAlpha < 0.001)) {
            discard;
        }
    }
    float minDim = min(fullSize.x, fullSize.y);
    float bezelWidthPx = edgeThickness * minDim;
    float bevelSdf = roundingPower == 2.0 ? getBevelSDF(uv) : cornerSdf;
    float edgeProximity = min(exp(bevelSdf * invBezelWidthPx), 1.0);
    vec2 inwardDir = refractionDir(uv);
    vec2 posPx = (uv - 0.5) * fullSize;
    if (layered == 1) {
        const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);
        float inside = max(-cornerSdf, 0.0);
        vec2 outward = sdfOutwardNormal(uv);
        float rimPx = max(min(lLens.x, 0.25 * minDim), 1.0);
        float band = clamp(inside / rimPx, 0.0, 1.0);
        float bend = min(lLens.y, 0.5 * minDim) * (1.0 - band) * (1.0 - band);
        vec2 at = uv - outward * bend * invFullSize;
        vec3 cloud = sampleCloud(at);
        vec3 page = sampleBlurred(at).rgb;
        vec3 held = lFrost.y > 0.0 ? max(page, cloud - lFrost.y) : lFrost.y < 0.0 ? min(page, cloud - lFrost.y) : page;
        vec3 color = mix(held, cloud, lFrost.x);
        float lum = dot(color, LUMA);
        color = mix(vec3(lum), color, lTone.x * (1.0 + lTone.y * (1.0 - 2.0 * clamp(lum, 0.0, 1.0))));
        color = mix(color, lTint, lTone.w);
        float lit = clamp(dot(color, LUMA), 0.0, 1.0);
        color *= 1.0 - lTone.z * lit * lit;
        float third = max(lLens.z, 0.001);
        float along = dot(outward, lLight);
        if (lRim.w > 0.0 && band < 1.0) {
            float rise = sqrt(max(0.0, 1.0 - (1.0 - band) * (1.0 - band)));
            float glass = 1.0 - sqrt(max(0.0, 1.0 - (1.0 - rise) * (1.0 - rise)));
            color *= max(0.0, 1.0 - sqrt(glass) * lRim.w * mix(1.4, 0.6, along * 0.5 + 0.5));
        }
        float past = inside - 1.5;
        float hairline = lRim.y > 0.0 ? 1.0 - smoothstep(lK[9] * third, lK[10] * third, past) : 0.0;
        if (hairline > 0.0) {
            vec3 beside = sampleBlurred(uv + outward * (inside + lK[11] * third) * invFullSize).rgb;
            float bright = clamp(dot(beside, LUMA), 0.0, 1.0);
            color = mix(color, beside * (1.0 - lTone.z * bright * bright), hairline);
        }
        if (lRim.x > 0.0) {
            float lobe = pow(max(along, 0.0), 3.0) + lK[0] * pow(max(-along, 0.0), 3.0);
            float inset = max(0.0, past - max(lK[6], lK[10]) * third) / third;
            float ease = pow(1.0 - clamp(dot(color, LUMA), 0.0, 1.0), lK[1]);
            color += lRim.x * lobe * ease * (lK[2] * exp(-inset / lK[3]) + lK[4] * exp(-inset / lK[5])) * (1.0 - hairline);
        }
        if (hairline > 0.0) {
            float across = pow(max(1.0 - along * along, 0.0), lK[8]);
            color = max(color - lRim.y * lK[7] * mix(lRim.z, 1.0, across) * hairline, 0.0);
        }
        color = clamp(color, 0.0, 1.0);
        float layeredA = clamp(glassOpacity * cornerAlpha * maskRamp, 0.0, 1.0);
        fragColor = vec4(color * layeredA, layeredA);
        return;
    }
    float refractionPx = refractionStrength * 50.0;
    float lensFalloff = edgeProximity;
    if (refractionSpread < 0.999) {
        float depth = -bevelSdf;
        float tailWindow = 1.0 - smoothstep(1.5 * bezelWidthPx, 3.0 * bezelWidthPx, depth);
        lensFalloff = mix(edgeProximity * tailWindow, edgeProximity, refractionSpread);
    }
    float refractionMag = lensFalloff * refractionPx;
    vec2 dir = inwardDir;
    if (refractionFlow > 0.001) {
        vec2 mixedDir = mix(inwardDir, edgeDir(posPx), refractionFlow);
        float mixedLen = length(mixedDir);
        dir = mixedLen > 0.0001 ? mixedDir / mixedLen : inwardDir;
    }
    vec2 baseOffset = dir * refractionMag * invFullSize;
    float chromaSpread = chromaticAberration * 0.35;
    vec2 offsetR = baseOffset * (1.0 - chromaSpread);
    vec2 offsetG = baseOffset;
    vec2 offsetB = baseOffset * (1.0 + chromaSpread);
    vec2 domeUV = vec2(0.0);
    if (lensDistortion > 0.001) {
        vec2 c = (uv - 0.5) * 2.0;
        vec2 dGrad = vec2(-4.0 * c.x * (1.0 - c.y * c.y), -4.0 * c.y * (1.0 - c.x * c.x));
        float lensFade = 1.0 - edgeProximity;
        domeUV = dGrad * lensMaxPx * lensFade * invFullSize;
    }
    vec3 color;
    vec2 uvR = uv + offsetR + domeUV;
    vec2 uvG = uv + offsetG + domeUV;
    vec2 uvB = uv + offsetB + domeUV;
    if (chromaticAberration > 0.001 && edgeProximity > 0.01) {
        color.r = sampleBlurred(uvR).r;
        color.g = sampleBlurred(uvG).g;
        color.b = sampleBlurred(uvB).b;
    }
    else {
        color = sampleBlurred(uvG).rgb;
    }
    float blurredLum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(blurredLum), color, saturation);
    float lumCurve = smoothstep(0.25, 0.55, blurredLum);
    color *= brightness * (1.0 - adaptiveDim * lumCurve);
    color += vec3(adaptiveBoost * (1.0 - lumCurve) * 0.5);
    if (blurredLum > tonePeakAt) {
        float shown = dot(color, vec3(0.2126, 0.7152, 0.0722));
        if (shown < tonePeak) {
            color *= tonePeak / max(shown, 1e-6);
        }
    }
    color = mix(vec3(0.5), color, contrast);
    float currentLum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    float sat = max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
    float darkFactor = 1.0 - vibrancyDarkness * (1.0 - blurredLum);
    color = mix(vec3(currentLum), color, 1.0 + vibrancy * sat * darkFactor);
    color = mix(color, tintColor, tintAlpha);
    vec3 tintSource = color;
    if (noiseStrength > 0.001) {
        color += (pixelHash(floor(uv * fullSize)) - 0.5) * noiseStrength * 0.1;
    }
    if (bevelStrength > 0.001) {
        float sizePx = max(bevelSize * monitorScale, 1.0);
        float core = 0.25 * sizePx;
        float tail = sizePx;
        float ring = (1.0 - smoothstep(-core, 0.0, cornerSdf)) * smoothstep(-tail, -core, cornerSdf);
        float facing = clamp(dot(sdfOutwardNormal(uv), lightDir(bevelAngle)) * 0.5 + 0.5, 0.0, 1.0);
        vec3 bevelLight = vec3(1.0);
        if ((bevelColorAlpha > 0.001)) {
            bevelLight = mix(vec3(1.0), bevelColor, bevelColorAlpha);
        }
        if (bevelTint > 0.001) {
            float maxC = max(max(tintSource.r, tintSource.g), tintSource.b);
            bevelLight = mix(bevelLight, maxC > 0.001 ? tintSource / maxC : vec3(1.0), bevelTint);
        }
        float bevelLit = ring * facing * bevelStrength;
        float bevelDark = bevelShadow > 0.001 ? ring * (1.0 - facing) * bevelShadow : 0.0;
        color = mix(mix(color, bevelLight, bevelLit), vec3(0.0), bevelDark);
        tintSource = mix(mix(tintSource, bevelLight, bevelLit), vec3(0.0), bevelDark);
    }
    if (fresnelStrength > 0.001) {
        float fresnel = edgeProximity * edgeProximity * fresnelStrength * 0.15;
        vec3 fresnelLight = vec3(1.0);
        if ((fresnelColorAlpha > 0.001)) {
            fresnelLight = mix(vec3(1.0), fresnelColor, fresnelColorAlpha);
        }
        if (fresnelTint > 0.001) {
            float maxC = max(max(tintSource.r, tintSource.g), tintSource.b);
            fresnelLight = mix(fresnelLight, maxC > 0.001 ? tintSource / maxC : vec3(1.0), fresnelTint);
        }
        color += fresnelLight * fresnel;
    }
    if (specularStrength > 0.001) {
        float specT = max(1.0 - uv.y, 0.0);
        if (abs(specularAngle) > 0.001) {
            vec2 L = lightDir(specularAngle);
            specT = clamp(0.5 + dot(uv - 0.5, L), 0.0, 1.0);
        }
        float topBias = pow(specT, 2.0);
        float spec = topBias * edgeProximity * edgeProximity * specularStrength * 0.08;
        color += vec3(1.0, 0.99, 0.97) * spec;
    }
    {
        float bottomBias = pow(uv.y, 2.0);
        float shadow = bottomBias * edgeProximity * edgeProximity * 0.06;
        color *= 1.0 - shadow;
    }
    color = clamp(color, 0.0, 1.0);
    float glassA = clamp(glassOpacity * cornerAlpha * maskRamp, 0.0, 1.0);
    if (hasMask) {
        float surfA = surfacePixel.a;
        vec3 surfRGB = surfA > 0.001 ? surfacePixel.rgb / surfA : vec3(0.0);
        float compA = surfA + glassA * (1.0 - surfA);
        vec3 compRGB = compA > 0.001 ? (surfRGB * surfA + color * glassA * (1.0 - surfA)) / compA : vec3(0.0);
        fragColor = vec4(compRGB * compA, compA);
    }
    else {
        fragColor = vec4(color * glassA, glassA);
    }
}
)GLSL"},
    {"gaussianblur.frag", R"GLSL(
#version 300 es
precision highp float;
uniform sampler2D tex;
uniform vec2 direction;
uniform float blurRadius;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;

void main() {
    float sigma = max(blurRadius / 3.0, 0.001);
    float invSigma2 = -0.5 / (sigma * sigma);
    int samples = min(int(ceil(blurRadius)), 8);
    float w0 = 1.0;
    vec4 result = clamp(texture(tex, v_texcoord), 0.0, 1.0) * w0;
    float totalWeight = w0;
    for (int i = 1; i <= samples; i += 2) {
        float x1 = float(i);
        float x2 = float(i + 1);
        float w1 = exp(x1 * x1 * invSigma2);
        float w2 = (i + 1 <= samples) ? exp(x2 * x2 * invSigma2) : 0.0;
        float wSum = w1 + w2;
        if ((wSum < 0.0001)) {
            continue;
        }
        float offset = (x1 * w1 + x2 * w2) / wSum;
        result += clamp(texture(tex, v_texcoord + direction * offset), 0.0, 1.0) * wSum;
        result += clamp(texture(tex, v_texcoord - direction * offset), 0.0, 1.0) * wSum;
        totalWeight += 2.0 * wSum;
    }
    fragColor = result / totalWeight;
}
)GLSL"},
};
