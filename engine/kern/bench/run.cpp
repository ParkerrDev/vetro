#include <algorithm>
#include <array>
#include <cstdlib>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <glass_ffi.h>
#include <random>

extern "C" {
int c_spring(GlassSpring*, double);
extern decltype(glass_spring_step) __real_glass_spring_step;
int c_frost(float, GlassFrostPlan*);
int c_sample(const GlassSampleQuery*, GlassRect*);
extern decltype(glass_frost_plan) __real_glass_frost_plan;
extern decltype(glass_sample_rect) __real_glass_sample_rect;
}
int cpp_spring(GlassSpring*, double);
int cpp_frost(float, GlassFrostPlan*);
int cpp_sample(const GlassSampleQuery*, GlassRect*);

struct Model {
    const char* name;
    decltype(&glass_spring_step) spring;
    decltype(&glass_frost_plan) plan;
    decltype(&glass_sample_rect) sample;
};

struct Result {
    GlassFrostPlan frost;
    GlassRect region;
};

int main(int argc, char** argv) {
    const char* backend = std::getenv("VETRO_GLASS_BACKEND");
    if (!backend || std::strcmp(backend, "kern"))
        return 2;
    using Clock = std::chrono::steady_clock;
    std::array<Model, 4> models{
        {{"Kern", glass_spring_step, glass_frost_plan, glass_sample_rect},
         {"C++", cpp_spring, cpp_frost, cpp_sample},
         {"C", c_spring, c_frost, c_sample},
         {"Rust", __real_glass_spring_step, __real_glass_frost_plan, __real_glass_sample_rect}}};
    std::mt19937 rng(argc == 2 ? std::strtoul(argv[1], nullptr, 10) : 1701);
    std::array<GlassSampleQuery, 2048> input;
    auto draw = [&](double n) { return n * std::generate_canonical<double, 32>(rng); };
    for (auto& q : input) {
        float frost = draw(64);
        q = {{draw(2400) - 100, draw(1400) - 100, draw(800), draw(500)},
             draw(200) - 100,
             draw(200) - 100,
             2560,
             1600,
             frost,
             int(std::ceil(2.5f * frost))};
    }
    std::array<Result, input.size()> oracle{}, results{};
    auto batch = [&](const Model& m, auto& dest) {
        for (size_t i = 0; i < input.size(); ++i) {
            if (m.plan(input[i].frost, &dest[i].frost) || m.sample(&input[i], &dest[i].region))
                std::abort();
        }
    };
    batch(models.back(), oracle);
    std::array<GlassSpring, 2048> states, reference{}, stepped{};
    for (size_t i = 0; i < states.size(); ++i)
        states[i] = {draw(1000), draw(500) - 250, draw(1000), 0.12 + draw(0.6), i % 3 ? draw(1.8) - 0.9 : 0};
    auto animate = [&](const Model& m, auto& dest) {
        for (size_t i = 0; i < states.size(); ++i) {
            dest[i] = states[i];
            if (m.spring(&dest[i], 1. / 120))
                std::abort();
        }
    };
    animate(models.back(), reference);
    std::puts("round,language,calls,pane_ns,spring_ns");
    for (int round = -1; round < 24; ++round) {
        std::rotate(models.begin(), models.begin() + 1, models.end());
        for (auto m : models) {
            const auto start = Clock::now();
            for (int i = 0; i < 64; ++i)
                batch(m, results);
            auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
            if (std::memcmp(&oracle, &results, sizeof(results))) {
                std::fprintf(stderr, "%s disagrees with the reference\n", m.name);
                return 1;
            }
            const auto motion = Clock::now();
            for (int i = 0; i < 64; ++i)
                animate(m, stepped);
            auto step = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - motion).count();
            if (std::memcmp(&reference, &stepped, sizeof(stepped))) {
                std::fprintf(stderr, "%s motion disagrees with the reference\n", m.name);
                return 1;
            }
            if (round >= 0)
                std::printf("%d,%s,%zu,%lld,%lld\n", round, m.name, input.size() * 64, (long long)ns,
                            (long long)step);
        }
    }
}
