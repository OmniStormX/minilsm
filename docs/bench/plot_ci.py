"""Validate paired trials and render the shared-key benchmark figures."""
import csv
import sys
from pathlib import Path

import matplotlib as mpl
mpl.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

root = Path(sys.argv[1])
threads = [1, 2, 4, 8, 16]
styles = {"MiniLSM": ("#00639C", "o", "-"), "Crossbeam": ("#B94E00", "s", "--")}
basic = [
    ("insert", "Insert"), ("contains_hit", "Lookup (hit)"), ("erase", "Remove"),
    ("insert_duplicate", "Duplicate insert"), ("contains_miss", "Lookup (miss)"),
    ("erase_missing", "Remove (miss)"),
]
mixed = [(f"read{reads}_keys{k}", f"{reads}% reads, {k:,} key{'s' if k > 1 else ''}")
         for k in (1, 64, 4096) for reads in (90, 50, 10)]
expected = {(op, n) for op, _ in basic + mixed for n in threads}
samples = {(engine, op, n): [] for engine in styles for op, n in expected}
fields = "operation threads operations seconds Mops_s inserts erases hits".split()
with (root / "skiplist.csv").open("w") as stream:
    writer = csv.DictWriter(stream, ["engine", "trial", *fields], lineterminator="\n")
    writer.writeheader()
    for trial in range(1, 9):
        for engine in styles:
            seen = set()
            with (root / f"{engine}-{trial}.csv").open() as source:
                for row in csv.DictReader(source):
                    op, n = row["operation"], int(row["threads"])
                    speed, seconds = float(row["Mops_s"]), float(row["seconds"])
                    if ((op, n) in seen or (op, n) not in expected
                            or int(row["operations"]) != n * 65536
                            or not 0 < speed < float("inf") or seconds <= 0
                            or not np.isclose(speed, n * 65536 / seconds / 1e6, atol=.0001)):
                        raise ValueError((engine, trial, row))
                    seen.add((op, n))
                    samples[engine, op, n].append(speed)
                    writer.writerow(dict(engine=engine, trial=trial, **row))
            if seen != expected:
                raise ValueError(f"incomplete {engine} trial {trial}")

stats = {(engine, op): np.quantile([samples[engine, op, n] for n in threads],
                                   [.25, .5, .75], axis=1)
         for engine in styles for op, _ in basic + mixed}
mpl.rcParams.update({"font.family": "DejaVu Serif", "font.size": 11,
                     "axes.spines.top": False, "axes.spines.right": False,
                     "axes.linewidth": .8, "svg.hashsalt": "minilsm"})


def figure(name, panels):
    rows = len(panels) // 3
    fig, axes = plt.subplots(rows, 3, figsize=(11, 3.05 * rows + .8))
    fig.subplots_adjust(left=.08, right=.977, bottom=.2/rows, top=1-.22/rows,
                        wspace=.30, hspace=.49)
    for i, (ax, (op, title)) in enumerate(zip(axes.flat, panels)):
        for engine, (color, marker, line) in styles.items():
            lo, med, hi = stats[engine, op]
            ax.errorbar(range(5), med, yerr=[med-lo, hi-med], color=color,
                        linestyle=line, marker=marker, lw=1.9, markersize=6,
                        markerfacecolor="white", markeredgewidth=1.4,
                        elinewidth=1.1, capsize=3.5, label=engine)
        ax.set_title(f"({chr(97+i)})  {title}", fontsize=12, pad=10)
        ax.set_xticks(range(5), threads)
        ax.set_xlim(-.22, 4.22)
        ax.set_ylim(0, ax.get_ylim()[1]*1.06)
        ax.set_axisbelow(True)
        ax.grid(axis="y", color="#d4d8dd", linewidth=.65, linestyle=":")
        ax.yaxis.set_major_locator(mpl.ticker.MaxNLocator(5))
    fig.supylabel("Throughput (M ops/s)", x=.004, fontsize=12)
    fig.supxlabel("Worker threads", y=.035/rows, fontsize=12)
    fig.legend(*axes.flat[0].get_legend_handles_labels(), loc="upper center",
               ncol=2, frameon=False, handlelength=3, fontsize=12)
    fig.savefig(root / f"{name}.svg", metadata={"Date": None})
    plt.close(fig)


figure("basic", basic)
figure("mixed", mixed)
with (root / "medians.md").open("w") as table:
    print("| 操作 | 实现 | 1 | 2 | 4 | 8 | 16 |", "|---|---|---:|---:|---:|---:|---:|", sep="\n", file=table)
    for op, _ in basic + mixed:
        for engine in styles:
            values = " | ".join(f"{v:.2f}" for v in stats[engine, op][1])
            print(f"| {op} | {engine} | {values} |", file=table)
