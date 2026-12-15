#version 300 es
precision highp float;
uniform sampler2D tex;
uniform vec2 quadOrigin;
uniform vec2 quadSize;
uniform vec2 fieldMargin;
uniform vec2 invShadowSize;
uniform vec2 shadowOffset;
uniform float shadowOpacity;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;

void main() {
    vec2 p = quadOrigin + v_texcoord * quadSize;
    fragColor = vec4(0.0, 0.0, 0.0, shadowOpacity * texture(tex, (p - shadowOffset + fieldMargin) * invShadowSize).r);
}
