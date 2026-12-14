"""Compile a checked, loop-free numeric task to an inline C++ header."""
import argparse
from decimal import Decimal, localcontext
from pathlib import Path
import re
import tempfile

if __package__:
    from .build import build
else:
    from build import build

# Plain decimal floats, no integer arithmetic, arrays or foreign statements.
LEX = re.compile(r"\s+|#[^\n]*|[a-zA-Z][a-zA-Z0-9_]*|[0-9]+\.[0-9]+(?:[Ee][+-]?[0-9]+)?|[0-9]+|==|!=|<=|>=|&&|\|\||.")
PRECEDENCE = {"||": 1, "&&": 2, "==": 3, "!=": 3, ">": 4, "<": 4, "<=": 4, ">=": 4,
              "+": 5, "-": 5, "*": 6, "/": 6}
MATH = {"exp", "sin", "cos", "floor", "ceil", "sqrt", "isfinite", "isnan", "trunc", "log", "round", "pow"}
TYPES = {"f32": "float", "f64": "double"}


class Scalar:
    def __init__(self, source):
        self.source = source
        self.tokens = [t for t in LEX.findall(source) if not t.isspace() and not t.startswith("#")]
        self.idx = 0
        self.outputs = set()
        self.args = []
        self.take("proc")
        self.name = self.identifier()
        self.take("(")
        while True:
            name = self.identifier()
            self.take(":")
            kind = self.take()
            if kind not in TYPES or len(self.args) >= 32:
                raise ValueError("expected at most 32 float parameters")
            self.args.append((name, kind))
            if self.peek() != ",":
                break
            self.take(",")
        self.take(")")
        self.body = self.block(0)
        if self.tokens[-4:-3] != ["return"]:
            raise ValueError("expected a final explicit return")
        if self.peek() or not self.outputs or self.outputs != set(range(len(self.outputs))):
            raise ValueError("expected one procedure with contiguous outputs")

    def peek(self):
        return self.tokens[self.idx] if self.idx < len(self.tokens) else ""

    def take(self, expected=None):
        value = self.peek()
        if not value or (expected and value != expected):
            raise ValueError(f"expected {expected}, found {value!r} at token {self.idx}")
        self.idx += 1
        return value

    def identifier(self):
        value = self.take()
        if not value[0].isalpha():
            raise ValueError("expected identifier")
        return value

    def expr(self, limit=0):
        t = self.take()
        if t in ("!", "-"):
            left = f"({t}{self.expr(7)})"
        elif t == "(":
            left = self.expr()
            self.take(")")
        elif t[0].isdigit() and "." in t:
            left = float(t).hex()
        elif t in MATH or t in TYPES:
            self.take("(")
            args = [self.expr()]
            if t == "pow":
                self.take(",")
                args.append(self.expr())
            self.take(")")
            name = TYPES.get(t, "std::" + t)
            left = f"{name}({', '.join(args)})"
        elif t[0].isalpha():
            left = "k_" + t
        else:
            raise ValueError(f"unsupported operand {t}")
        compared = False
        while PRECEDENCE.get(self.peek(), -1) > limit:
            op = self.take()
            if PRECEDENCE[op] in (3, 4):
                if compared:
                    raise ValueError("write separate comparisons")
                compared = True
            right = self.expr(PRECEDENCE[op])
            left = f"({left} {op} {right})"
        return left

    def block(self, depth):
        self.take("{")
        indent = "    " * (depth + 1)
        lines = ["{"]
        while self.peek() != "}":
            t = self.identifier()
            if t == "if":
                cond = self.expr()
                cond = cond if cond.startswith("(") else "(" + cond + ")"
                statement = "if " + cond + " " + self.block(depth + 1)
                if self.peek() == "else":
                    self.take()
                    statement += " else " + self.block(depth + 1)
            else:
                if t == "emitValue":
                    self.take("(")
                    i = int(self.take())
                    if not 0 <= i < 32:
                        raise ValueError("output index out of range")
                    self.outputs.add(i)
                    self.take(",")
                    statement = f"result[{i}] = {self.expr()};"
                    self.take(")")
                elif t == "return":
                    code = self.take()
                    if code not in ("0", "1"):
                        raise ValueError("expected success or fallback")
                    statement = "return " + code + ";"
                else:
                    decl = {"let": "const auto ", "var": "auto "}.get(t, "")
                    name = self.identifier() if decl else t
                    self.take("=")
                    statement = f"{decl}k_{name} = {self.expr()};"
                self.take(";")
            lines.append(indent + statement)
        self.take("}")
        return "\n".join(lines + ["    " * depth + "}"])

    def task(self):
        n, m = 8 * len(self.args), 8 * len(self.outputs)
        args = ",".join(f"{kind}(from_bits64(load64(inputs,{8*i})))"
                        for i, (_, kind) in enumerate(self.args))
        return f"""task {{
    buf inputs[{n}];
    buf outputs[{m}];
    proc emitValue(i,x:f64) {{ store64(outputs,8*i,to_bits(x)); return 0; }}
    {self.source}
    proc main() {{
        if read(0,inputs,0,{n})!={n} {{ return 1; }}
        if {self.name}({args})!=0 {{ return 1; }}
        write(1,outputs,0,{m});
        return 0;
    }}
}}"""

    def header(self):
        args = ", ".join(TYPES[t] + " k_" + x for x, t in self.args)
        return (f"inline int {self.name}({args}, double (&result)[{len(self.outputs)}]) "
                + self.body.replace("{", "{\n    for (auto& slot : result) slot = 0.0;", 1) + "\n")


# Arm optimized-routines 9784b5797163, math/scalar/ha/exp.c and
# math/scalar/exp_data.c, N=128, order five. See ARM-LICENSE.
# Generate the high and relative low parts independently to avoid a
# data dependency on a runtime gather of the exponent and mantissa.
def exp_kernel(radius):
    if radius not in (24, 48, 96, 192, 384, 768):
        raise ValueError("unsupported exponential table radius")
    terms = []
    with localcontext() as ctx:
        ctx.prec = 100
        for i in range(-radius, radius + 1):
            exact = Decimal(2) ** (Decimal(i) / 128)
            scale = float(exact)
            tail = float(exact / Decimal(scale) - 1)
            terms.append(f"    {{{scale.hex()}, {tail.hex()}}},")
    # |x| * 128/log(2) <= 185 * radius/192. Room for rounding.
    return """// Arm Limited, MIT. See numeric/ARM-LICENSE.
struct Term { double scale, tail; };
inline constexpr Term terms[] = {
""" + "\n".join(terms) + """
};
inline double fastExp(double x) {
    if (!(std::abs(x) <= LIMIT)) [[unlikely]] return std::exp(x);
    const double k = std::fma(0x1.71547652b82fep7, x, 0x1.8p52) - 0x1.8p52;
    const auto t = terms[RADIUS + int(k)];
    const double r = std::fma(k, -0x1.cf79abc9e3b3ap-47, std::fma(k, -0x1.62e42fefa0000p-8, x));
    const double r2 = r * r;
    const double a = std::fma(r, 0x1.555555555543cp-3, 0x1.ffffffffffdbdp-2);
    const double b = std::fma(r, 0x1.1111167a4d017p-7, 0x1.55555cf172b91p-5);
    const double c = std::fma(r2 * r2, b, std::fma(r2, a, t.tail + r));
    return std::fma(t.scale, c, t.scale);
}
""".replace("RADIUS", str(radius)).replace("LIMIT", (radius / 192).hex())


def compile_header(compiler, files, target, radius=0):
    chunks = ["// Rebuild from the checked Kern procedures.\n#pragma once\n#include <cmath>\nnamespace kern_scalar {\n"]
    if radius:
        chunks.append(exp_kernel(radius))
    with tempfile.TemporaryDirectory() as temp:
        for file in files:
            proc = Scalar(file.read_text())
            build(compiler, proc.task(), Path(temp)/"checked.ksm")
            code = proc.header()
            chunks.append(code.replace("std::exp(", "fastExp(") if radius else code)
    target.write_text("".join(chunks) + "}\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path)
    parser.add_argument("source", nargs="+", type=Path)
    parser.add_argument("-o", required=True, type=Path)
    parser.add_argument("--exp-radius", type=int, default=0)
    options = parser.parse_args()
    compile_header(options.compiler.resolve(), options.source, options.o, options.exp_radius)
