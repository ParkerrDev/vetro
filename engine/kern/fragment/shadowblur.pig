fragment {
uniform tex:image2d;
uniform texelStep:f32x2;  # one source texel along the blur axis, in uv
uniform uvLow:f32x2;  # centre of the first and last texel that hold data
uniform uvHigh:f32x2;
uniform uvScale:f32x2;  # v_texcoord to source uv
uniform uvOffset:f32x2;
uniform sigma:f32;  # source texels
uniform radius:i32;

input v_texcoord:f32x2;
output fragColor:f32x4;

proc main() {
    var uv:f32x2        = v_texcoord * uvScale + uvOffset;
    var inverse:f32   = -0.5 / (sigma * sigma);
    var sum:f32       = sample(tex, clamp(uv, uvLow, uvHigh)).r;
    var weightSum:f32 = 1.0;
    for i from 1 through radius {
        var w:f32 = exp(f32(i * i) * inverse);
        sum += w * (sample(tex, clamp(uv + texelStep * f32(i), uvLow, uvHigh)).r + sample(tex, clamp(uv - texelStep * f32(i), uvLow, uvHigh)).r);
        weightSum += 2.0 * w;
    }
    var s:f32   = sum / weightSum;
    fragColor = f32x4(s, s, s, 1.0);
}
}
