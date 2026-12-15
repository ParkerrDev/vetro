fragment {
uniform tex:image2d;
uniform texelStep:f32x2;  # one texel along the blur axis, in uv
uniform uvLow:f32x2;  # centre of the first and last texel that hold data
uniform uvHigh:f32x2;
uniform uvScale:f32x2;  # v_texcoord to source uv
uniform sigma:f32;  # texels
uniform pairs:i32;  # filtered fetches on each side of the centre

uniform applyFace:i32;  # on the last pass: 1 for the face, 2 to divide a weighted copy by its weight
uniform saturation:f32;
uniform brightness:f32;
uniform contrast:f32;
uniform tintColor:f32x3;
uniform tintOverDark:f32;
uniform tintOverBright:f32;

input v_texcoord:f32x2;
output fragColor:f32x4;

let LUMA:f32x3 = param LUMA;

# The material: colour comes through stronger than light and dark do, then a
# tint by an amount that follows the luminance behind, so that what is written
# on the pane keeps its contrast.
proc faceOf(color:f32x3):f32x3 {
    var luminance:f32 = dot(color, LUMA);
    color = mix(f32x3(luminance), color, saturation);
    color = (color - 0.5) * contrast + 0.5;
    color *= brightness;
    return clamp(mix(color, tintColor, mix(tintOverDark, tintOverBright, clamp(luminance, 0.0, 1.0))), 0.0, 1.0);
}

proc main() {
    var uv:f32x2        = v_texcoord * uvScale;
    var inverse:f32   = -0.5 / (sigma * sigma);
    var sum:f32x4       = sample(tex, clamp(uv, uvLow, uvHigh));
    var weightSum:f32 = 1.0;
    for i from 0 until pairs {
        var x1:f32 = f32(2 * i + 1);
        var x2:f32 = x1 + 1.0;
        var w1:f32 = exp(x1 * x1 * inverse);
        var w2:f32 = exp(x2 * x2 * inverse);
        var w:f32  = w1 + w2;
        var o:f32x2  = texelStep * ((x1 * w1 + x2 * w2) / w);
        sum += w * (sample(tex, clamp(uv + o, uvLow, uvHigh)) + sample(tex, clamp(uv - o, uvLow, uvHigh)));
        weightSum += 2.0 * w;
    }
    var blurred:f32x4 = sum / weightSum;
    if applyFace == 2
        # reduce.frag left colour times weight, and the weight in alpha
        fragColor = f32x4(clamp(blurred.rgb / max(blurred.a, 0.004), 0.0, 1.0), 1.0);
    else
        fragColor = applyFace == 1 ? f32x4(faceOf(blurred.rgb), 1.0) : blurred;
}
}
