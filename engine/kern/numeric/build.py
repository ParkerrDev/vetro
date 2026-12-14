"""Lower decimal literals and typed math calls to a checked native stream."""
import argparse
import math
from pathlib import Path
import re
import struct
import subprocess
import tempfile

# Descriptor order is part of the ABI shared with host.c.
MATH = ("sin", "cos", "exp", "log", "tan", "atan", "asin", "floor", "ceil",
        "round", "trunc", "erf", "log2", "acos", "pow", "hypot", "fma32", "fma", "sin32", "cos32")
TOKEN = re.compile(r'//[^\n]*|#[^\n]*|"(?:[^"\\]|\\.)*"|\b[0-9]+\.[0-9]+(?:[eE][+-]?[0-9]+)?\b')


def literal(match):
    token = match[0]
    if not token[0].isdigit():
        return token
    value = float(token)
    if not math.isfinite(value):
        raise ValueError("nonfinite decimal constant")
    bits, = struct.unpack("<Q", struct.pack("<d", value))
    return f"from_bits64({bits}u)"


def lower(source):
    source = TOKEN.sub(literal, source)
    # Mask strings and comments without shifting procedure offsets.
    code = TOKEN.sub(lambda m: " " * len(m[0]), source)
    imports = []
    for fd, name in enumerate(MATH, 2):
        if not re.search(rf"\b{name}\s*\(", code):
            continue
        args = "xyz"[:3 if name in ("fma32", "fma") else 2 if name in ("pow", "hypot") else 1]
        kind = "32" if name.endswith("32") else "64"
        params = ",".join(f"{arg}:f{kind}" for arg in args)
        stores = "".join(f"store64(mathbox,{8*i},to_bits({arg}));" for i, arg in enumerate(args))
        size = 8 * len(args)
        imports.append(f"proc {name}({params}):f{kind} {{ {stores} "
                       f"let n=read({fd},mathbox,0,{size}); "
                       f"if n!={size} {{ return f{kind}(0)/f{kind}(0); }} "
                       f"return from_bits{kind}(load64(mathbox,0)); }}")
    if imports:
        start = re.search(r"\bproc\s+", code)
        if not start:
            raise ValueError("expected a task procedure")
        # Keep an existing line's indentation for the first source procedure.
        line = source.rfind("\n", 0, start.start()) + 1
        pos = start.start() if source[line:start.start()].strip() else line
        source = source[:pos] + "\nbuf mathbox[24];\n" + "\n".join(imports) + "\n" + source[pos:]
    return source


def build(compiler, source, out):
    with tempfile.TemporaryDirectory() as temp:
        task, module = Path(temp)/"task.kn", Path(temp)/"module.ksm"
        task.write_text(lower(source))
        for args in (["--json", "check", task, "--io", "--no-solver"],
                     ["--json", "build", task, "--io", "--stream", "--no-solver", "-o", module],
                     ["audit", module]):
            subprocess.run([compiler, *args], check=True)
        data = module.read_bytes()
        magic, cpu, storage, entry, size, stack = struct.unpack_from("<4sIIIQQ", data)
        if (magic != b"KSM1" or cpu != 62 or not 80 <= storage <= 536870912 or
                size != len(data) or not 32 <= entry < size-8 or stack > 131072):
            raise ValueError("unsupported numeric module")
        out.write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path)
    parser.add_argument("source", type=Path, nargs="+")
    parser.add_argument("-o", required=True, type=Path)
    options = parser.parse_args()
    build(options.compiler.resolve(), "\n".join(p.read_text() for p in options.source), options.o)
