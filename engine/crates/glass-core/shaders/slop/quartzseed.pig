fragment {
# The first pass of the outline's distance field for Apple's shader: every
# texel of pane that has a texel beside it that is not pane is a point of the
# outline, and names itself; every other texel names no one. Coordinates are
# packed exactly into the four bytes, 16 bits each.

uniform tex:image2d;  # coverage: the share of each texel that is pane, in r
uniform lowTexel:i32x2;  # the first and last texel that hold data: all of the
uniform highTexel:i32x2;  # field, or the part of it that is built again

input v_texcoord:f32x2;
output fragColor:f32x4;

let NONE:f32 = 65535.0;

proc pane(at:i32x2):bool {
    return fetch(tex, clamp(at, lowTexel, highTexel), 0).r >= 0.5;
}

proc pack(at:f32x2):f32x4 {
    var hi:f32x2 = floor(at / 256.0);
    var lo:f32x2 = at - hi * 256.0;
    return f32x4(hi.x, lo.x, hi.y, lo.y) / 255.0;
}

proc main() {
    var at:i32x2 = i32x2(pixel.xy);
    var in0:bool = pane(at);
    var edge:bool = in0 && (!pane(at + i32x2(1, 0)) || !pane(at - i32x2(1, 0)) || !pane(at + i32x2(0, 1)) || !pane(at - i32x2(0, 1)));
    fragColor = edge ? pack(f32x2(at)) : pack(f32x2(NONE));
}
}
