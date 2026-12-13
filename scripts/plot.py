#!/usr/bin/env python3
"""Plot verified C++23 lab2_benchmark measurements from one Release run."""

import argparse
import csv
import math
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


def read_rows(path):
    required = {"size", "unique_keys", "tree_height", "seed", "order", "keys", "field", "kind",
                "scenario", "algorithm", "split_mode", "split_left", "split_right", "metric", "unit",
                "median_ns", "queries", "repetitions", "matches_mean", "verified", "run_id", "build_mode"}
    with path.open(encoding="utf-8", newline="") as source:
        reader = csv.DictReader(source)
        if set(reader.fieldnames or []) != required:
            raise ValueError("Expected the C++23 benchmark CSV schema; old CSV must be plotted with the old script")
        rows = list(reader)
    if not rows:
        raise ValueError("CSV contains no measurements")
    for row in rows:
        if None in row or row["verified"] != "true" or row["unit"] != "ns":
            raise ValueError("Malformed or unverified measurement, or an unexpected time unit")
        for field in ("size", "queries", "repetitions"):
            row[field] = int(row[field])
        for field in ("unique_keys", "tree_height", "seed", "split_left", "split_right"):
            row[field] = int(row[field]) if row[field] else None
        row["matches_mean"] = float(row["matches_mean"]) if row["matches_mean"] else None
        row["median_ns"] = float(row["median_ns"])
        if row["size"] < 0 or not math.isfinite(row["median_ns"]) or row["median_ns"] < 0:
            raise ValueError("Invalid size or duration")
        if row["unique_keys"] is not None and not 0 <= row["unique_keys"] <= row["size"]:
            raise ValueError("Invalid unique key count")
        if row["seed"] is not None and not 0 <= row["seed"] <= 2**32 - 1:
            raise ValueError("Invalid seed")
        if row["tree_height"] is not None and (not row["unique_keys"] or not 0 <= row["tree_height"] < row["unique_keys"]):
            raise ValueError("Invalid BST height")
        if row["matches_mean"] is not None and (not math.isfinite(row["matches_mean"]) or not 0 <= row["matches_mean"] <= row["size"]):
            raise ValueError("Invalid mean result size")
        mode = row["split_mode"]
        if mode not in ("", "half", "golden_section", "custom"):
            raise ValueError("Unknown split mode")
        if mode == "custom":
            if any(row[key] is None or not 1 <= row[key] <= 1000 for key in ("split_left", "split_right")):
                raise ValueError("Invalid custom split ratio")
        elif row["split_left"] is not None or row["split_right"] is not None:
            raise ValueError("A non-custom mode must not pretend to use a rational ratio")
        expected = {"half": "Binary Half", "golden_section": "Binary Golden Section", "custom": "Binary Custom"}
        if mode and row["algorithm"] != expected[mode]:
            raise ValueError("Algorithm and split metadata disagree")
        if row["algorithm"].startswith("Binary") and not mode:
            raise ValueError("Missing binary split mode")
        if not row["run_id"]:
            raise ValueError("Missing run identifier")
        row["series"] = row["algorithm"]
        if mode == "custom":
            row["series"] += f" {row['split_left']}:{row['split_right']}"
    rows = [r for r in rows if r["field"] == "synthetic_price" and r["order"] != "catalog"]
    if not rows:
        raise ValueError("Use the mass benchmark CSV; GUI measures a different experiment")
    if any(r["size"] <= 0 or r["seed"] is None or r["unique_keys"] is None for r in rows):
        raise ValueError("Missing synthetic benchmark metadata")
    if len({r["run_id"] for r in rows}) != 1 or len({r["seed"] for r in rows}) != 1:
        raise ValueError("Do not mix independent runs or seeds in one figure")
    if any(r["build_mode"] != "release" for r in rows):
        raise ValueError("Performance figures require a Release run without sanitizers")
    signatures = {(r["run_id"], r["size"], r["order"], r["keys"], r["field"], r["kind"],
                   r["scenario"], r["series"], r["metric"]) for r in rows}
    if len(signatures) != len(rows):
        raise ValueError("CSV contains repeated experiments")
    return rows


def line_style(label):
    if label == "Linear": return {"color": "#555555", "marker": "o", "linestyle": "-"}
    if label == "Tree": return {"color": "#d97706", "marker": "s", "linestyle": "--"}
    if label in ("Sorted", "Binary Half"): return {"color": "#2563eb", "marker": "^", "linestyle": "-"}
    if label == "Binary Golden Section": return {"color": "#9333ea", "marker": "D", "linestyle": "-."}
    return {"color": "#0e7490", "marker": "v", "linestyle": ":"}


def series(ax, rows, algorithms, divisor, **filters):
    count = 0
    for algorithm in algorithms:
        selected = sorted((r for r in rows if r["series"] == algorithm
                           and all(r[key] == value for key, value in filters.items())),
                          key=lambda r: r["size"])
        if selected:
            ax.plot([r["size"] for r in selected], [r["median_ns"] / divisor for r in selected],
                    linewidth=1.7, label=algorithm, **line_style(algorithm))
            count += len(selected)
    if not count:
        raise ValueError(f"No measurements for {filters}")
    ax.set_xlabel("Количество записей n")
    ax.grid(True, alpha=0.25)
    ax.legend(fontsize=8)
    if ax.get_yscale() == "linear":
        ax.ticklabel_format(axis="y", style="sci", scilimits=(-3, 4))


def save(fig, output, name):
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    path = output / name
    fig.savefig(path, dpi=160)
    plt.close(fig)
    print(path)


def plot_all(rows, output):
    output.mkdir(parents=True, exist_ok=True)
    plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 10})
    key_modes = [("unique", "Уникальные ключи"), ("duplicates", "Повторяющиеся ключи")]
    orders = [("ascending", "Возрастающий"), ("descending", "Убывающий"), ("random", "Случайный")]
    binary_modes = ["Binary Half", "Binary Golden Section"] + sorted({r["series"] for r in rows if r["split_mode"] == "custom"})
    algorithms = ["Linear", "Tree"] + binary_modes
    positive_times = all(r["median_ns"] > 0 for r in rows)

    fig, axes = plt.subplots(2, 3, figsize=(14, 8), squeeze=False, sharey="row")
    fig.suptitle("Построение одного индекса цены · медиана повторений")
    for row, (keys, key_title) in enumerate(key_modes):
        for col, (order, order_title) in enumerate(orders):
            ax = axes[row][col]
            if positive_times: ax.set_yscale("log")
            series(ax, rows, ["Tree", "Sorted"], 1e6, metric="build", scenario="all_keys", keys=keys, order=order)
            ax.set_title(f"{key_title}\n{order_title}")
            ax.set_ylabel("мс")
    save(fig, output, "01_build.png")

    fig, axes = plt.subplots(2, 2, figsize=(12, 8), squeeze=False, sharey="row")
    fig.suptitle("Точный поиск по цене · случайный порядок · медиана серий")
    for row, (keys, key_title) in enumerate(key_modes):
        for col, (scenario, title) in enumerate([("hit", "Успех"), ("miss", "Промах")]):
            ax = axes[row][col]
            if positive_times: ax.set_yscale("log")
            series(ax, rows, algorithms, 1, metric="search", scenario=scenario, keys=keys, order="random")
            ax.set_title(f"{key_title}\n{title}")
            ax.set_ylabel("нс / запрос")
    save(fig, output, "02_exact.png")

    fig, axes = plt.subplots(2, 3, figsize=(14, 8), squeeze=False, sharey="row")
    fig.suptitle("Диапазонный поиск по цене · случайный порядок · медиана серий")
    for row, (keys, key_title) in enumerate(key_modes):
        for col, (scenario, title) in enumerate([("range_01", "≈1% ключей"), ("range_10", "≈10% ключей"), ("range_50", "≈50% ключей")]):
            ax = axes[row][col]
            if positive_times: ax.set_yscale("log")
            series(ax, rows, algorithms, 1, metric="search", scenario=scenario, keys=keys, order="random")
            ax.set_title(f"{key_title}\n{title}")
            ax.set_ylabel("нс / запрос")
    save(fig, output, "03_range.png")

    fig, axes = plt.subplots(2, 3, figsize=(14, 8), squeeze=False)
    fig.suptitle("Пополам, золотое сечение и пользовательская пропорция")
    for row, (keys, key_title) in enumerate(key_modes):
        for col, (scenario, title) in enumerate([("hit", "Точный успех"), ("miss", "Точный промах"), ("range_10", "Диапазон ≈10%")]):
            ax = axes[row][col]
            series(ax, rows, binary_modes, 1, metric="search", scenario=scenario, keys=keys, order="random")
            ax.set_title(f"{key_title}\n{title}")
            ax.set_ylabel("нс / запрос")
    save(fig, output, "04_binary_vs_golden.png")

    fig, axes = plt.subplots(2, 2, figsize=(12, 8), squeeze=False)
    fig.suptitle("Влияние порядка ключей цены на несбалансированное BST")
    for row, (keys, key_title) in enumerate(key_modes):
        for col, (metric, scenario, title, divisor, unit) in enumerate([
                ("build", "all_keys", "Построение", 1e6, "мс"),
                ("search", "hit", "Точный успех", 1, "нс / запрос")]):
            ax = axes[row][col]
            for order, order_title in orders:
                selected = sorted((r for r in rows if r["algorithm"] == "Tree" and r["metric"] == metric
                                   and r["scenario"] == scenario and r["keys"] == keys and r["order"] == order),
                                  key=lambda r: r["size"])
                if not selected:
                    raise ValueError(f"Missing BST data: {keys}, {order}, {metric}")
                ax.plot([r["size"] for r in selected], [r["median_ns"] / divisor for r in selected],
                        marker=["o", "s", "^"][orders.index((order, order_title))],
                        linestyle=["-", "--", "-."][orders.index((order, order_title))],
                        color=["#2563eb", "#d97706", "#9333ea"][orders.index((order, order_title))], label=order_title)
            ax.set_title(f"{key_title}\n{title}")
            ax.set_xlabel("Количество записей n")
            ax.set_ylabel(unit)
            ax.grid(True, alpha=0.25)
            ax.legend(fontsize=8)
    save(fig, output, "05_bst_order.png")

    fig, axes = plt.subplots(1, 2, figsize=(12, 4), squeeze=False)
    fig.suptitle("Фактическая высота BST · в рёбрах")
    for col, (keys, title) in enumerate(key_modes):
        ax = axes[0][col]
        for order, order_title in orders:
            selected = sorted((r for r in rows if r["algorithm"] == "Tree" and r["metric"] == "build"
                               and r["keys"] == keys and r["order"] == order), key=lambda r: r["size"])
            if not selected or any(r["tree_height"] is None for r in selected):
                raise ValueError("Missing actual BST height")
            ax.plot([r["size"] for r in selected], [r["tree_height"] for r in selected],
                    marker=["o", "s", "^"][orders.index((order, order_title))],
                    linestyle=["-", "--", "-."][orders.index((order, order_title))],
                    color=["#2563eb", "#d97706", "#9333ea"][orders.index((order, order_title))], label=order_title)
        ax.set_title(title)
        ax.set_xlabel("Количество записей n")
        ax.set_ylabel("Высота h, рёбер")
        ax.grid(True, alpha=0.25)
        ax.legend(fontsize=8)
    save(fig, output, "06_bst_height.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path, nargs="?", default=Path("results/v2/benchmark.csv"))
    parser.add_argument("--output", type=Path, default=Path("results/v2/plots"))
    args = parser.parse_args()
    try:
        plot_all(read_rows(args.csv), args.output)
    except (OSError, ValueError) as error:
        parser.exit(1, f"plot.py: {error}\n")


if __name__ == "__main__":
    main()
