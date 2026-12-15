fragment {
uniform tex:image2d;  # the frame so far
uniform sourceOrigin:f32x2;  # top left of the rectangle read, in source pixels
uniform invSourceSize:f32x2;  # 1 / the source's size in pixels
uniform scale:i32;  # source pixels per output texel: 2, 4 or 8
uniform whiteWeight:f32;  # how many times more white weighs than black in the mean; 0 for a plain mean

input v_texcoord:f32x2;
output fragColor:f32x4;

let LUMA:f32x3 = param LUMA;

proc main() {
    var corner:f32x2 = sourceOrigin + floor(pixel.xy) * f32(scale);
    var groups:i32 = scale / 2;
    var sum:f32x4    = f32x4(0.0);
    for j from 0 until groups {
        for i from 0 until groups {
            var texel:f32x4 = sample(tex, (corner + f32x2(f32(2 * i + 1), f32(2 * j + 1))) * invSourceSize);
            # A weighted mean survives the blurs that follow when each texel carries its
            # weight: colour times weight, and the weight itself in alpha, which the last
            # of them divides by (frostblur.frag). The weight is kept to 1 at most.
            if whiteWeight > 0.0 {
                var color:f32x3  = clamp(texel.rgb, 0.0, 1.0);
                var weight:f32 = mix(1.0, whiteWeight, dot(color, LUMA)) / max(1.0, whiteWeight);
                texel = f32x4(color * weight, weight);
            }
            sum += texel;
        }
    }
    # clamped: an out-of-range texel of a float framebuffer would dominate everything after
    fragColor = clamp(sum / f32(groups * groups), 0.0, 1.0);
}
}
