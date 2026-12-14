// Finite benchmark domain. Sizes and coordinates fit signed 32-bit pixels.
#include <glass_ffi.h>
#include <math.h>

static int reduction(float f) { return f >= 14 ? 8 : f >= 7 ? 4 : f >= 3 ? 2 : 1; }

int c_frost(float f, GlassFrostPlan* out) {
    int r = reduction(f);
    float s = f / r;
    s = sqrtf(fmaxf(0, s * s - (r > 1 ? 0.25f : 0)));
    float per = 3 * s / 2 / 8;
    int n = (int)ceilf(per * per);
    n = n < 1 ? 1 : n > 4 ? 4 : n;
    float sigma = s / sqrtf(n);
    int pairs = (int)ceilf(3 * sigma / 2);
    *out = (GlassFrostPlan){r, s, s > 0.3f, n, sigma, pairs < 1 ? 1 : pairs > 8 ? 8 : pairs};
    return 0;
}

int c_sample(const GlassSampleQuery* q, GlassRect* out) {
    const int step = reduction(q->frost);
    double reach = q->reach + step;
    double left = q->box_x + q->pane.x, top = q->box_y + q->pane.y;
    double x = fmax(0, floor((left - reach) / step) * step);
    double y = fmax(0, floor((top - reach) / step) * step);
    double x2 = fmin((int)q->source_w / step * step, ceil((left + q->pane.w + reach) / step) * step);
    double y2 = fmin((int)q->source_h / step * step, ceil((top + q->pane.h + reach) / step) * step);
    *out = x2 <= x || y2 <= y ? (GlassRect){0} : (GlassRect){x, y, x2 - x, y2 - y};
    return 0;
}

// The benchmark uses valid finite durations, bounces and timesteps.
int c_spring(GlassSpring* s, double dt) {
    const double w = 6.283185307179586 / s->duration, z = 1 - s->bounce;
    const double x = s->position - s->target, v = s->velocity;
    double displacement, velocity;
    if (fabs(z - 1) < 1e-6) {
        double b = v + w * x, decay = exp(-w * dt);
        displacement = decay * (x + b * dt);
        velocity = decay * (v - w * (b * dt));
    } else if (z < 1) {
        double d = w * sqrt(1 - z * z), decay = exp(-z * w * dt), a = sin(d * dt), b = cos(d * dt);
        displacement = decay * (x * b + (v + z * w * x) / d * a);
        velocity = decay * (v * b - (z * w * v + w * w * x) / d * a);
    } else {
        double r = w * sqrt(z * z - 1), p = -z * w + r, q = -z * w - r;
        double a = (v - q * x) / (p - q), b = x - a, e = exp(p * dt), f = exp(q * dt);
        displacement = a * e + b * f;
        velocity = a * p * e + b * q * f;
    }
    s->position = s->target + displacement;
    s->velocity = velocity;
    return 0;
}
