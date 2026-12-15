fragment {
# Where the outline moved, coarsely: the question (outline.frag comparing, over
# a target cleared first) writes only the texels that differ, so a block of
# them is marked here when any of its texels was written. Read back, the marks
# bound the part of the field that has to be built again.

uniform tex:image2d;  # the question's output: alpha 1 where the outline differs, 0 elsewhere
uniform highTexel:i32x2;  # the last texel of it that holds data
uniform blockSize:i32;  # its texels a side per texel here

input v_texcoord:f32x2;
output fragColor:f32x4;

proc main() {
    var origin:i32x2 = i32x2(pixel.xy) * blockSize;
    var moved:f32  = 0.0;
    for j from 0 until blockSize {
        for i from 0 until blockSize {
            var at:i32x2 = origin + i32x2(i, j);
            if at.x > highTexel.x || at.y > highTexel.y
                continue;
            moved = max(moved, fetch(tex, at, 0).a);
        }
    }
    fragColor = f32x4(moved, 0.0, 0.0, 1.0);
}
}
