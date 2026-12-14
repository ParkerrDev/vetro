// Only dispatch here after checking CPU and OS support in the baseline object.
#include "scalar.h"
#include "scalar.hpp"
#include <initializer_list>

#ifdef VETRO_TEST_KERN
extern size_t kernCalls, scalarCalls;
#endif

namespace scalar {
// Check rounding-sensitive values once. A different host math implementation
// can use the original stream without changing its numerical behavior.
bool compatible() {
    for (volatile double x : {0x1.376e3f90cff74p-3, 0x1.d4daad7ca705cp-3, 0x1.1ec36fbc3f54cp-2}) {
        if (kern_scalar::fastExp(x) != std::exp(x))
            return false;
    }
    return true;
}

int frost(float f, GlassFrostPlan* out) {
    double result[6]{};
    if (!kern_scalar::frost(f, result)) {
#ifdef VETRO_TEST_KERN
        ++kernCalls;
        ++scalarCalls;
#endif
        *out = {int(result[0]), float(result[1]), unsigned(result[2]),
                int(result[3]), float(result[4]), int(result[5])};
        return 0;
    }
    return stream_frost(f, out);
}

int sample(const GlassSampleQuery* q, GlassRect* out) {
    double result[4]{};
    if (!kern_scalar::sample(q->pane.x, q->pane.y, q->pane.w, q->pane.h, q->box_x, q->box_y, q->source_w, q->source_h,
                             q->frost, q->reach, result)) {
#ifdef VETRO_TEST_KERN
        ++kernCalls;
        ++scalarCalls;
#endif
        *out = {result[0], result[1], result[2], result[3]};
        return 0;
    }
    return stream_sample(q, out);
}

int spring(GlassSpring* s, double dt) {
    double result[2]{};
    if (!kern_scalar::spring(s->position, s->velocity, s->target, s->duration, s->bounce, dt, result)) {
#ifdef VETRO_TEST_KERN
        ++kernCalls;
        ++scalarCalls;
#endif
        s->position = result[0];
        s->velocity = result[1];
        return 0;
    }
    return stream_spring(s, dt);
}

} // namespace scalar
