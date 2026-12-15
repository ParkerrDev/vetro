// The Rust ABI is the oracle, including output mutations and return status.
#include <array>
#include <cassert>
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <glass_ffi.h>
#include <random>

extern "C" {
#define ENTRY(name) extern decltype(glass_##name) __real_glass_##name;
#include "operations.inc"
#undef ENTRY
}

static int checked = 0;
static void same(const char* name, int i, const void* a, const void* b, size_t bytes) {
    ++checked;
    const auto* x = static_cast<const unsigned char*>(a);
    const auto* y = static_cast<const unsigned char*>(b);
    for (size_t at = 0; at < bytes; ++at) {
        if (x[at] != y[at]) {
            std::fprintf(stderr, "%s case %d byte %zu: %x vs Rust %x\n", name, i, at, x[at], y[at]);
            std::exit(1);
        }
    }
}

#define CHECK(name, type, ...)                                                                                       \
    do {                                                                                                             \
        type actual{}, expected{};                                                                                   \
        int got = glass_##name(__VA_ARGS__, &actual);                                                                \
        int want = __real_glass_##name(__VA_ARGS__, &expected);                                                      \
        assert(got == want && want == 0);                                                                            \
        same(#name, i, &actual, &expected, sizeof(type));                                                            \
    } while (0)

struct Buffers {
    GlassPane panes[128]{};
    GlassRect interiors[128]{};
    uint8_t fit[8192]{};
    GlassPaneBuffers output{panes, 128, interiors, 128, fit, 8192, 0, 0, 0};
};

static void comparePanes(int i, const Buffers& a, const Buffers& b) {
    assert(a.output.pane_count == b.output.pane_count);
    assert(a.output.interior_count == b.output.interior_count);
    assert(a.output.fit_count == b.output.fit_count);
    same("panes", i, a.panes, b.panes, sizeof(a.panes));
    same("interiors", i, a.interiors, b.interiors, sizeof(a.interiors));
    same("fit", i, a.fit, b.fit, sizeof(a.fit));
}

extern "C" int map_aot_run(const void*, size_t, void*, size_t);

static void mapHost() {
    const double header[] = {1, 1, 0, 2, 12, 24, 8, 8};
    unsigned char in[sizeof(header) + 4]{};
    unsigned char out[128 * 72 + 4 + 1]{};
    std::memcpy(in, header, sizeof(header));
    std::fenv_t saved;
    assert(std::fegetenv(&saved) == 0);
    assert(std::fesetround(FE_DOWNWARD) == 0);
    assert(!map_aot_run(in, sizeof(in) - 1, out, sizeof(out)));
    assert(!map_aot_run(in, sizeof(in), out, sizeof(out) - 1));
    assert(std::fegetround() == FE_DOWNWARD);
    assert(map_aot_run(in, sizeof(in), out, sizeof(out)));
    assert(out[sizeof(out) - 1] == 255);
    assert(std::fegetround() == FE_DOWNWARD);
    assert(std::fesetenv(&saved) == 0);
}

static void maps() {
    std::mt19937 rng(111);
    for (int i = 0; i < 300; ++i) {
        size_t width = 1 + rng() % 128, height = 1 + rng() % 64;
        uint8_t rgba[32768]{};
        for (size_t j = 0; j < width * height; ++j) {
            if (rng() % 100 < 45u + unsigned(i % 54))
                rgba[4 * j] = rng() % 256;
            if (rng() % 2)
                rgba[4 * j + 1] = 255;
        }
        GlassMapRequest query{{rgba, 4 * width * height}, width, height, 32, 2, 12, 24, 700, 400};
        Buffers a, b;
        const int rc = glass_panes_from_cells(&query, &a.output);
        assert(rc == __real_glass_panes_from_cells(&query, &b.output));
        comparePanes(i, a, b);
        GlassWantedRequest request{};
        request.has_known = i % 5 != 0;
        request.has_unknown = i % 3 != 0;
        request.unknown = {12, 20, 120, 60};
        request.whole = {0, 0, 500, 400};
        request.small = i % 2;
        size_t n = i % 21;
        for (size_t j = 0; j < n; ++j) {
            GlassRect rect{double(rng() % 450), double(rng() % 380), double(10 + i % 130), double(8 + i % 50)};
            if (i == 19)
                rect = {double(j * 20), 0, 10, 10};
            a.panes[j] = {rect, double(j + 1), uint32_t(j), 1};
            a.interiors[j] = rect;
        }
        request.known = {a.panes, n, a.interiors, n};
        Buffers x, y;
        assert(glass_panes_wanted(&request, &x.output) == __real_glass_panes_wanted(&request, &y.output));
        comparePanes(i, x, y);
    }
}

extern size_t kernCalls, kernMaps, aotMaps, scalarCalls;
bool usingScalar();
static void settings() {
    std::mt19937 rng(9846);
    GlassRimConstants a{}, b{};
    assert(glass_rim_constants(&a) == 0 && __real_glass_rim_constants(&b) == 0);
    same("rim", 0, &a, &b, sizeof(a));
    for (int i = 0; i < 10000; ++i) {
        GlassValues v{};
        for (float& x : v.f)
            x = i < 10 || rng() % 4 == 0 ? -1.0f : float(rng() % 20000) / 1000;
        if (i % 11 == 0)
            v.f[i % GLASS_FLOAT_OPTIONS] = NAN;
        v.i[GLASS_I_TINT_COLOR] = i % 9 ? int64_t(rng()) : -1;
        v.i[GLASS_I_MODEL] = i % 4 - 1;
        v.i[GLASS_I_MATERIAL] = i % 11 - 1;
        assert(glass_uses_model(&v) == __real_glass_uses_model(&v));
        float scale = i % 20 ? float(i % 17) / 5 : -1;
        GlassParams model{}, expected{};
        assert(glass_model_params(&v, scale, &model) == 0 && __real_glass_model_params(&v, scale, &expected) == 0);
        // The C ABI has padding after paraxial and quartz.
        same("lens settings", i, &model, &expected, 52);
        same("appearance", i, &model.frost, &expected.frost, 132);
        auto p = model;
        switch (i % 9) {
        case 0:
            p.lens.bezel_width += 1;
            break;
        case 1:
            p.lens.paraxial = 2;
            break;
        case 2:
            p.lens.refractive_index += 1;
            break;
        case 3:
            p.layered.rim_light += 1;
            break;
        case 4:
            p.quartz = i % 10;
            break;
        case 5:
            p.noise_strength += 1;
            break;
        case 6:
            p.shadow_opacity = 0;
            break;
        case 7:
            p.shadow_opacity += 1;
            break;
        }
        CHECK(params_changes, GlassChanges, &model, &p);
        if (i < 4)
            CHECK(theme_defaults, GlassThemeDefaults, i);
    }
}

static void fallback() {
    const size_t calls = kernCalls;
    const int i = 0;
    GlassSample samples[5]{};
    CHECK(union, GlassSample, samples, 5, 1.0);
    GlassWantedRequest request{};
    Buffers src, a, b;
    request.has_known = 1;
    request.whole = {0, 0, 600, 400};
    for (unsigned j = 0; j < 21; ++j)
        src.panes[j] = {{20.0 * j, 0, 10, 12}, 10, 0, 0};
    request.known = {src.panes, 21, nullptr, 0};
    assert(glass_panes_wanted(&request, &a.output) == __real_glass_panes_wanted(&request, &b.output));
    comparePanes(i, a, b);
    uint8_t cell[] = {255, 255, 0, 0};
    GlassMapRequest query{{cell, 4}, 1, 1, 0, 1, 2, 1, 8, 8};
    a.output.fit_capacity = b.output.fit_capacity = 0;
    assert(glass_panes_from_cells(&query, &a.output) == GLASS_ERR_CAPACITY);
    assert(__real_glass_panes_from_cells(&query, &b.output) == GLASS_ERR_CAPACITY);
    comparePanes(i, a, b);
    assert(calls == kernCalls);
}

static void directEdges() {
    std::mt19937_64 rng(324094);
    auto draw = [&](double n) { return n * std::generate_canonical<double, 53>(rng); };
    const double limits[] = {0., -1., 0.001, 0.999999e-6, 1e-6, 1.000001e-6, -1e-6, 1., 2., INFINITY, NAN};
    for (int i = 0; i < 50000; ++i) {
        float frost = float(draw(400));
        double x = draw(12000) - 6000;
        GlassSampleQuery query{{x, -x, draw(6000), draw(6000)}, draw(200), -draw(200),
                               draw(6000), draw(6000), frost, int(draw(1000))};
        if (i % 19 == 0) query.reach = INT32_MAX;
        if (i % 17 == 0) query.source_w = 1e14;
        CHECK(sample_rect, GlassRect, &query);
        CHECK(frost_plan, GlassFrostPlan, frost);
        const double bounce = i % 7 ? draw(2) - 1 : limits[i % std::size(limits)];
        const double duration = i % 13 ? 0.001 + draw(2) : limits[i % std::size(limits)];
        GlassSpring a{x, draw(800) - 400, draw(4000), duration, bounce}, b = a;
        const double dt = i % 23 ? draw(0.12) : limits[i % std::size(limits)];
        assert(glass_spring_step(&a, dt) == __real_glass_spring_step(&b, dt));
        same("direct spring", i, &a, &b, sizeof(a));
    }
}

int main() {
    directEdges();
    fallback();
    settings();
    mapHost();
    maps();
    std::mt19937_64 random(0x564554524f);
    auto value = [&](double n) { return std::generate_canonical<double, 53>(random) * n; };
    const float edges[] = {0, 0.25f, 0.3f, 2.9999998f, 3, 6.9999995f, 7, 13.999999f, 14, 256, -1, 1e30f};
    for (int i = 0; i < 10000; ++i) {
        float f = i < int(std::size(edges)) ? edges[i] : float(value(120));
        GlassParams p{};
        p.lens = {value(140), 85, 1.0001 + value(1), 1 + value(4), value(2), value(0.1), uint32_t(i % 2)};
        p.shadow_radius = value(140);
        p.shadow_offset = value(30) - 15;
        p.shadow_opacity = i % 4 ? value(1) : 0;
        p.frost = f;
        p.layered.frost_wide = value(70);
        p.glass_opacity = value(1);
        p.rim_width = value(10);
        p.light_angle = value(360);
        double w = value(4000), h = value(2300);
        GlassRect r{value(500) - 250, value(500) - 250, w, h};
        GlassSampleQuery q{r, value(1200) - 600, value(800) - 400, 2560, 1600, f, i % 90};
        float alpha = value(2) - 0.5;
        double band = value(20) - 1, corner = value(40), speed = value(900) - 450, limit = value(80) - 1;
        CHECK(frost_plan, GlassFrostPlan, f);
        CHECK(layout, GlassLayout, &p, w, h);
        CHECK(sample_rect, GlassRect, &q);
        CHECK(frame_strips, GlassFrame, &r, band, corner);
        CHECK(reaches, GlassReaches, &p, i % 120);
        CHECK(opacities, GlassOpacities, &p, alpha);
        CHECK(draw_constants, GlassDrawConstants, &p, 1.25);
        CHECK(selector_stretch, GlassStretch, speed, i % 2);
        CHECK(rubber_band, double, speed, limit);
        GlassSpring a{speed, limit, w, 0.001 + value(1), i % 3 ? value(2) - 1 : 0};
        GlassSpring b = a;
        double dt = i % 5 ? value(0.04) : 0;
        assert(glass_spring_step(&a, dt) == __real_glass_spring_step(&b, dt));
        same("spring", i, &a, &b, sizeof(a));
        GlassDeclaredRect shape{w, h, {20, 3, 0, 50}};
        CHECK(declared_sample, GlassSample, &shape, 0.5 * w + speed, 0.5 * h - limit);
        GlassSample samples[] = {{speed, {1, 0}}, {limit, {0, 1}}, {-band, {-1, 0}}, {alpha, {0, -1}}};
        CHECK(union, GlassSample, samples, 1 + i % 4, corner);
        if (i < 6)
            CHECK(quartz, GlassQuartz, i + 1);
        GlassTuning tuning{}, original{};
        assert(glass_tuning_default(&tuning) == 0 && __real_glass_tuning_default(&original) == 0);
        same("default", i, &tuning, &original, sizeof(tuning));
        for (float& v : tuning.values)
            v = value(3) - 0.5;
        tuning.values[14] = value(180) - 90;
        original = tuning;
        float change = i % 9 ? alpha : NAN;
        assert(glass_tuning_set(&tuning, i % 32, change) == __real_glass_tuning_set(&original, i % 32, change));
        same("set", i, &tuning, &original, sizeof(tuning));
        CHECK(quartz_tuned, GlassQuartz, &tuning);
        if (i < 48) {
            std::array<uint8_t, 8192> actual{}, expected{};
            double sa = 0, sb = 0;
            assert(glass_lens_table(&p.lens, actual.data(), 8192, &sa) == 0);
            assert(__real_glass_lens_table(&p.lens, expected.data(), 8192, &sb) == 0);
            same("lens", i, actual.data(), expected.data(), 8192);
            assert(sa == sb);
            CHECK(tone_peak, GlassTonePeak, alpha, float(limit), float(band));
        }
        if (i >= 160)
            continue;
        GlassWobble state{}, reference{};
        GlassWobbleSpec spec{value(1), value(2) - 1, value(10), value(1)};
        GlassRect moved{speed, limit, h, w};
        const double u = value(1.3), v = value(1.1);
#define STATE(name, ...)                                                                                             \
    do {                                                                                                             \
        int rc = glass_wobble_##name(&state, __VA_ARGS__);                                                           \
        assert(rc == __real_glass_wobble_##name(&reference, __VA_ARGS__));                                           \
        same(#name, i, &state, &reference, offsetof(GlassWobble, held) + 4);                                         \
    } while (0)
        STATE(hold, u, v);
        STATE(squeeze, w, h, u);
        STATE(moved, &spec, &r, &moved);
        STATE(step, &spec, dt);
        STATE(step, &spec, 0.3);
        GlassMouth mouth{value(7000) - 3000, value(6000) - 3000, limit};
        std::array<float, 8450> xy{}, ref{};
        unsigned cols = i == 0 ? 64 : 1 + i % 29, rows = i == 0 ? 64 : 1 + i % 21;
        GlassMesh m{xy.data(), xy.size(), cols, rows}, n{ref.data(), ref.size(), cols, rows};
        assert(glass_genie_mesh(&r, &mouth, u, &m) == __real_glass_genie_mesh(&r, &mouth, u, &n));
        same("genie", i, xy.data(), ref.data(), sizeof(xy));
        assert(glass_wobble_mesh(&state, &r, &m) == __real_glass_wobble_mesh(&reference, &r, &n));
        same("mesh", i, xy.data(), ref.data(), sizeof(xy));
        m.capacity = 1;
        assert(glass_genie_mesh(&r, &mouth, u, &m) == GLASS_ERR_CAPACITY);
        m.cols = 65;
        assert(glass_wobble_mesh(&state, &r, &m) == GLASS_ERR_ARG);
    }
    assert(glass_frost_plan(0, nullptr) == GLASS_ERR_NULL);
    assert(glass_layout(nullptr, 0, 0, nullptr) == GLASS_ERR_NULL);
    assert(glass_union(nullptr, 0, 0, nullptr) == __real_glass_union(nullptr, 0, 0, nullptr));
    if (std::strcmp(std::getenv("VETRO_GLASS_BACKEND"), "rust") == 0)
        assert(!kernCalls && !kernMaps);
    else
        assert(kernCalls > 170000 && kernMaps == 300);
    assert(aotMaps == (usingScalar() ? 300u : 0u));
    if (usingScalar()) {
        assert(scalarCalls >= 150000);
        assert(std::strcmp(std::getenv("VETRO_GLASS_BACKEND"), "kern") == 0);
    } else {
        assert(scalarCalls == 0);
    }
    std::printf("%zu direct calls in ", scalarCalls);
    std::printf("%zu native calls, %zu native maps. ", kernCalls, kernMaps);
    std::printf("%d matching outputs (%s)\n", checked, std::getenv("VETRO_GLASS_BACKEND"));
}
