"""Read a complete kern-bench CSV and report ns per input."""
import csv
from statistics import quantiles
import sys


def summarize(rows):
    expected = {(str(i), lang) for i in range(24) for lang in ("Kern", "C++", "C", "Rust")}
    if len(rows) != len(expected) or {(r["round"], r["language"]) for r in rows} != expected:
        raise ValueError("expected 24 complete rounds")
    print("implementation,workload,p25_ns,median_ns,p75_ns")
    for name in ("Kern", "C++", "C", "Rust"):
        for metric in ("pane_ns", "spring_ns"):
            samples = [int(r[metric]) / int(r["calls"]) for r in rows if r["language"] == name]
            quartiles = quantiles(samples, n=4, method="inclusive")
            print(name, metric[:-3], *(f"{v:.2f}" for v in quartiles), sep=",")


if __name__ == "__main__":
    summarize(list(csv.DictReader(sys.stdin)))
