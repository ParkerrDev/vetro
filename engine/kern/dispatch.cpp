// Only this translation unit knows the wire layout of the numeric task.
// The linker keeps every original glass_* entry available as __real_glass_*.
#include "scalar.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <glass_ffi.h>
#include <initializer_list>
#include <memory>
#include <new>
#include <type_traits>
#ifdef VETRO_TEST_KERN
size_t kernCalls = 0, kernMaps = 0, aotMaps = 0, scalarCalls = 0;
#endif

extern "C" int glass_run(const void*, size_t, void*, size_t);
extern "C" {
#define ENTRY(name) extern decltype(glass_##name) __real_glass_##name, __wrap_glass_##name;
#include "operations.inc"
#undef ENTRY
}

namespace {
static_assert(GLASS_ABI_VERSION == 9 && GLASS_LENS_TABLE_SIZE == 1024 && GLASS_WOBBLE_FLOATS == 50);
static_assert(sizeof(GlassLayout) == 72 && offsetof(GlassLayout, small) == 68);
static_assert(sizeof(GlassFrostPlan) == 24 && sizeof(GlassDrawConstants) == 36);
static_assert(sizeof(GlassReaches) == 24 && sizeof(GlassFrame) == 128);

enum class Backend { Rust, Stream, Scalar };
const Backend backend = [] {
    const char* value = std::getenv("VETRO_GLASS_BACKEND");
    if (value && std::strcmp(value, "rust") == 0)
        return Backend::Rust;
    if ((value && std::strcmp(value, "stream") == 0) || !__builtin_cpu_supports("avx2") ||
        !__builtin_cpu_supports("fma") || !scalar::compatible())
        return Backend::Stream;
    return Backend::Scalar;
}();
bool enabled() { return backend != Backend::Rust; }

bool run(const double* input, size_t count, void* out, size_t bytes) {
    if (!enabled())
        return false;
    const bool ok = glass_run(input, count * sizeof(double), out, bytes);
#ifdef VETRO_TEST_KERN
    ++kernCalls;
    if (!ok)
        std::abort(); // A task fault must never count as a differential pass.
#endif
    return ok;
}

template <class T> bool compute(T* out, std::initializer_list<double> args) {
    static_assert(std::is_trivially_copyable_v<T>);
    T value{};
    if (!out || !run(args.begin(), args.size(), &value, sizeof(value)))
        return false;
    *out = value;
    return true;
}

struct Sheet {
    double offsets[50], velocities[50];
    int32_t held, settled;
};

struct Request {
    double args[120];
    size_t count;
    Request(int op, const GlassWobble& w, std::initializer_list<double> extra) : count(102 + extra.size()) {
        args[0] = op;
        std::copy_n(w.offset, 50, args + 1);
        std::copy_n(w.velocity, 50, args + 51);
        args[101] = w.held;
        std::copy(extra.begin(), extra.end(), args + 102);
    }
};

int update(int op, GlassWobble* state, std::initializer_list<double> args) {
    if (!state || args.size() > 18)
        return -1;
    Request input(op, *state, args);
    Sheet result{};
    if (!run(input.args, input.count, &result, sizeof(result)))
        return -1;
    std::copy_n(result.offsets, 50, state->offset);
    std::copy_n(result.velocities, 50, state->velocity);
    state->held = result.held;
    return result.settled;
}

bool valid(const GlassMesh* m) {
    return m && m->points && reinterpret_cast<uintptr_t>(m->points) % alignof(float) == 0 && m->cols &&
           m->cols <= 64 && m->rows && m->rows <= 64 && m->capacity >= 2 * (m->cols + 1) * (m->rows + 1) &&
           m->capacity <= PTRDIFF_MAX / sizeof(float);
}

int mesh(const GlassMesh& m, const double* args, size_t count) {
    const int points = (m.cols + 1) * (m.rows + 1);
    return run(args, count, m.points, 2 * points * sizeof(float)) ? points : -1;
}
} // namespace

#ifdef VETRO_TEST_KERN
bool usingScalar() { return backend == Backend::Scalar; }
#endif

extern "C" {
int stream_frost(float f, GlassFrostPlan* out) {
    if (compute(out, {1, f}))
        return 0;
    return __real_glass_frost_plan(f, out);
}

int __wrap_glass_frost_plan(float f, GlassFrostPlan* out) {
    if (backend == Backend::Scalar && out)
        return scalar::frost(f, out);
    return stream_frost(f, out);
}

int __wrap_glass_layout(const GlassParams* p, double w, double h, GlassLayout* out) {
    if (p && compute(out, {2, p->lens.bezel_width, p->shadow_radius, p->shadow_opacity, p->shadow_offset, w, h}))
        return 0;
    return __real_glass_layout(p, w, h, out);
}

int stream_sample(const GlassSampleQuery* q, GlassRect* out) {
    if (q && compute(out, {3, q->pane.x, q->pane.y, q->pane.w, q->pane.h, q->box_x, q->box_y, q->source_w,
                           q->source_h, q->frost, double(q->reach)}))
        return 0;
    return __real_glass_sample_rect(q, out);
}

int __wrap_glass_sample_rect(const GlassSampleQuery* q, GlassRect* out) {
    if (backend == Backend::Scalar && q && out)
        return scalar::sample(q, out);
    return stream_sample(q, out);
}

int __wrap_glass_frame_strips(const GlassRect* r, double band, double corner, GlassFrame* out) {
    if (r && compute(out, {4, r->x, r->y, r->w, r->h, band, corner}))
        return 0;
    return __real_glass_frame_strips(r, band, corner, out);
}

int __wrap_glass_reaches(const GlassParams* p, int32_t shadow, GlassReaches* out) {
    if (p && compute(out, {5, p->frost, p->layered.frost_wide, double(shadow), p->lens.bezel_width}))
        return 0;
    return __real_glass_reaches(p, shadow, out);
}

int __wrap_glass_opacities(const GlassParams* p, float alpha, GlassOpacities* out) {
    if (p && compute(out, {6, p->glass_opacity, p->shadow_opacity, alpha}))
        return 0;
    return __real_glass_opacities(p, alpha, out);
}

int __wrap_glass_lens_table(const GlassLens* l, uint8_t* out, size_t len, double* scale) {
    struct Table {
        double scale;
        uint8_t data[8192];
    } table;
    if (l && out && scale && len >= sizeof(table.data) && len <= PTRDIFF_MAX &&
        compute(&table, {7, l->refractive_index, l->profile_exponent, l->dispersion, double(l->paraxial)})) {
        *scale = table.scale;
        std::memcpy(out, table.data, sizeof(table.data));
        return 0;
    }
    return __real_glass_lens_table(l, out, len, scale);
}

int __wrap_glass_draw_constants(const GlassParams* p, double scale, GlassDrawConstants* out) {
    if (p && compute(out, {8, p->lens.bezel_width, p->lens.refractive_index, double(p->lens.paraxial),
                           p->lens.refraction, p->rim_width, p->lens.dispersion, p->light_angle, scale}))
        return 0;
    return __real_glass_draw_constants(p, scale, out);
}

int __wrap_glass_tone_peak(float dim, float boost, float light, GlassTonePeak* out) {
    if (compute(out, {9, dim, boost, light}))
        return 0;
    return __real_glass_tone_peak(dim, boost, light, out);
}

int stream_spring(GlassSpring* s, double dt) {
    std::array<double, 2> pair;
    if (s && compute(&pair, {10, s->position, s->velocity, s->target, s->duration, s->bounce, dt})) {
        s->position = pair[0];
        s->velocity = pair[1];
        return 0;
    }
    return __real_glass_spring_step(s, dt);
}

int __wrap_glass_spring_step(GlassSpring* s, double dt) {
    if (backend == Backend::Scalar && s)
        return scalar::spring(s, dt);
    return stream_spring(s, dt);
}

int __wrap_glass_selector_stretch(double speed, uint32_t dragging, GlassStretch* out) {
    if (compute(out, {11, speed, double(dragging)}))
        return 0;
    return __real_glass_selector_stretch(speed, dragging, out);
}

int __wrap_glass_rubber_band(double offset, double limit, double* out) {
    if (compute(out, {12, offset, limit}))
        return 0;
    return __real_glass_rubber_band(offset, limit, out);
}

int __wrap_glass_genie_mesh(const GlassRect* r, const GlassMouth* m, double progress, GlassMesh* out) {
    if (r && m && valid(out)) {
        double args[] = {
            13, r->x, r->y, r->w, r->h, m->x, m->y, m->width, progress, double(out->cols), double(out->rows)};
        if (int n = mesh(*out, args, std::size(args)); n >= 0)
            return n;
    }
    return __real_glass_genie_mesh(r, m, progress, out);
}

int __wrap_glass_wobble_hold(GlassWobble* w, double u, double v) {
    if (update(14, w, {u, v}) == 0)
        return 0;
    return __real_glass_wobble_hold(w, u, v);
}

int __wrap_glass_wobble_moved(GlassWobble* w, const GlassWobbleSpec* s, const GlassRect* a, const GlassRect* b) {
    if (s && a && b && update(15, w, {s->reach, a->x, a->y, a->w, a->h, b->x, b->y, b->w, b->h}) == 0)
        return 0;
    return __real_glass_wobble_moved(w, s, a, b);
}

int __wrap_glass_wobble_squeeze(GlassWobble* w, double width, double height, double amount) {
    if (update(16, w, {width, height, amount}) == 0)
        return 0;
    return __real_glass_wobble_squeeze(w, width, height, amount);
}

int __wrap_glass_wobble_step(GlassWobble* w, const GlassWobbleSpec* s, double dt) {
    if (s) {
        if (int value = update(17, w, {s->duration, s->bounce, s->coupling, dt}); value >= 0)
            return value;
    }
    return __real_glass_wobble_step(w, s, dt);
}

int __wrap_glass_wobble_mesh(const GlassWobble* w, const GlassRect* r, GlassMesh* out) {
    if (w && r && valid(out)) {
        Request input(18, *w, {r->x, r->y, r->w, r->h, double(out->cols), double(out->rows)});
        if (int n = mesh(*out, input.args, input.count); n >= 0)
            return n;
    }
    return __real_glass_wobble_mesh(w, r, out);
}

int __wrap_glass_declared_sample(const GlassDeclaredRect* r, double x, double y, GlassSample* out) {
    if (r && compute(out, {19, r->width, r->height, r->radii[0], r->radii[1], r->radii[2], r->radii[3], x, y}))
        return 0;
    return __real_glass_declared_sample(r, x, y, out);
}

int __wrap_glass_union(const GlassSample* s, size_t n, double k, GlassSample* out) {
    if (s && reinterpret_cast<uintptr_t>(s) % alignof(GlassSample) == 0 && out && n && n <= 4) {
        double args[14] = {20, k};
        for (size_t i = 0; i < n; ++i) {
            args[2 + 3 * i] = s[i].distance;
            args[3 + 3 * i] = s[i].normal[0];
            args[4 + 3 * i] = s[i].normal[1];
        }
        GlassSample value{};
        if (run(args, 2 + 3 * n, &value, sizeof(value))) {
            *out = value;
            return 0;
        }
    }
    return __real_glass_union(s, n, k, out);
}
}

static_assert(GLASS_QUARTZ_FLOATS == 116 && GLASS_TUNING_KNOBS == 32);
extern "C" int __wrap_glass_quartz(uint32_t code, GlassQuartz* out) {
    if (code >= 1 && code <= 6 && compute(out, {21, double(code)}))
        return 0;
    return __real_glass_quartz(code, out);
}

extern "C" int __wrap_glass_quartz_tuned(const GlassTuning* t, GlassQuartz* out) {
    if (t && out) {
        double args[33] = {22};
        std::copy_n(t->values, 32, args + 1);
        GlassQuartz value{};
        if (run(args, 33, &value, sizeof(value))) {
            *out = value;
            return 0;
        }
    }
    return __real_glass_quartz_tuned(t, out);
}

extern "C" int __wrap_glass_tuning_default(GlassTuning* t) {
    if (compute(t, {23}))
        return 0;
    return __real_glass_tuning_default(t);
}

extern "C" int __wrap_glass_tuning_set(GlassTuning* t, uint32_t index, float x) {
    if (t && index < 32) {
        double args[35] = {24};
        std::copy_n(t->values, 32, args + 1);
        args[33] = index;
        args[34] = x;
        GlassTuning value{};
        if (run(args, 35, &value, sizeof(value))) {
            *t = value;
            return 0;
        }
    }
    return __real_glass_tuning_set(t, index, x);
}

extern "C" int map_run(const void*, size_t, void*, size_t);
extern "C" int map_aot_run(const void*, size_t, void*, size_t);

namespace {
template <class T> bool room(T* p, size_t n) {
    return !n || (p && reinterpret_cast<uintptr_t>(p) % alignof(T) == 0 && n <= PTRDIFF_MAX / sizeof(T));
}
bool validBuffers(const GlassPaneBuffers& b) {
    return room(b.panes, b.pane_capacity) && room(b.interiors, b.interior_capacity) && room(b.fit, b.fit_capacity);
}

struct Patch {
    GlassRect rect;
    double side;
    GlassRect face;
};
static_assert(sizeof(Patch) == 72 && GLASS_CELL_PIXELS == 8);
constexpr size_t maxPatches = 128;

bool mapCells(const GlassMapRequest& q, GlassPaneBuffers& out) {
    if (!enabled() || !validBuffers(out) || !q.width || !q.height || q.width > 4194304 / q.height)
        return false;
    const size_t size = q.width * q.height;
    if (!q.cells.data || q.cells.len != size * 4 || out.fit_capacity < size)
        return false;
    const double header[] = {double(q.width), double(q.height), double(q.margin), double(q.field_scale),
                             q.sigma,         q.bezel_width,    q.box_w,          q.box_h};
    constexpr size_t offset = maxPatches * sizeof(Patch);
    const size_t input = sizeof(header) + size * 4;
    const size_t output = offset + 4 + size;
    auto data = std::unique_ptr<unsigned char[]>(new (std::nothrow) unsigned char[input + output]);
    if (!data)
        return false;
    std::memcpy(data.get(), header, sizeof(header));
    std::memcpy(data.get() + sizeof(header), q.cells.data, size * 4);
    const auto answer = data.get() + input;
    const auto run = backend == Backend::Scalar ? map_aot_run : map_run;
    const bool ok = run(data.get(), input, answer, output);
#ifdef VETRO_TEST_KERN
    if (!ok)
        std::abort();
#endif
    if (!ok)
        return false;
    uint32_t count;
    std::memcpy(&count, answer + offset, 4);
    if (count > maxPatches || count > out.pane_capacity || count > out.interior_capacity)
        return false;
    uint32_t faces = 0;
    for (size_t i = 0; i < count; ++i) {
        Patch p;
        std::memcpy(&p, answer + i * sizeof(p), sizeof(p));
        const bool face = p.face.w > 0 && p.face.h > 0;
        out.panes[i] = {p.rect, p.side, faces, face};
        if (face)
            out.interiors[faces++] = p.face;
    }
    std::memcpy(out.fit, answer + offset + 4, size);
    out.pane_count = count;
    out.interior_count = faces;
    out.fit_count = size;
#ifdef VETRO_TEST_KERN
    ++kernMaps;
    if (run == map_aot_run)
        ++aotMaps;
#endif
    return true;
}
} // namespace

extern "C" int __wrap_glass_panes_from_cells(const GlassMapRequest* q, GlassPaneBuffers* out) {
    if (q && out && mapCells(*q, *out))
        return 0;
    return __real_glass_panes_from_cells(q, out);
}

namespace {
struct Groups {
    uint32_t count, pad;
    struct {
        GlassRect rect;
        double side;
        uint32_t end, pad;
    } pane[16];
    uint32_t order[20];
};
static_assert(sizeof(Groups) == 856 && offsetof(Groups, order) == 776);

bool wanted(const GlassWantedRequest& r, GlassPaneBuffers& out) {
    const auto& list = r.known;
    size_t n = r.has_known ? list.pane_count : 0;
    if (!enabled() || n > 20 || !validBuffers(out) || !room(list.panes, n) ||
        (r.has_known && !room(list.interiors, list.interior_count)))
        return false;
    const GlassRect unknown = r.has_unknown ? r.unknown : GlassRect{};
    double input[112] = {25,
                         double(r.has_known),
                         double(r.has_unknown),
                         double(r.small),
                         r.whole.x,
                         r.whole.y,
                         r.whole.w,
                         r.whole.h,
                         unknown.x,
                         unknown.y,
                         unknown.w,
                         unknown.h};
    size_t total = 0;
    for (size_t i = 0; i < n; ++i) {
        const auto& p = list.panes[i];
        if (size_t(p.first_interior) + p.interior_count > list.interior_count)
            return false;
        total += p.interior_count;
        double values[] = {p.rect.x, p.rect.y, p.rect.w, p.rect.h, p.short_side};
        std::copy_n(values, 5, input + 12 + i * 5);
    }
    if (total > out.interior_capacity || total > UINT32_MAX)
        return false;
    Groups g{};
    if (!run(input, 12 + n * 5, &g, sizeof(g)) || g.count > 16 || g.count > out.pane_capacity)
        return false;
    uint32_t next = 0;
    uint32_t offset = 0;
    for (size_t i = 0; i < g.count; ++i) {
        const auto& pane = g.pane[i];
        const auto start = offset;
        if (pane.end > n || pane.end < next)
            return false;
        while (next < pane.end) {
            auto source = g.order[next++];
            if (source >= n)
                return false;
            const auto& p = list.panes[source];
            if (p.interior_count) {
                if (p.interior_count > total - offset)
                    return false;
                std::copy_n(list.interiors + p.first_interior, p.interior_count, out.interiors + offset);
                offset += p.interior_count;
            }
        }
        out.panes[i] = {pane.rect, pane.side, start, offset - start};
    }
    out.pane_count = g.count;
    out.interior_count = offset;
    out.fit_count = 0;
    return offset == total && next == n;
}
} // namespace
extern "C" int __wrap_glass_panes_wanted(const GlassWantedRequest* r, GlassPaneBuffers* out) {
    if (r && out && wanted(*r, *out))
        return 0;
    return __real_glass_panes_wanted(r, out);
}

static_assert(GLASS_FLOAT_OPTIONS == 49 && GLASS_INT_OPTIONS == 7);
static_assert(sizeof(GlassParams) == 192 && offsetof(GlassParams, frost) == 56 &&
              offsetof(GlassParams, layered) == 136 && offsetof(GlassParams, quartz) == 184);
extern "C" int __wrap_glass_model_params(const GlassValues* options, float scale, GlassParams* out) {
    if (options && out && enabled()) {
        double args[53] = {26, scale};
        std::copy_n(options->f, GLASS_FLOAT_OPTIONS, args + 2);
        std::memcpy(args + 51, &options->i[GLASS_I_TINT_COLOR], 8);
        std::memcpy(args + 52, &options->i[GLASS_I_MATERIAL], 8);
        GlassParams result{};
        if (run(args, 53, &result, sizeof(result))) {
            *out = result;
            return 0;
        }
    }
    return __real_glass_model_params(options, scale, out);
}

static void key(const GlassParams& p, double* out) {
    const auto& l = p.layered;
    const double fields[] = {p.lens.bezel_width,
                             p.shadow_radius,
                             p.shadow_offset,
                             p.shadow_opacity,
                             p.lens.refractive_index,
                             p.lens.profile_exponent,
                             p.lens.dispersion,
                             double(p.lens.paraxial),
                             p.frost,
                             p.saturation,
                             p.brightness,
                             p.contrast,
                             p.tint_color[0],
                             p.tint_color[1],
                             p.tint_color[2],
                             p.tint_over_dark,
                             p.tint_over_bright,
                             l.frost_wide,
                             l.frost_cloud,
                             l.frost_hold,
                             l.cloud_weight,
                             l.ghost_weight,
                             l.body_shade,
                             l.adaptive_saturation,
                             l.rim_light,
                             l.rim_shade,
                             l.rim_shade_ends,
                             l.edge_absorption,
                             l.third,
                             double(p.quartz)};
    static_assert(std::size(fields) == 30);
    std::copy_n(fields, 30, out);
}

extern "C" int __wrap_glass_params_changes(const GlassParams* before, const GlassParams* after, GlassChanges* out) {
    if (before && after && out && enabled()) {
        double args[61] = {27};
        key(*before, args + 1);
        key(*after, args + 31);
        GlassChanges result{};
        if (run(args, 61, &result, sizeof(result))) {
            *out = result;
            return 0;
        }
    }
    return __real_glass_params_changes(before, after, out);
}

extern "C" int __wrap_glass_theme_defaults(uint32_t dark, GlassThemeDefaults* out) {
    if (compute(out, {28, double(dark)}))
        return 0;
    return __real_glass_theme_defaults(dark, out);
}
extern "C" int __wrap_glass_rim_constants(GlassRimConstants* out) {
    if (compute(out, {29}))
        return 0;
    return __real_glass_rim_constants(out);
}
extern "C" int __wrap_glass_uses_model(const GlassValues* options) {
    int value;
    if (options && compute(&value, {30, double(options->i[GLASS_I_MODEL])}))
        return value;
    return __real_glass_uses_model(options);
}
