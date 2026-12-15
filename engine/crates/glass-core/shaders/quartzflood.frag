#version 300 es
precision highp float;
uniform sampler2D tex;
uniform ivec2 lowTexel;
uniform ivec2 highTexel;
uniform int stepSize;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;
const float NONE = 65535.0;

vec2 unpack(vec4 c) {
    vec4 b = floor(c * 255.0 + 0.5);
    return vec2(b.x * 256.0 + b.y, b.z * 256.0 + b.w);
}

vec4 pack(vec2 at) {
    vec2 hi = floor(at / 256.0);
    vec2 lo = at - hi * 256.0;
    return vec4(hi.x, lo.x, hi.y, lo.y) / 255.0;
}

void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    vec2 here = vec2(at);
    vec2 best = vec2(NONE);
    float bestDistance = 1.0e20;
    for (int j = -1; j <= 1; j += 1) {
        for (int i = -1; i <= 1; i += 1) {
            ivec2 from = at + ivec2(i, j) * stepSize;
            if (from.x < lowTexel.x || from.y < lowTexel.y || from.x > highTexel.x || from.y > highTexel.y) {
                continue;
            }
            vec2 seed = unpack(texelFetch(tex, from, 0));
            if (seed.x >= NONE) {
                continue;
            }
            vec2 d = seed - here;
            float distance = dot(d, d);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = seed;
            }
        }
    }
    fragColor = pack(best);
}
