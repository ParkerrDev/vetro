fragment {
uniform tex:image2d;
uniform direction:f32x2;  # (1.0/width, 0.0) for horizontal, (0.0, 1.0/height) for vertical
uniform blurRadius:f32;  # kernel radius in pixels

input v_texcoord:f32x2;
output fragColor:f32x4;

proc main() {
    # Compute sigma from radius (covers ~3 sigma)
    var sigma:f32 = max(blurRadius / 3.0, 0.001);
    var invSigma2:f32 = -0.5 / (sigma * sigma);

    var samples:i32 = min(i32(ceil(blurRadius)), 8);

    # Center tap, clamped: an out-of-range texel from a float framebuffer would otherwise dominate the kernel
    var w0:f32 = 1.0;
    var result:f32x4 = clamp(sample(tex, v_texcoord), 0.0, 1.0) * w0;
    var totalWeight:f32 = w0;

    # Linear sampling: pair adjacent taps (i, i+1) into a single bilinear fetch.
    # The interpolated offset between two texels yields their weighted average
    # in one texture() call, halving the total tap count.
    for i from 1 through samples by 2 {
        var x1:f32 = f32(i);
        var x2:f32 = f32(i + 1);
        var w1:f32 = exp(x1 * x1 * invSigma2);
        var w2:f32 = (i + 1 <= samples) ? exp(x2 * x2 * invSigma2) : 0.0;
        var wSum:f32 = w1 + w2;
        if (wSum < 0.0001) continue;

        # Offset biased toward the heavier weight
        var offset:f32 = (x1 * w1 + x2 * w2) / wSum;

        result += clamp(sample(tex, v_texcoord + direction * offset), 0.0, 1.0) * wSum;
        result += clamp(sample(tex, v_texcoord - direction * offset), 0.0, 1.0) * wSum;
        totalWeight += 2.0 * wSum;
    }

    fragColor = result / totalWeight;
}
}
