fragment {
# A window's picture laid over a mesh that bends it: the genie, a wobbling
# window. The mesh's points carry where in the picture each one shows, and the
# picture is premultiplied, so the whole of it is scaled by how much shows.

# The window's glass is drawn the same way, from a copy of the frame where the
# glass was drawn on it: only the pane is taken from that copy, its rounded
# shape cut out here (a superellipse corner, as Hyprland rounds windows), and
# it is opaque, as the frame is. Over a copy of the whole window, its picture
# gives only what lies outside the pane: the border.

uniform tex:image2d;  # the window's picture, or the copy with its glass
uniform alpha:f32;  # how much of it shows, 0 to 1
uniform pane:i32;  # 1: tex is the copy, and the pane is cut out of it;
                         # 2: tex is the picture, and all but the pane is taken
uniform texSize:f32x2;  # the copy's size, in pixels
uniform shape:f32x4;  # the pane in the copy: x, y, width, height, in pixels
uniform radius:f32;  # its corners' radius, in pixels
uniform power:f32;  # their roundness: 2 is a circle's

input v_texcoord:f32x2;
output fragColor:f32x4;

# How far outside the pane a point is, in pixels: negative inside.
proc paneDistance(point:f32x2):f32 {
    var half_:f32x2 = shape.zw * 0.5;
    var r:f32 = min(radius, min(half_.x, half_.y));
    var q:f32x2 = abs(point - (shape.xy + half_)) - (half_ - f32x2(r));
    var corner:f32x2 = max(q, f32x2(0.0));
    var p:f32 = max(power, 1.0);
    var out_:f32 = corner.x > 0.0 || corner.y > 0.0 ? pow(pow(corner.x, p) + pow(corner.y, p), 1.0 / p) : 0.0;
    return out_ + min(max(q.x, q.y), 0.0) - r;
}

proc main() {
    var colour:f32x4 = sample(tex, v_texcoord);
    if pane != 0 {
        var cover:f32 = clamp(0.5 - paneDistance(v_texcoord * texSize), 0.0, 1.0);
        colour = pane == 1 ? f32x4(colour.rgb, 1.0) * cover : colour * (1.0 - cover);
    }
    fragColor = colour * alpha;
}
}
