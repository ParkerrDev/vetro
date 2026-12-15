#version 300 es
precision highp float;
uniform sampler2D tex;
uniform ivec2 lowTexel;
uniform ivec2 highTexel;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;
const float NONE = 65535.0;

bool pane(ivec2 at) {
    return texelFetch(tex, clamp(at, lowTexel, highTexel), 0).r >= 0.5;
}

vec4 pack(vec2 at) {
    vec2 hi = floor(at / 256.0);
    vec2 lo = at - hi * 256.0;
    return vec4(hi.x, lo.x, hi.y, lo.y) / 255.0;
}

void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    bool in0 = pane(at);
    bool edge = in0 && (!pane(at + ivec2(1, 0)) || !pane(at - ivec2(1, 0)) || !pane(at + ivec2(0, 1)) || !pane(at - ivec2(0, 1)));
    fragColor = edge ? pack(vec2(at)) : pack(vec2(NONE));
}
