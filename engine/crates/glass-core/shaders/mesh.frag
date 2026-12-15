#version 300 es
precision highp float;
uniform sampler2D tex;
uniform float alpha;
uniform int pane;
uniform vec2 texSize;
uniform vec4 shape;
uniform float radius;
uniform float power;
in vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;

float paneDistance(vec2 point) {
    vec2 half_ = shape.zw * 0.5;
    float r = min(radius, min(half_.x, half_.y));
    vec2 q = abs(point - (shape.xy + half_)) - (half_ - vec2(r));
    vec2 corner = max(q, vec2(0.0));
    float p = max(power, 1.0);
    float out_ = corner.x > 0.0 || corner.y > 0.0 ? pow(pow(corner.x, p) + pow(corner.y, p), 1.0 / p) : 0.0;
    return out_ + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    vec4 colour = texture(tex, v_texcoord);
    if (pane != 0) {
        float cover = clamp(0.5 - paneDistance(v_texcoord * texSize), 0.0, 1.0);
        colour = pane == 1 ? vec4(colour.rgb, 1.0) * cover : colour * (1.0 - cover);
    }
    fragColor = colour * alpha;
}
