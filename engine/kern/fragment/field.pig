fragment {
uniform tex:image2d;  # blurred coverage, 16 bits in r and g
uniform lowTexel:i32x2;
uniform highTexel:i32x2;

input v_texcoord:f32x2;
output fragColor:f32x4;

proc value(at:i32x2):f32 {
    var c:f32x4 = fetch(tex, clamp(at, lowTexel, highTexel), 0);
    return (c.r * 65280.0 + c.g * 255.0) / 65535.0;
}

proc main() {
    var at:i32x2 = i32x2(pixel.xy);
    var v:f32  = value(at);
    var g:f32x2  = f32x2(value(at + i32x2(1, 0)) - value(at - i32x2(1, 0)), value(at + i32x2(0, 1)) - value(at - i32x2(0, 1)));
    var l:f32  = length(g);
    var n:f32x2  = l > 1e-5 ? g / l : f32x2(0.0);
    fragColor = f32x4(n * 0.5 + 0.5, v, 1.0);
}
}
