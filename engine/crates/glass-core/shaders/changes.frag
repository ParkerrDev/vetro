#version 300 es
precision highp float;
uniform sampler2D tex;
uniform ivec2 highTexel;
uniform int blockSize;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;

void main() {
    ivec2 origin = ivec2(gl_FragCoord.xy) * blockSize;
    float moved = 0.0;
    for (int j = 0; j < blockSize; j += 1) {
        for (int i = 0; i < blockSize; i += 1) {
            ivec2 at = origin + ivec2(i, j);
            if (at.x > highTexel.x || at.y > highTexel.y) {
                continue;
            }
            moved = max(moved, texelFetch(tex, at, 0).a);
        }
    }
    fragColor = vec4(moved, 0.0, 0.0, 1.0);
}
