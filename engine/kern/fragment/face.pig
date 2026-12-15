fragment {
uniform tex:image2d;  # frosted copy of what lies behind this pane, face applied; or, layered, its cloud
uniform quadOrigin:f32x2;  # box-local device pixels of the quad's top left
uniform quadSize:f32x2;
uniform frostOrigin:f32x2;  # box-local device pixels of the frost texture's top left
uniform invFrostSize:f32x2;  # 1 / device pixels the frost texture spans
uniform opacity:f32;  # glass_opacity times the layer's fade
uniform noiseStrength:f32;
uniform layered:i32;  # 1 when the frost is the current material's two copies, and the face is still to apply

input v_texcoord:f32x2;
output fragColor:f32x4;

let LUMA:f32x3 = param LUMA;

use LAYERED;

# hash12 from "Hash without Sine" (Dave Hoskins)
proc pixelHash(p:f32x2):f32 {
    var p3:f32x3 = fract(f32x3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

proc main() {
    var p:f32x2     = quadOrigin + v_texcoord * quadSize;
    var color:f32x3 = sample(tex, (p - frostOrigin) * invFrostSize).rgb;
    if layered == 1
        color = clamp(faceOf(layeredFrost(p, color)), 0.0, 1.0);
    if noiseStrength > 0.001
        color = clamp(color + (pixelHash(floor(p)) - 0.5) * noiseStrength * 0.1, 0.0, 1.0);
    fragColor = f32x4(color * opacity, opacity);
}
}
