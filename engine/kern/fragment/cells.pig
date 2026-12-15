fragment {
uniform tex:image2d;  # the field
uniform lowTexel:i32x2;
uniform highTexel:i32x2;
uniform cellSize:i32;

input v_texcoord:f32x2;
output fragColor:f32x4;

proc main() {
    var cell:i32x2  = i32x2(pixel.xy) * cellSize;
    var most:f32  = 0.0;
    var least:f32 = 1.0;
    for j from -1 through cellSize {
        for i from -1 through cellSize {
            var at:i32x2 = cell + i32x2(i, j);
            if at.x < lowTexel.x || at.y < lowTexel.y || at.x > highTexel.x || at.y > highTexel.y
                continue;
            var v:f32 = fetch(tex, at, 0).b;
            most    = max(most, v);
            least   = min(least, v);
        }
    }
    fragColor = f32x4(most, least, 0.0, 1.0);
}
}
