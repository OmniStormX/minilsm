"""Render paired throughput measurements as vector figures and a Markdown table."""
import csv
from pathlib import Path
import matplotlib as mpl
mpl.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

root = Path(__file__).resolve().parent
threads = [1, 2, 4, 8, 16]
ops = {"insert": "Insert", "find": "Lookup (hit)", "erase": "Remove",
       "pin": "Pin / unpin", "retire": "Allocate + retire"}
styles = {"MiniLSM": ("#00639C", "o", "-"), "Crossbeam": ("#B94E00", "s", "--")}
samples = {}
with (root / "results.csv").open() as f:
    for row in csv.DictReader(f):
        key = row["engine"], row["operation"], int(row["threads"]), int(row["trial"])
        assert key not in samples
        count = {"pin": 16, "retire": 4}.get(key[1], 1) * 2**18
        assert int(row["operations"]) == count
        value = float(row["Mops_s"])
        assert np.isclose(value, count / float(row["seconds"]) / 1e6, atol=0.0001)
        samples[key] = value
assert len(samples) == 400

def stats(engine, op):
    values = [[samples[engine, op, n, i] for i in range(1, 9)] for n in threads]
    return np.quantile(values, [.25, .5, .75], axis=1)

mpl.rcParams.update({"font.family": "DejaVu Serif", "font.size": 11,
                     "axes.spines.top": False, "axes.spines.right": False,
                     "axes.linewidth": .8, "svg.hashsalt": "minilsm"})
def figure(name, panels):
    fig, axes = plt.subplots(1, len(panels), figsize=(11, 3.85))
    fig.subplots_adjust(left=.083, right=.977, bottom=.21, top=.79, wspace=.27)
    for i, (ax, op) in enumerate(zip(axes, panels)):
        for engine, (color, marker, line) in styles.items():
            lo, med, hi = stats(engine, op)
            ax.errorbar(range(5), med, yerr=[med-lo, hi-med], color=color,
                        linestyle=line, marker=marker, lw=1.9, markersize=6,
                        markerfacecolor="white", markeredgewidth=1.4,
                        elinewidth=1.1, capsize=3.5, label=engine)
        ax.set_title(f"({chr(97+i)})  {ops[op]}", fontsize=13, pad=10)
        ax.set_xticks(range(5), threads)
        ax.set_xlim(-.22, 4.22)
        ax.set_ylim(0, ax.get_ylim()[1]*1.06)
        ax.set_axisbelow(True)
        ax.grid(axis="y", color="#d4d8dd", linewidth=.65, linestyle=":")
        ax.yaxis.set_major_locator(mpl.ticker.MaxNLocator(5))
    fig.supylabel("Throughput (M ops/s)", x=.004, fontsize=12)
    fig.supxlabel("Worker threads", y=.045, fontsize=12)
    fig.legend(*axes[0].get_legend_handles_labels(), loc="upper center",
               ncol=2, frameon=False, handlelength=3, fontsize=12)
    fig.savefig(root / f"{name}.svg", metadata={"Date": None})
    plt.close(fig)

figure("skiplist", ["insert", "find", "erase"])
figure("gc", ["pin", "retire"])
table = ["| 操作 | 实现 | 1 | 2 | 4 | 8 | 16 |", "|---|---|---:|---:|---:|---:|---:|"]
for op, title in ops.items():
    for engine in styles:
        vals = stats(engine, op)[1]
        table.append(f"| {title} | {engine} | " + " | ".join(f"{v:.2f}" for v in vals) + " |")
report = root / "REPORT.md"
before, after = report.read_text().split("<!-- results -->")
after = after.split("<!-- end -->")[1]
report.write_text(before + "<!-- results -->\n" + "\n".join(table) + "\n<!-- end -->" + after)
