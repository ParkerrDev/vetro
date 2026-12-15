library {
# The frost of Apple's current material, and its face: put into the shaders
# that draw the pane where they name it (crate::shaders). It reads LUMA,
# which the shader it is put into declares.

uniform sharpTex:image2d;  # the page behind this pane as it is, at full resolution
uniform sharpOrigin:f32x2;  # box-local device pixels of that copy's top left
uniform invSharpSize:f32x2;  # 1 / device pixels it spans
uniform sharpUvLow:f32x2;  # centre of its first and last texel
uniform sharpUvHigh:f32x2;
uniform ghostSigma:f32;  # deviation of the narrow copy, device pixels
uniform ghostWeight:f32;  # how many times more white weighs than black in it
uniform frostCloud:f32;  # share of the cloud laid over the held ghost
uniform frostHold:f32;  # the ghost is held within this of the cloud: above it when positive, below when negative

uniform saturation:f32;
uniform brightness:f32;
uniform contrast:f32;
uniform tintColor:f32x3;
uniform tintOverDark:f32;
uniform tintOverBright:f32;
uniform adaptiveSaturation:f32;  # saturation is this share more over black, less over white
uniform bodyShade:f32;  # bright content pulled down: rgb *= 1 - this * luma^2

# The page at p, as it is.
proc sharpAt(p:f32x2):f32x3 {
    return sample(sharpTex, clamp((p - sharpOrigin) * invSharpSize, sharpUvLow, sharpUvHigh)).rgb;
}

# What is behind the glass at p, where `cloud` is the wide soft copy of it.
# Through this material the page shows twice. The ghost is a nearly sharp
# copy: four filtered reads a deviation out along each diagonal make a
# Gaussian of that deviation, and in their mean a bright one weighs
# ghostWeight times a dark one, so that through dark glass light detail
# reads bolder and dark detail finer. It is held within frostHold of the
# cloud on one side, and the cloud is laid over it at frostCloud: what is
# written behind the glass stays as pale shapes and never competes with
# what is written on it.
proc layeredFrost(p:f32x2, cloud:f32x3):f32x3 {
    var reach:f32 = max(ghostSigma, 0.25);
    var sum:f32x3   = f32x3(0.0);
    var total:f32 = 0.0;
    for i from 0 until 4 {
        var corner:f32x2 = f32x2(i % 2 == 0 ? -reach : reach, i < 2 ? -reach : reach);
        var texel:f32x3  = sharpAt(p + corner);
        var weight:f32 = mix(1.0, ghostWeight, clamp(dot(texel, LUMA), 0.0, 1.0));
        sum   += weight * texel;
        total += weight;
    }
    var ghost:f32x3 = sum / max(total, 1e-5);
    var held:f32x3  = frostHold > 0.0 ? max(ghost, cloud - frostHold) : frostHold < 0.0 ? min(ghost, cloud - frostHold) : ghost;
    return mix(held, cloud, frostCloud);
}

# The body shade alone: what the hairline, which is neither tinted nor
# saturated, still takes of the face.
proc shadeOf(color:f32x3):f32x3 {
    var luminance:f32 = clamp(dot(color, LUMA), 0.0, 1.0);
    return color * (1.0 - bodyShade * luminance * luminance);
}

# The material: colour comes through stronger than light and dark do, then a
# tint by an amount that follows the luminance behind, so that what is written
# on the pane keeps its contrast, then the shade that pulls down what is
# bright. With adaptiveSaturation and bodyShade at 0 this is the face of the
# first generation, to the bit.
proc faceOf(color:f32x3):f32x3 {
    var luminance:f32 = dot(color, LUMA);
    color = mix(f32x3(luminance), color, saturation * (1.0 + adaptiveSaturation * (1.0 - 2.0 * clamp(luminance, 0.0, 1.0))));
    color = (color - 0.5) * contrast + 0.5;
    color *= brightness;
    color = mix(color, tintColor, mix(tintOverDark, tintOverBright, clamp(luminance, 0.0, 1.0)));
    return shadeOf(color);
}
}
