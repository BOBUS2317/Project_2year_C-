"""Standalone median-speedup plot from BM_Image* Google Benchmark JSON.

Usage: python tools/plot_image_threads.py bench/results/ryzen-5825u-image-threads.json
Requires matplotlib (report tooling only, not a C++ dependency).
"""

import argparse
import json
from pathlib import Path
import re

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("--output", type=Path, default=Path("bench/results/image-threads"))
    args = parser.parse_args()
    data = json.loads(args.input.read_text())
    medians = {}
    deviations = {}
    for row in data["benchmarks"]:
        match = re.fullmatch(
            r"BM_Image(Brightness|Tint|Overlay)/side:(\d+)/workers:(\d+)/real_time",
            row.get("run_name", ""),
        )
        if not match or row.get("run_type") != "aggregate":
            continue
        key = (match[1], int(match[2]), int(match[3]))
        if row.get("aggregate_name") == "median":
            if row["time_unit"] != "ms" or row.get("error_occurred"):
                raise ValueError(f"Invalid benchmark: {row}")
            medians[key] = row["real_time"]
        elif row.get("aggregate_name") == "cv":
            deviations[key] = row["real_time"] * 100

    workers = (1, 2, 4, 8)
    operations = (("Brightness", "Яркость"), ("Tint", "Tint"), ("Overlay", "Наложение"))
    fig, axes = plt.subplots(1, 2, figsize=(10, 4.5), sharey=True, layout="constrained")
    for ax, side in zip(axes, (1024, 2048)):
        for operation, label in operations:
            baseline = medians[(operation, side, 1)]
            ax.plot(workers, [baseline / medians[(operation, side, n)] for n in workers],
                    marker="o", linewidth=2, label=label)
        ax.axhline(1, color="#7b8490", linewidth=1, linestyle="--")
        ax.set(title=f"{side} × {side} пикселей", xlabel="Потоки (включая вызывающий)",
               xticks=workers, ylim=(0, None))
        ax.grid(axis="y", alpha=0.25)
        ax.legend(frameon=False)
    axes[0].set_ylabel("Ускорение: медиана T₁ / медиана Tₙ")
    peak = max(medians[(op, side, 1)] / medians[(op, side, n)]
               for op, _ in operations for side in (1024, 2048) for n in workers)
    axes[0].set_ylim(0, peak * 1.12)
    fig.suptitle("Обработка изображений · Ryzen 7 5825U · GCC 16 Release\n"
                 "7 повторов, wall time; подготовка и сброс кадра вне измерения", fontsize=12)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(args.output.with_suffix(".svg"))
    fig.savefig(args.output.with_suffix(".png"), dpi=160)
    plt.close(fig)

    print("| Операция | Размер | 1 поток, мс | 2 потока, мс / × | 4 потока, мс / × | 8 потоков, мс / × | CV, диапазон % |")
    print("|---|---|---:|---:|---:|---:|---:|")
    for operation, label in operations:
        for side in (1024, 2048):
            times = [medians[(operation, side, n)] for n in workers]
            cv = [deviations[(operation, side, n)] for n in workers]
            cells = [f"{times[0]:.3f}"] + [f"{t:.3f} / {times[0] / t:.2f}×" for t in times[1:]]
            print(f"| {label} | {side}² | " + " | ".join(cells) + f" | {min(cv):.1f}–{max(cv):.1f} |")


if __name__ == "__main__":
    main()
