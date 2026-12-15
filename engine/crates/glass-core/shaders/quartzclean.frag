#version 300 es
precision highp float;
uniform sampler2D liveTex;
uniform sampler2D backdropTex;
uniform ivec2 origin;
uniform int count;
uniform vec4 boxes[16];
uniform vec2 corners[16];
layout(location = 0) out vec4 fragColor;

float covered(vec2 p, vec4 box, vec2 corner) {
    vec2 halfSize = 0.5 * box.zw;
    float r = clamp(corner.x, 0.0, min(halfSize.x, halfSize.y));
    float n = max(corner.y, 1.01);
    vec2 q = abs(p - (box.xy + halfSize)) - halfSize + vec2(r);
    float side = max(q.x, q.y) - r;
    if (side >= 0.5 || min(q.x, q.y) <= 0.0) {
        return clamp(0.5 - side, 0.0, 1.0);
    }
    vec2 m = max(q, vec2(0.0));
    float dist = pow(pow(m.x, n) + pow(m.y, n), 1.0 / n) + min(max(q.x, q.y), 0.0) - r;
    return clamp(0.5 - dist, 0.0, 1.0);
}

void main() {
    ivec2 at = origin + ivec2(gl_FragCoord.xy);
    vec2 p = vec2(at) + 0.5;
    float seen = 0.0;
    for (int i = 0; i < 16; i += 1) {
        if (i >= count || seen >= 1.0) {
            break;
        }
        seen = max(seen, covered(p, boxes[i], corners[i]));
    }
    vec4 live = texelFetch(liveTex, at, 0);
    vec4 back = texelFetch(backdropTex, at, 0);
    fragColor = mix(back, live, seen);
}
