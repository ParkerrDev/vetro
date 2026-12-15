uniform sampler2D sharpTex;
uniform vec2 sharpOrigin;
uniform vec2 invSharpSize;
uniform vec2 sharpUvLow;
uniform vec2 sharpUvHigh;
uniform float ghostSigma;
uniform float ghostWeight;
uniform float frostCloud;
uniform float frostHold;
uniform float saturation;
uniform float brightness;
uniform float contrast;
uniform vec3 tintColor;
uniform float tintOverDark;
uniform float tintOverBright;
uniform float adaptiveSaturation;
uniform float bodyShade;

vec3 sharpAt(vec2 p) {
    return texture(sharpTex, clamp((p - sharpOrigin) * invSharpSize, sharpUvLow, sharpUvHigh)).rgb;
}

vec3 layeredFrost(vec2 p, vec3 cloud) {
    float reach = max(ghostSigma, 0.25);
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int i = 0; i < 4; i += 1) {
        vec2 corner = vec2(i % 2 == 0 ? -reach : reach, i < 2 ? -reach : reach);
        vec3 texel = sharpAt(p + corner);
        float weight = mix(1.0, ghostWeight, clamp(dot(texel, LUMA), 0.0, 1.0));
        sum += weight * texel;
        total += weight;
    }
    vec3 ghost = sum / max(total, 1e-5);
    vec3 held = frostHold > 0.0 ? max(ghost, cloud - frostHold) : frostHold < 0.0 ? min(ghost, cloud - frostHold) : ghost;
    return mix(held, cloud, frostCloud);
}

vec3 shadeOf(vec3 color) {
    float luminance = clamp(dot(color, LUMA), 0.0, 1.0);
    return color * (1.0 - bodyShade * luminance * luminance);
}

vec3 faceOf(vec3 color) {
    float luminance = dot(color, LUMA);
    color = mix(vec3(luminance), color, saturation * (1.0 + adaptiveSaturation * (1.0 - 2.0 * clamp(luminance, 0.0, 1.0))));
    color = (color - 0.5) * contrast + 0.5;
    color *= brightness;
    color = mix(color, tintColor, mix(tintOverDark, tintOverBright, clamp(luminance, 0.0, 1.0)));
    return shadeOf(color);
}
