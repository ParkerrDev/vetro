#version 300 es
precision highp float;
uniform sampler2D tex;
uniform sampler2D previous;
uniform vec2 invPreviousSize;
uniform vec2 boxSize;
uniform vec2 margin;
uniform vec2 maskUvScale;
uniform float threshold;
uniform int scale;
uniform int compare;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;

void main() {
    vec2 p = (floor(gl_FragCoord.xy) + 0.5) * float(scale) - margin;
    float inside = 0.0;
    if (p.x >= 0.0 && p.y >= 0.0 && p.x < boxSize.x && p.y < boxSize.y) {
        inside = step(threshold, texture(tex, p / boxSize * maskUvScale).a);
    }
    if (compare == 1 && abs(texture(previous, gl_FragCoord.xy * invPreviousSize).r - inside) < 0.5) {
        discard;
    }
    fragColor = vec4(inside, inside, inside, 1.0);
}
