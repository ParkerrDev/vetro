#version 300 es
precision highp float;
uniform sampler2D tex;
uniform vec2 boxSize;
uniform vec2 margin;
uniform vec2 maskUvScale;
uniform float threshold;
uniform int scale;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;

void main() {
    vec2 texel = floor(gl_FragCoord.xy);
    float sum = 0.0;
    for (int j = 0; j < scale; j += 1) {
        for (int i = 0; i < scale; i += 1) {
            vec2 p = texel * float(scale) + vec2(float(i), float(j)) + 0.5 - margin;
            if (p.x < 0.0 || p.y < 0.0 || p.x >= boxSize.x || p.y >= boxSize.y) {
                continue;
            }
            sum += step(threshold, texture(tex, p / boxSize * maskUvScale).a);
        }
    }
    float share = sum / float(scale * scale);
    fragColor = vec4(share, share, share, 1.0);
}
