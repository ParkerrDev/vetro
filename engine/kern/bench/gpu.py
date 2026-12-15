"""Compare adjacent pairs of plugin loads in repeated ABBA order."""
import json
from pathlib import Path
from statistics import median
import sys


def load(path, index):
    stats = json.loads((path / f"{index}.json").read_text())
    monitor = stats["monitors"][0]
    n = monitor["frames"]
    if not (stats["timersAvailable"] and stats["timersEnabled"] and n >= 50
            and monitor["layerGlassDraws"] == n * 5):
        raise ValueError(f"incomplete five-pane sample {index}")
    stages = monitor["stageTimersAvgMicroseconds"]
    model = sum(stages["model_" + key] for key in ("field", "glass", "sample")) / 1000
    context = int((path / f"{index}.ns").read_text()) / 1e6 / n
    if not (model > 0 and context > 0):
        raise ValueError("missing GPU timers or DRM render counters")
    return model, context, n


def summarize(path):
    count = len(list(path.glob("*.ns")))
    if not count or count % 4:
        raise ValueError("expected complete ABBA blocks")
    rows = [load(path, i) for i in range(count)]
    print(f"{count // 2} pairs, {sum(row[2] for row in rows)} frames")
    for j, title in enumerate(("Vetro", "Compositor")):
        ref = [row[j] for i, row in enumerate(rows) if i % 4 in (0, 3)]
        new = [row[j] for i, row in enumerate(rows) if i % 4 in (1, 2)]
        savings = [100 * (1 - b / a) for a, b in zip(ref, new, strict=True)]
        print(f"{title} median GPU ms {median(ref):.3f} to {median(new):.3f}, "
              f"median paired saving {median(savings):.2f}%, "
              f"range {min(savings):.2f}% to {max(savings):.2f}%, "
              f"{sum(x > 0 for x in savings)} wins")


if __name__ == "__main__":
    summarize(Path(sys.argv[1]))
