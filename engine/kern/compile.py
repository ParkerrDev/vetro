"""Build and audit both numeric streams using the pinned compiler."""
from pathlib import Path
import subprocess
import sys

from numeric.build import build
from numeric.map import compile_map
from numeric.scalar import compile_header

compiler = Path(sys.argv[1]).resolve()
out = Path(sys.argv[2]).resolve()
root = Path(__file__).resolve().parent


def join(names):
    return "\n".join((root/(name+".kn")).read_text() for name in names.split())


subprocess.run([compiler, "--json", "check", root/"taps.kn", "--spec",
                root/"taps.spec.kn", "--order", "--no-solver"], check=True)
helper = join("taps").replace("fn main(", "fn taps(")
model = join("materials common wire passes quantile lens motion wobble shape light quartz model wanted main")
build(compiler, helper+model, out/"glass.ksm")
pane = join("map wire quantile scan")
build(compiler, pane, out/"map.ksm")
compile_map(compiler, pane, out/"map.inc")

# Direct calls and their independently checked stream envelopes share the
# same .kn procedures. Radius 96 covers |x| <= 0.5 with a 3088 byte table.

compile_header(compiler, sorted((root/"scalar").glob("*.kn")), out/"scalar.hpp", 96)
