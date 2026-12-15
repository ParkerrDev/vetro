fragment {
uniform tex:image2d;  # the layer's surface, premultiplied
uniform boxSize:f32x2;  # layer box, device pixels
uniform margin:f32x2;  # device pixels of margin left and above the box
uniform maskUvScale:f32x2;  # box uv to surface texture uv
uniform threshold:f32;  # alpha from which a pixel is pane
uniform scale:i32;  # device pixels per texel, 1, 2 or 4

input v_texcoord:f32x2;
output fragColor:f32x4;

proc main() {
    var texel:f32x2 = floor(pixel.xy);
    var sum:f32   = 0.0;
    for j from 0 until scale {
        for i from 0 until scale {
            var p:f32x2 = texel * f32(scale) + f32x2(f32(i), f32(j)) + 0.5 - margin;
            if p.x < 0.0 || p.y < 0.0 || p.x >= boxSize.x || p.y >= boxSize.y
                continue;
            sum += step(threshold, sample(tex, p / boxSize * maskUvScale).a);
        }
    }
    var share:f32 = sum / f32(scale * scale);
    fragColor   = f32x4(share, share, share, 1.0);
}
}
