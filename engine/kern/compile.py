"""Build and audit both numeric streams using the pinned compiler."""
from pathlib import Path
import subprocess
import sys

from numeric.build import build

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
build(compiler, join("map wire quantile scan"), out/"map.ksm")
