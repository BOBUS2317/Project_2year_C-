"""Validate complete scalar/AVX2 benchmark pairs and print median CPU timings."""
import argparse
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("--minimum", type=float, default=3)
    args = parser.parse_args()
    data = json.loads(args.input.read_text())
    medians = {r["run_name"]: r for r in data["benchmarks"] if r.get("aggregate_name") == "median"}
    cv = {r["run_name"]: r["cpu_time"] * 100 for r in data["benchmarks"]
          if r.get("aggregate_name") == "cv"}
    print("| Эффект | N | Scalar, мкс | AVX2, мкс | Ускорение | CPU CV scalar / AVX2, % |")
    print("|---|---:|---:|---:|---:|---:|")
    ratios = []
    for effect in ("Smoke", "Sparks"):
        for count in (10000, 10003, 100000):
            keys = [f"BM_{effect}_{backend}/{count}" for backend in ("Scalar", "AVX2")]
            times = []
            for key in keys:
                repeats = [r for r in data["benchmarks"] if r.get("run_name") == key
                           and r.get("run_type") == "iteration"]
                if len(repeats) < 7 or any(r.get("error_occurred") or r.get("skipped") for r in repeats):
                    raise RuntimeError(f"Need at least seven successful repetitions: {key}")
                row = medians[key]
                if row["time_unit"] != "ns" or row["cpu_time"] <= 0:
                    raise RuntimeError(f"Unexpected time unit or duration: {key}")
                times.append(row["cpu_time"] / 1000)
            ratio = times[0] / times[1]
            ratios.append(ratio)
            print(f"| {effect} | {count} | {times[0]:.2f} | {times[1]:.2f} | {ratio:.3f}× | "
                  f"{cv[keys[0]]:.1f} / {cv[keys[1]]:.1f} |")
    print(f"Minimum ratio of medians: {min(ratios):.6f}x; required {args.minimum}x")
    if min(ratios) < args.minimum:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
