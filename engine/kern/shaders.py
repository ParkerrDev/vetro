"""Emit the embedded shaders and their matching host guard from SlopLang."""
import argparse
from pathlib import Path
from fragment.build import Fragment, offsets

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "kern/fragment"
CLASSIC = ("liquidglass", "gaussianblur")
SHADERS = ROOT / "crates/glass-core/shaders"


def tuned(compiler, text):
    shader = Fragment(text, specialize=True)
    source = shader.compile()
    layout = offsets(compiler, shader.fields)
    checks = [f"block[{layout[key]}] == 0.0f /* {key} */" for key in shader.guards]
    if not checks:
        raise ValueError("unguarded specialization")
    return """#pragma once
// Built from quartz27.pig. Keep the full block layout in both programs.
namespace Slop {
inline bool matches(const float (&block)[GLASS_QUARTZ_FLOATS]) {
    return """ + " &&\n           ".join(checks) + """;
}
inline constexpr char tunedSource[] = R"VETRO(""" + source + """)VETRO";
}
"""


def generate(compiler):
    sources = {}
    for path in sorted(SRC.glob("*.pig")):
        if path.stem == "layout":
            continue
        try:
            sources[path.stem] = Fragment(path.read_text(), templates=True).compile()
        except ValueError as exc:
            raise ValueError(f"{path}: {exc}") from exc
    yield SRC / "tuned.hpp", tuned(compiler, (SRC / "quartz27.pig").read_text())
    header = """#pragma once

#include <unordered_map>
#include <string>

// Built from kern/fragment by make fragment-rebuild.
inline const std::unordered_map<std::string, const char*> SHADERS = {
"""
    for name in CLASSIC:
        header += '    {"' + name + '.frag", R"GLSL(\n' + sources.pop(name) + ')GLSL"},\n'
    yield ROOT / "src/Shaders.hpp", header + "};\n"
    yield SHADERS / "layered.glsl", sources.pop("layered")
    if len(sources) != 17:
        raise ValueError("expected 17 model shaders")
    for name, value in sources.items():
        yield SHADERS / (name + ".frag"), value


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("compiler")
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    for path, data in generate(args.compiler):
        if path.exists() and data == path.read_text():
            continue
        if not args.write:
            raise SystemExit(f"{path} is stale. Run make fragment-rebuild.")
        path.write_text(data)
