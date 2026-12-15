// Compare full checked pane streams, including sparse arena setup and teardown.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

extern "C" int map_run(const void*, size_t, void*, size_t);
extern "C" int map_aot_run(const void*, size_t, void*, size_t);

using Bytes = std::vector<unsigned char>;
struct Scene {
    const char* name;
    int width, height;
    enum { Solid, Grid, Noise, Empty } pattern;
};

static Bytes input(const Scene& scene, std::mt19937& rng) {
    const int w = scene.width, h = scene.height;
    const double header[] = {double(w), double(h), 0, 2, 12, 24, double(w * 8), double(h * 8)};
    Bytes data(sizeof(header) + 4 * w * h);
    std::memcpy(data.data(), header, sizeof(header));
    for (int i = 0; i < w * h; ++i) {
        const int x = i % w, y = i / w;
        const bool filled = scene.pattern == Scene::Solid ||
                            (scene.pattern == Scene::Grid && x % 80 < 45 && y % 60 < 30) ||
                            (scene.pattern == Scene::Noise && rng() % 2);
        if (filled) {
            data[sizeof(header) + i * 4] = scene.pattern == Scene::Noise ? rng() % 256 : 255;
            data[sizeof(header) + i * 4 + 1] = rng() % 20 ? 255 : 0;
        }
    }
    return data;
}

static double measure(decltype(map_run)* run, const Bytes& in, Bytes& out) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    for (int j = 0; j < 4; ++j)
        if (!run(in.data(), in.size(), out.data(), out.size()))
            std::abort();
    return std::chrono::duration<double, std::micro>(Clock::now() - start).count() / 4;
}

int main(int argc, char** argv) {
    std::mt19937 rng(argc > 1 ? std::strtoul(argv[1], nullptr, 10) : 2579);
    const Scene scenes[] = {{"bar", 320, 8, Scene::Solid},    {"popup", 64, 48, Scene::Solid},
                            {"dense", 320, 200, Scene::Solid}, {"grid", 320, 200, Scene::Grid},
                            {"noise", 320, 200, Scene::Noise}, {"empty", 320, 200, Scene::Empty}};
    std::puts("round,scene,stream_us,aot_us");
    for (const auto& scene : scenes) {
        const auto in = input(scene, rng);
        Bytes a(128 * 72 + 4 + scene.width * scene.height), b(a.size());
        for (int round = -2; round < 24; ++round) {
            double stream, aot;
            if (round % 2) {
                stream = measure(map_run, in, a);
                aot = measure(map_aot_run, in, b);
            } else {
                aot = measure(map_aot_run, in, b);
                stream = measure(map_run, in, a);
            }
            if (a != b) {
                std::fprintf(stderr, "pane output differs in %s round %d\n", scene.name, round);
                return 1;
            }
            if (round >= 0)
                std::printf("%d,%s,%.3f,%.3f\n", round, scene.name, stream, aot);
        }
    }
}
