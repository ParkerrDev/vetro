"""SlopLang fragment target. Compile a typed procedure module to GLSL ES 3."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

TYPES = {"i32": "int", "f32": "float", "bool": "bool", "image2d": "sampler2D"}
for width in (2, 3, 4):
    TYPES[f"f32x{width}"] = f"vec{width}"
    TYPES[f"i32x{width}"] = f"ivec{width}"
OPS = {"sample": "texture", "sampleLevel": "textureLod", "fetch": "texelFetch",
       "pixel": "gl_FragCoord", "widthOf": "fwidth"}
PREC = {op: i for i, group in enumerate(("||", "&&", "== !=", "< > <= >=", "+ -", "* / %"), 1)
        for op in group.split()}
LEX = re.compile(r"#[^\n]*|\d+(?:\.\d+)?(?:[eE][+-]?\d+)?|[a-zA-Z_]\w*|[!<>=+*/-]=|&&|\|\||\S", re.ASCII)
NAME = re.compile(r"[a-zA-Z][a-zA-Z0-9_]*")
NUMBER = re.compile(r"\d+(?:\.\d+)?(?:[eE][+-]?\d+)?")


def offsets(compiler, fields):
    """Use SlopLang's native layout pass, with offsets expressed in words."""
    widths = bytes(int(t[-1]) if "x" in t else 1 for t in fields.values())
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "layout"
        subprocess.run([Path(compiler).resolve(), "build", Path(__file__).with_name("layout.pig"),
                        "--io", "-o", exe], check=True)
        result = subprocess.check_output([exe], input=widths)
    return dict(zip(fields, map(int, result.split()), strict=True))


class Fragment:
    def __init__(self, source, specialize=False, templates=False):
        self.tokens = [(token, line) for line, row in enumerate(source.splitlines(), 1)
                       for token in LEX.findall(row) if not token.startswith("#")]
        self.pos = 0
        self.fields = {}
        self.guards = {}
        self.specialize = specialize
        self.templates = templates
        self.lines = []
        self.depth = 0
        self.main = False
        self.procedures = set()

    def peek(self):
        return self.tokens[self.pos][0] if self.pos < len(self.tokens) else ""

    def error(self, message):
        where = self.tokens[self.pos][1] if self.peek() else "EOF"
        raise ValueError(f"line {where}: {message}, got {self.peek()!r}")

    def accept(self, token):
        if self.peek() != token:
            return False
        self.pos += 1
        return True

    def take(self, token):
        if not self.accept(token):
            self.error("expected " + token)

    def name(self):
        if not NAME.fullmatch(self.peek()):
            self.error("expected name")
        value = self.peek()
        self.pos += 1
        return value

    def kind(self):
        self.take(":")
        if self.peek() not in TYPES:
            self.error("unknown type")
        return self.name()

    def binding(self):
        name = self.name()
        kind = self.kind()
        if name in self.fields or name in OPS or name in TYPES:
            self.error("reserved or shadowed name " + name)
        return name, kind

    def emit(self, line):
        self.lines.append("    " * self.depth + line)

    def slot(self):
        if not self.templates or not re.fullmatch("[A-Z][A-Z0-9_]*", self.peek()):
            self.error("unavailable template slot")
        return "@" + self.name() + "@"

    def atom(self):
        if self.peek() in ("!", "-", "+"):
            op = self.peek()
            self.pos += 1
            arg = self.atom()
            return op + ("(" + arg + ")" if arg.startswith(op) else arg)
        if self.accept("("):
            value = "(" + self.expr() + ")"
            self.take(")")
        elif NUMBER.fullmatch(self.peek()):
            value = self.peek()
            self.pos += 1
        elif self.accept("param"):
            value = self.slot()
        else:
            name = self.name()
            value = TYPES.get(name, OPS.get(name, name))
            if self.specialize and name in self.guards:
                value = "0.0"
        if self.accept("("):
            args = []
            if self.peek() != ")":
                args.append(self.expr())
                while self.accept(","):
                    args.append(self.expr())
            self.take(")")
            value += "(" + ", ".join(args) + ")"
        while True:
            if self.accept("."):
                value += "." + self.name()
            elif self.accept("["):
                value += "[" + self.expr() + "]"
                self.take("]")
            else:
                return value

    def expr(self, level=0):
        left = self.atom()
        while PREC.get(self.peek(), 0) > level:
            op = self.peek()
            self.pos += 1
            left += " " + op + " " + self.expr(PREC[op])
        if not level and self.accept("?"):
            yes = self.expr()
            self.take(":")
            left += " ? " + yes + " : " + self.expr()
        return left

    def variable(self):
        const = self.accept("let")
        if not const:
            self.take("var")
        name, kind = self.binding()
        value = ""
        if self.accept("="):
            value = " = " + self.expr()
        elif const:
            self.error("missing initializer")
        self.take(";")
        self.emit(("const " if const else "") + TYPES[kind] + " " + name + value + ";")

    def block(self, prefix):
        self.emit(prefix + "{")
        self.depth += 1
        if self.accept("{"):
            while not self.accept("}"):
                self.statement()
        else:
            self.statement()
        self.depth -= 1
        self.emit("}")

    def statement(self):
        if self.accept("if"):
            self.block("if (" + self.expr() + ") ")
            if self.accept("else"):
                self.block("else ")
            return
        if self.accept("for"):
            name = self.name()
            if name in self.fields or name in TYPES or name in OPS:
                self.error("reserved or shadowed loop index")
            self.take("from")
            start = self.expr()
            test = "<=" if self.accept("through") else "<"
            if test == "<":
                self.take("until")
            end = self.expr()
            step = "1"
            if self.accept("by"):
                if not re.fullmatch("[1-9][0-9]*", self.peek()):
                    self.error("expected positive stride")
                step = self.peek()
                self.pos += 1
            self.block(f"for (int {name} = {start}; {name} {test} {end}; {name} += {step}) ")
            return
        if self.peek() == "{":
            return self.block("")
        if self.peek() in ("let", "var"):
            return self.variable()
        if self.accept("return"):
            line = "return" if self.peek() == ";" else "return " + self.expr()
        elif self.peek() in ("break", "continue", "discard"):
            line = self.name()
        else:
            line = self.atom()
            if self.peek() in ("=", "+=", "-=", "*=", "/="):
                op = self.peek()
                self.pos += 1
                line += " " + op + " " + self.expr()
        self.take(";")
        self.emit(line + ";")

    def procedure(self):
        name = self.name()
        if name in self.procedures or name in TYPES or name in OPS or name in self.fields:
            self.error("duplicate or reserved procedure " + name)
        self.procedures.add(name)
        self.take("(")
        args = []
        while self.peek() != ")":
            mode = "out " if self.accept("out") else ""
            arg, kind = self.binding()
            args.append(mode + TYPES[kind] + " " + arg)
            if not self.accept(","):
                break
        self.take(")")
        result = TYPES[self.kind()] if self.peek() == ":" else "void"
        if name == "main":
            if self.main or args or result != "void":
                self.error("invalid entry")
            self.main = True
        self.emit("")
        if self.peek() != "{":
            self.error("expected procedure body")
        self.block(result + " " + name + "(" + ", ".join(args) + ") ")

    def uniform_block(self):
        if self.fields or self.procedures:
            self.error("expected one uniform block before procedures")
        self.emit("layout(std140) uniform " + self.name() + " {")
        self.take("{")
        while not self.accept("}"):
            name, kind = self.binding()
            if kind == "image2d":
                self.error("image in block")
            self.fields[name] = kind
            self.take(";")
            self.emit("    " + TYPES[kind] + " " + name + ";")
        if not self.fields:
            self.error("empty uniform block")
        self.emit("};")

    def compile(self):
        library = self.accept("library")
        if not library:
            self.take("fragment")
            self.emit("#version 300 es")
            self.emit("precision highp float;")
        self.take("{")
        while not self.accept("}"):
            if self.accept("proc"):
                self.procedure()
            elif self.accept("block"):
                self.uniform_block()
            elif self.accept("zero"):
                if self.procedures:
                    self.error("guards must precede procedures")
                name = self.name()
                if self.fields.get(name) != "f32" or name in self.guards:
                    self.error("expected unique f32 field")
                self.guards[name] = 0.0
                self.take(";")
            elif self.accept("use"):
                self.emit(self.slot())
                self.take(";")
            elif self.peek() == "let":
                self.variable()
            elif self.peek() in ("input", "output", "uniform"):
                storage = {"input": "in", "output": "layout(location = 0) out",
                           "uniform": "uniform"}[self.name()]
                name, kind = self.binding()
                if self.accept("["):
                    if not re.fullmatch("[1-9][0-9]*", self.peek()):
                        self.error("expected positive array size")
                    name += "[" + self.peek() + "]"
                    self.pos += 1
                    self.take("]")
                self.take(";")
                self.emit(f"{storage} {TYPES[kind]} {name};")
            else:
                self.error("expected fragment declaration")
        if self.peek() or self.main == library:
            self.error("expected one main per fragment and none in libraries")
        return "\n".join(self.lines) + "\n"


def validate(source):
    subprocess.run(["glslangValidator", "--stdin", "-S", "frag"], input=source, text=True, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("-o", type=Path, required=True)
    args = parser.parse_args()
    try:
        shader = Fragment(args.source.read_text()).compile()
        validate(shader)
        args.o.write_text(shader)
    except (ValueError, subprocess.CalledProcessError) as exc:
        parser.error(str(exc))
