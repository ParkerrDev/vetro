#version 300 es
precision highp float;
uniform sampler2D tex;
uniform sampler2D fieldTex;
uniform sampler2D maskTex;
uniform sampler2D lensTable;
uniform sampler2D fitTex;
uniform vec2 quadOrigin;
uniform vec2 quadSize;
uniform vec2 boxSize;
uniform vec2 maskUvScale;
uniform vec2 fieldMargin;
uniform vec2 invFieldSize;
uniform vec2 invFitSize;
uniform vec2 frostOrigin;
uniform vec2 invFrostSize;
uniform vec2 frostUvLow;
uniform vec2 frostUvHigh;
uniform float maskThreshold;
uniform float maskFeather;
uniform float interiorCoverage;
uniform float solidCoverage;
uniform float outerCoverage;
uniform float rimCoverage;
uniform float bezelWidth;
uniform float thickness;
uniform float thicknessPerFit;
uniform float deviationScale;
uniform float tableTexels;
uniform int dispersive;
uniform float opacity;
uniform int faceApplied;
uniform int layered;
uniform float noiseStrength;
uniform vec2 lightDirection;
uniform float lightIntensity;
uniform float counterLight;
uniform float rimWidth;
uniform float rimGlow;
uniform float innerShadow;
uniform float rimLight;
uniform float rimShade;
uniform float rimShadeEnds;
uniform float edgeAbsorption;
uniform float third;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;
const vec3 LUMA = @LUMA@;
@LAYERED@

float pixelHash(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float alphaAt(vec2 p) {
    if (p.x < 0.0 || p.y < 0.0 || p.x >= boxSize.x || p.y >= boxSize.y) {
        return 0.0;
    }
    return texture(maskTex, p / boxSize * maskUvScale).a;
}

vec3 frostAt(vec2 p) {
    vec3 frost = texture(tex, clamp((p - frostOrigin) * invFrostSize, frostUvLow, frostUvHigh)).rgb;
    return layered == 1 ? layeredFrost(p, frost) : frost;
}

void main() {
    vec2 p = quadOrigin + v_texcoord * quadSize;
    vec4 field = texture(fieldTex, (p + fieldMargin) * invFieldSize);
    float v = field.b;
    vec2 inward = field.rg * 2.0 - 1.0;
    float length2 = dot(inward, inward);
    inward = length2 > 1e-6 ? inward * inversesqrt(length2) : vec2(0.0);
    float coverage = 0.0;
    float solid = 1.0;
    float beside = 0.0;
    if (v >= solidCoverage) {
        coverage = 1.0;
    }
    else {
        if (v > 0.09) {
            float own = alphaAt(p);
            if (own >= 0.5 * maskThreshold) {
                solid = max(alphaAt(p + inward * 2.0), own);
                float outside = alphaAt(p - inward * (rimWidth + 1.5));
                beside = outside < maskThreshold ? min(outside, own) : 0.0;
                float share = clamp((own - beside) / max(solid - beside, @ALPHA_SPAN_FLOOR@), 0.0, 1.0);
                if (own >= maskThreshold) {
                    coverage = smoothstep(0.10, 0.18, v) * share;
                }
                else {
                    if (v >= outerCoverage && solid >= maskThreshold) {
                        coverage = share;
                    }
                }
                if (maskFeather > 0.0) {
                    coverage *= clamp((solid - maskThreshold) / maskFeather, 0.0, 1.0);
                }
            }
        }
    }
    if (coverage <= 0.0) {
        discard;
    }
    vec3 color;
    float band = 1.0;
    float fit = 1.0;
    if (v < interiorCoverage) {
        float depth = texture(lensTable, vec2(sqrt(clamp(2.0 * (1.0 - v), 0.0, 1.0)), @LENS_ROW_DEPTH@)).r;
        fit = max(texture(fitTex, (p + fieldMargin) * invFitSize).r, @FIT_FLOOR@);
        band = clamp(depth / fit, 0.0, 1.0);
    }
    if (band < 1.0) {
        vec4 lens = texture(lensTable, vec2((band * (tableTexels - 1.0) + 0.5) / tableTexels, @LENS_ROW_LEAN@));
        vec3 bend = (bezelWidth * fit * lens.a + min(thickness, thicknessPerFit * fit)) * deviationScale * lens.rgb;
        if (dispersive == 1) {
            color.r = frostAt(p + inward * bend.r).r;
            color.g = frostAt(p + inward * bend.g).g;
            color.b = frostAt(p + inward * bend.b).b;
        }
        else {
            color = frostAt(p + inward * bend.g);
        }
    }
    else {
        color = frostAt(p);
    }
    if (faceApplied == 0) {
        color = faceOf(color);
    }
    if (noiseStrength > 0.001) {
        color += (pixelHash(floor(p)) - 0.5) * noiseStrength * 0.1;
    }
    float edge = clamp(2.0 * (1.0 - v), 0.0, 1.0);
    if (edge > @EDGE_FLOOR@) {
        float facing = dot(-inward, lightDirection);
        float lit = facing * facing * (facing > 0.0 ? 1.0 : counterLight);
        float glow = edge * edge * edge;
        float line = v < rimCoverage ? 1.0 - clamp((alphaAt(p - inward * rimWidth) - beside) / max(max(solid, maskThreshold) - beside, @ALPHA_SPAN_FLOOR@), 0.0, 1.0) : 0.0;
        color *= 1.0 - innerShadow * glow;
        color += lightIntensity * lit * (line + rimGlow * glow);
        if (rimShade > 0.0 || rimLight > 0.0 || edgeAbsorption > 0.0) {
            float along = facing;
            if (edgeAbsorption > 0.0 && band < 1.0) {
                float rise = sqrt(max(0.0, 1.0 - (1.0 - band) * (1.0 - band)));
                float glass = 1.0 - sqrt(max(0.0, 1.0 - (1.0 - rise) * (1.0 - rise)));
                color *= max(0.0, 1.0 - sqrt(glass) * edgeAbsorption * mix(1.4, 0.6, along * 0.5 + 0.5));
            }
            float hairline = rimShade > 0.0 ? line : 0.0;
            if (hairline > 0.0) {
                color = mix(color, shadeOf(sharpAt(p - inward * (@HAIRLINE_READ@ * third))), hairline);
            }
            if (rimLight > 0.0) {
                float lobe = pow(max(along, 0.0), 3.0) + @RIM_OPPOSITE@ * pow(max(-along, 0.0), 3.0);
                float inside = band * fit * bezelWidth;
                float inset = max(0.0, inside - max(@RIM_INSET@ * third, rimWidth + 1.0)) / max(third, 1e-3);
                float ease = pow(1.0 - clamp(dot(color, LUMA), 0.0, 1.0), @RIM_LUMA_POWER@);
                color += rimLight * lobe * ease * (@RIM_CORE@.x * exp(-inset / @RIM_CORE@.y) + @RIM_TAIL@.x * exp(-inset / @RIM_TAIL@.y)) * (1.0 - hairline);
            }
            if (hairline > 0.0) {
                float across = pow(max(1.0 - along * along, 0.0), @HAIRLINE_POWER@);
                color = max(color - rimShade * @HAIRLINE_SHADE@ * mix(rimShadeEnds, 1.0, across) * hairline, 0.0);
            }
        }
    }
    color = clamp(color, 0.0, 1.0);
    float glassAlpha = coverage * opacity;
    fragColor = vec4(color * glassAlpha, glassAlpha);
}
