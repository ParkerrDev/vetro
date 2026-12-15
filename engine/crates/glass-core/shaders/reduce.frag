#version 300 es
precision highp float;
uniform sampler2D tex;
uniform vec2 sourceOrigin;
uniform vec2 invSourceSize;
uniform int scale;
uniform float whiteWeight;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;
const vec3 LUMA = @LUMA@;

void main() {
    vec2 corner = sourceOrigin + floor(gl_FragCoord.xy) * float(scale);
    int groups = scale / 2;
    vec4 sum = vec4(0.0);
    for (int j = 0; j < groups; j += 1) {
        for (int i = 0; i < groups; i += 1) {
            vec4 texel = texture(tex, (corner + vec2(float(2 * i + 1), float(2 * j + 1))) * invSourceSize);
            if (whiteWeight > 0.0) {
                vec3 color = clamp(texel.rgb, 0.0, 1.0);
                float weight = mix(1.0, whiteWeight, dot(color, LUMA)) / max(1.0, whiteWeight);
                texel = vec4(color * weight, weight);
            }
            sum += texel;
        }
    }
    fragColor = clamp(sum / float(groups * groups), 0.0, 1.0);
}
