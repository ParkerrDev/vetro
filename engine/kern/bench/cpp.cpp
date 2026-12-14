#include <algorithm>
#include <cmath>
#include <glass_ffi.h>

static int reduction(float f) {
    if (f < 3)
        return 1;
    if (f < 7)
        return 2;
    return f < 14 ? 4 : 8;
}

int cpp_frost(float f, GlassFrostPlan* out) {
    const int scale = reduction(f);
    const float wanted = f / scale;
    const float s = std::sqrt(std::max(0.f, wanted * wanted - (scale > 1 ? .25f : 0.f)));
    const float per = 3 * s / 2 / 8;
    const int passes = std::clamp(int(std::ceil(per * per)), 1, 4);
    const float width = s / std::sqrt(float(passes));
    *out = {scale, s, s > .3f, passes, width, std::clamp(int(std::ceil(3 * width / 2)), 1, 8)};
    return 0;
}

int cpp_sample(const GlassSampleQuery* q, GlassRect* out) {
    const int step = reduction(q->frost);
    const double pad = q->reach + step;
    auto start = [&](double t) { return std::max(0, int(std::floor((t - pad) / step)) * step); };
    auto end = [&](double t, double size) {
        return std::min(int(size) / step, int(std::ceil((t + pad) / step))) * step;
    };
    const double left = q->box_x + q->pane.x, top = q->box_y + q->pane.y;
    const int x = start(left), y = start(top);
    const int w = end(left + q->pane.w, q->source_w) - x, h = end(top + q->pane.h, q->source_h) - y;
    *out = w > 0 && h > 0 ? GlassRect{double(x), double(y), double(w), double(h)} : GlassRect{};
    return 0;
}

int cpp_spring(GlassSpring* s, double dt) {
    const auto x = s->position - s->target, v = s->velocity;
    const auto w = 6.283185307179586 / s->duration, z = 1 - s->bounce;
    auto finish = [&](double dx, double speed) {
        s->position = s->target + dx;
        s->velocity = speed;
        return 0;
    };
    if (std::abs(z - 1) < 1e-6) {
        const auto e = std::exp(-w * dt), b = v + w * x;
        return finish(e * (x + b * dt), e * (v - w * (b * dt)));
    }
    if (z < 1) {
        const auto f = w * std::sqrt(1 - z * z), e = std::exp(-z * w * dt);
        const auto a = std::sin(f * dt), b = std::cos(f * dt);
        return finish(e * (x * b + (v + z * w * x) / f * a), e * (v * b - (z * w * v + w * w * x) / f * a));
    }
    const auto root = w * std::sqrt(z * z - 1), r = -z * w + root, q = -z * w - root;
    const auto a = (v - q * x) / (r - q), b = x - a, p = std::exp(r * dt), t = std::exp(q * dt);
    return finish(a * p + b * t, a * r * p + b * q * t);
}
