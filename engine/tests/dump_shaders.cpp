// Writes every fragment shader the plugin carries to a file of its own, so that
// glslangValidator can compile them where there is no display. The model's
// shaders come out of the Rust library the plugin links, the classic ones out
// of the plugin's own sources.
#include "../src/Shaders.hpp"

#include <glass_ffi.h>
#include "../kern/fragment/tuned.hpp"

#include <algorithm>
#include <array>
#include <limits>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>

namespace {

// Asks for the length of the text, then for the text, the way the plugin does.
std::string textOf(int32_t (*ask)(uint32_t, uint8_t*, size_t, size_t*), uint32_t index) {
    size_t length = 0;
    if (ask(index, nullptr, 0, &length) != GLASS_OK)
        return {};
    std::string text(length, '\0');
    if (ask(index, reinterpret_cast<uint8_t*>(text.data()), text.size(), &length) != GLASS_OK)
        return {};
    return text;
}

bool write(const std::string& directory, const std::string& name, const std::string& text) {
    std::ofstream out(directory + "/" + name);
    out << text;
    if (!out) {
        std::fprintf(stderr, "cannot write %s\n", name.c_str());
        return false;
    }
    return true;
}

// Independent indices from the public Quartz block ABI, in float words.
// Every disabled stage must veto specialization on its own.
bool guardMatchesBlock() {
    constexpr std::array<size_t, 8> guarded{12, 73, 74, 75, 82, 92, 93, 94};
    GlassQuartz params{};
    if (!Slop::matches(params.block))
        return false;
    for (size_t i = 0; i < GLASS_QUARTZ_FLOATS; ++i) {
        const bool allowed = std::ranges::find(guarded, i) == guarded.end();
        for (float value : {0.5f, -0.5f, std::numeric_limits<float>::quiet_NaN()}) {
            params.block[i] = value;
            if (Slop::matches(params.block) != allowed)
                return false;
        }
        params.block[i] = 0.0f;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: dump_shaders DIRECTORY\n");
        return 2;
    }

    if (!guardMatchesBlock() || !write(argv[1], "tuned.frag", Slop::tunedSource))
        return 1;
    int written = 1;
    for (uint32_t i = 0; i < glass_shader_count(); ++i) {
        if (!write(argv[1], textOf(glass_shader_name, i), textOf(glass_shader_source, i)))
            return 1;
        ++written;
    }
    for (const auto& [name, source] : SHADERS) {
        // The classic shaders open their raw string on the line before #version.
        std::string text  = source;
        const auto  first = text.find_first_not_of("\r\n");
        if (!write(argv[1], name, first == std::string::npos ? text : text.substr(first)))
            return 1;
        ++written;
    }
    std::printf("%d shaders written\n", written);
    return 0;
}
