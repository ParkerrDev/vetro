fragment {
# One pass of the jump flood: each texel keeps whichever point of the outline,
# among those its neighbours a step away name, is nearest to it. Run with steps
# halving from half the field's size to one, every texel ends up naming the
# nearest point of the outline, give or take a texel.

uniform tex:image2d;  # the last pass: packed coordinates of a point of the outline
uniform lowTexel:i32x2;  # the first and last texel that hold data (all of the
uniform highTexel:i32x2;  # field, or the part of it that is built again)
uniform stepSize:i32;

input v_texcoord:f32x2;
output fragColor:f32x4;

let NONE:f32 = 65535.0;

proc unpack(c:f32x4):f32x2 {
    var b:f32x4 = floor(c * 255.0 + 0.5);
    return f32x2(b.x * 256.0 + b.y, b.z * 256.0 + b.w);
}

proc pack(at:f32x2):f32x4 {
    var hi:f32x2 = floor(at / 256.0);
    var lo:f32x2 = at - hi * 256.0;
    return f32x4(hi.x, lo.x, hi.y, lo.y) / 255.0;
}

proc main() {
    var at:i32x2   = i32x2(pixel.xy);
    var here:f32x2 = f32x2(at);
    var best:f32x2 = f32x2(NONE);
    var bestDistance:f32 = 1.0e20;
    for j from -1 through 1 {
        for i from -1 through 1 {
            var from:i32x2 = at + i32x2(i, j) * stepSize;
            if from.x < lowTexel.x || from.y < lowTexel.y || from.x > highTexel.x || from.y > highTexel.y
                continue;
            var seed:f32x2 = unpack(fetch(tex, from, 0));
            if seed.x >= NONE
                continue;
            var d:f32x2 = seed - here;
            var distance:f32 = dot(d, d);
            if distance < bestDistance {
                bestDistance = distance;
                best = seed;
            }
        }
    }
    fragColor = pack(best);
}
}
