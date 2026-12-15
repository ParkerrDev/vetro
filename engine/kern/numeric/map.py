"""Lower the checked pane task with SlopLang's optimizing backend."""
import sys

from .build import TOKEN, literal


def compile_map(compiler, source, out):
    sys.path.insert(0, str(compiler.parent / "native" / "aot"))
    from lower import Lower

    class PaneMap(Lower):
        def argument(self, expected):
            kind, value = self.expr()
            if kind != expected:
                raise ValueError(f"expected {expected}, got {kind}")
            return value

        def call(self, name):
            if name in ("isnan", "round", "log"):
                value = self.argument("f64")
                self.take(")")
                kind = "boolean" if name == "isnan" else "f64"
                return self.temp(kind, f"__builtin_{name}({value})")
            if name == "from_bits64":
                value = self.argument("u64")
                self.take(")")
                return self.temp("f64", f"from_bits64({value})")
            if name not in ("load64", "store64"):
                return super().call(name)

            buf = self.name()
            self.take(",")
            offset = self.argument("i64")
            kind, size = self.arrays[buf]
            if kind != "byte" or size < 8:
                raise ValueError(f"expected a byte buffer of at least 8 bytes, got {buf}")
            self.check(f"(u64){offset} <= {size}-8")
            addr = f"b->g_{buf}+{offset}"
            if name == "load64":
                self.take(")")
                result = self.temp("u64")
                self.emit(f"__builtin_memcpy(&{result[1]},{addr},8);")
                return result
            self.take(",")
            _, word = self.temp("u64", self.argument("u64"))
            self.take(")")
            self.emit(f"__builtin_memcpy({addr},&{word},8);")
            return None, None

    # The stream checker already validated the same source via build().
    text = TOKEN.sub(lambda m: "" if m[0].startswith("#") else literal(m), source)
    out.write_text(PaneMap(text).program())
