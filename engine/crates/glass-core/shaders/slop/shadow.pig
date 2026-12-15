fragment {
uniform tex:image2d;  # blurred coverage for the drop shadow
uniform quadOrigin:f32x2;  # box-local device pixels of the quad's top left
uniform quadSize:f32x2;
uniform fieldMargin:f32x2;  # device pixels of field left and above the box
uniform invShadowSize:f32x2;  # 1 / device pixels the shadow texture spans
uniform shadowOffset:f32x2;  # device pixels
uniform shadowOpacity:f32;  # times the layer's fade

input v_texcoord:f32x2;
output fragColor:f32x4;

proc main() {
    var p:f32x2    = quadOrigin + v_texcoord * quadSize;
    fragColor = f32x4(0.0, 0.0, 0.0, shadowOpacity * sample(tex, (p - shadowOffset + fieldMargin) * invShadowSize).r);
}
}
