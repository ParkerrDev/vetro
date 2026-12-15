fragment {
uniform tex:image2d;  # the layer's surface, premultiplied
uniform previous:image2d;  # this pass's output at the last field build
uniform invPreviousSize:f32x2;  # 1 / texels of that texture
uniform boxSize:f32x2;  # layer box, device pixels
uniform margin:f32x2;  # device pixels of margin left and above the box
uniform maskUvScale:f32x2;  # box uv to surface texture uv
uniform threshold:f32;  # alpha from which a pixel is pane
uniform scale:i32;  # device pixels per texel
uniform compare:i32;  # 1: keep only the texels that differ from previous

input v_texcoord:f32x2;
output fragColor:f32x4;

proc main() {
    var p:f32x2      = (floor(pixel.xy) + 0.5) * f32(scale) - margin;
    var inside:f32 = 0.0;
    if p.x >= 0.0 && p.y >= 0.0 && p.x < boxSize.x && p.y < boxSize.y
        inside = step(threshold, sample(tex, p / boxSize * maskUvScale).a);
    if compare == 1 && abs(sample(previous, pixel.xy * invPreviousSize).r - inside) < 0.5
        discard;
    fragColor = f32x4(inside, inside, inside, 1.0);
}
}
