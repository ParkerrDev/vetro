fragment {
uniform tex:image2d;
uniform direction:i32x2;  # (1, 0) or (0, 1)
uniform lowTexel:i32x2;  # first and last texel that hold data, inclusive
uniform highTexel:i32x2;
uniform sigma:f32;  # texels
uniform radius:i32;  # texels
uniform packedInput:i32;  # 1 when tex holds 16 bits in r and g

input v_texcoord:f32x2;
output fragColor:f32x4;

proc value(at:i32x2):f32 {
    var c:f32x4 = fetch(tex, clamp(at, lowTexel, highTexel), 0);
    return packedInput == 1 ? (c.r * 65280.0 + c.g * 255.0) / 65535.0 : c.r;
}

proc main() {
    var at:i32x2        = i32x2(pixel.xy);
    var inverse:f32   = -0.5 / (sigma * sigma);
    var sum:f32       = value(at);
    var weightSum:f32 = 1.0;
    for i from 1 through radius {
        var w:f32 = exp(f32(i * i) * inverse);
        sum += w * (value(at + direction * i) + value(at - direction * i));
        weightSum += 2.0 * w;
    }
    var v:f32    = clamp(sum / weightSum, 0.0, 1.0) * 65535.0;
    var high:f32 = floor(v / 256.0);
    fragColor  = f32x4(high / 255.0, (v - high * 256.0) / 255.0, 0.0, 1.0);
}
}
