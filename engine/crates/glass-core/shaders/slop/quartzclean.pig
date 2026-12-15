fragment {
# The page a piece of glass reads when windows lie under it: the frame as it is
# where one of those windows covers a pixel, and the backdrop (the wallpaper
# alone) everywhere else, so that other windows show through glass and the
# desktop's widgets, drawn between the wallpaper and the windows, never do.
# One texel of the frame to one texel of the page, as a blit would copy it.

uniform liveTex:image2d;  # the frame being drawn
uniform backdropTex:image2d;  # the monitor's backdrop, the same size and rows as the frame
uniform origin:i32x2;  # the page's first texel in the frame
uniform count:i32;  # windows below
uniform boxes:f32x4[16];  # each window's box: x, y, width, height in frame texels
uniform corners:f32x2[16];  # its corner radius in texels and Hyprland's rounding_power

output fragColor:f32x4;

# How much of the pixel at p a rounded box covers: within a corner's square the
# outline is |x|^n + |y|^n = r^n, as Hyprland rounds a window.
proc covered(p:f32x2, box:f32x4, corner:f32x2):f32 {
    var halfSize:f32x2 = 0.5 * box.zw;
    var r:f32        = clamp(corner.x, 0.0, min(halfSize.x, halfSize.y));
    var n:f32        = max(corner.y, 1.01);
    var q:f32x2        = abs(p - (box.xy + halfSize)) - halfSize + f32x2(r);
    # The straight sides and all pixels beyond the box are exact here.
    var side:f32 = max(q.x, q.y) - r;
    if side >= 0.5 || min(q.x, q.y) <= 0.0
        return clamp(0.5 - side, 0.0, 1.0);
    var m:f32x2        = max(q, f32x2(0.0));
    var dist:f32     = pow(pow(m.x, n) + pow(m.y, n), 1.0 / n) + min(max(q.x, q.y), 0.0) - r;
    return clamp(0.5 - dist, 0.0, 1.0);
}

proc main() {
    var at:i32x2   = origin + i32x2(pixel.xy);
    var p:f32x2    = f32x2(at) + 0.5;
    var seen:f32 = 0.0;
    for i from 0 until 16 {
        if i >= count || seen >= 1.0
            break;
        seen = max(seen, covered(p, boxes[i], corners[i]));
    }
    var live:f32x4 = fetch(liveTex, at, 0);
    var back:f32x4 = fetch(backdropTex, at, 0);
    fragColor = mix(back, live, seen);
}
}
