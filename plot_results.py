import statistics
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter

# Each value below is already the median of 5 runs printed by ./main.
# Four separate invocations of ./main were recorded; the plots use the median across them.

rates = ["1M/s", "2M/s", "4M/s", "Unlimited"]

rate_p50 = [[0.36, 0.34, 0.34, 0.39], [0.32, 0.32, 0.34, 0.35], [0.33, 0.40, 0.33, 16.01], [34.74, 34.36, 34.44, 38.58]]
rate_p90 = [[3.67, 1.81, 5.33, 7.13], [0.68, 1.15, 5.75, 15.56], [5.38, 39.91, 8.23, 39.79], [45.00, 39.73, 44.34, 48.93]]
rate_p99 = [[217.91, 143.59, 187.58, 105.04], [62.54, 222.77, 97.44, 129.58], [74.97, 176.47, 87.17, 78.14], [91.57, 62.83, 95.10, 95.15]]
cancel_p50 = [[0.23, 0.23, 0.23, 0.24], [0.23, 0.23, 0.23, 0.23], [0.23, 0.26, 0.23, 15.50], [34.64, 34.27, 34.35, 38.47]]
unlimited_throughput = [6380177.92, 6884340.23, 5745278.41, 5426086.24]

queue_sizes = [16, 256, 1024, 16384]
queue_p50 = [[2.32, 2.32, 2.33, 2.49], [36.21, 33.57, 36.07, 33.03], [131.76, 132.17, 131.39, 132.90], [2141.51, 2123.08, 2122.29, 2163.26]]
queue_p99 = [[6.94, 6.25, 7.13, 10.17], [77.22, 76.50, 95.60, 89.40], [284.94, 442.17, 289.78, 331.00], [3177.79, 3167.02, 3729.07, 8601.60]]
queue_throughput = [[6515744.05, 6313012.07, 6337308.71, 4824007.54], [6432657.36, 7024511.09, 6104588.88, 6840477.50],
                    [7336049.06, 6979696.37, 7216197.05, 6805831.96], [7481643.66, 7463283.35, 7201662.73, 7010036.28]]


def med(groups):
    return [statistics.median(g) for g in groups]


BLUE, ORANGE, AQUA, GREY = "#257de0", "#f47230", "#00b894", "#8a8a8a"
TEXT, TEXT_2, GRID = "#191919", "#666666", "#e6e6e6"

plt.rcParams.update({
    "font.size": 11, "axes.edgecolor": GRID, "axes.labelcolor": TEXT_2, "xtick.color": TEXT_2,
    "ytick.color": TEXT_2, "axes.spines.top": False, "axes.spines.right": False,
})


def style(ax, title, xlabel, ylabel):
    ax.set_title(title, loc="left", color=TEXT, fontsize=13, pad=12)
    ax.set_xlabel(xlabel)
    ax.set_ylabel(ylabel)
    ax.set_yscale("log")
    ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}"))
    ax.grid(axis="y", color=GRID, linewidth=1)
    ax.set_axisbelow(True)


def start_label(ax, x, y, text):
    ax.annotate(text, (x, y), xytext=(-12, 0), textcoords="offset points", ha="right", va="center",
                color=TEXT, fontsize=10)


# Figure 1: order latency vs send rate
p50, p90, p99 = med(rate_p50), med(rate_p90), med(rate_p99)
x = list(range(len(rates)))

fig, ax = plt.subplots(figsize=(8, 4.8), dpi=150)
for values, name, color in [(p99, "p99", AQUA), (p90, "p90", ORANGE), (p50, "p50", BLUE)]:
    ax.plot(x, values, color=color, linewidth=2, marker="o", markersize=8,
            markeredgecolor="white", markeredgewidth=2, label=name)
    start_label(ax, x[0], values[0], name)
ax.annotate(f"{p50[0] * 1000:.0f} ns", (x[0], p50[0]), xytext=(0, -16), textcoords="offset points",
            ha="center", color=TEXT, fontsize=10)
ax.set_xticks(x, rates)
ax.set_ylim(0.15, 300)
ax.set_xlim(-0.5, len(rates) - 0.7)
style(ax, "Order-to-ack latency vs send rate (256-slot queues)", "Send rate", "Latency (µs, log scale)")
fig.tight_layout()
fig.savefig("results/latency_vs_rate.png")

# Figure 2: flat-out latency vs queue size, with the Little's Law prediction
q50, q99 = med(queue_p50), med(queue_p99)
q_throughput = med(queue_throughput)
predicted = [slots * 1e6 / tput for slots, tput in zip(queue_sizes, q_throughput)]

fig, ax = plt.subplots(figsize=(8, 4.8), dpi=150)
ax.plot(queue_sizes, predicted, color=GREY, linewidth=2, linestyle="--", label="slots × time per message")
ax.plot(queue_sizes, q99, color=ORANGE, linewidth=2, marker="o", markersize=8,
        markeredgecolor="white", markeredgewidth=2, label="p99 (measured)")
ax.plot(queue_sizes, q50, color=BLUE, linewidth=2, marker="o", markersize=8,
        markeredgecolor="white", markeredgewidth=2, label="p50 (measured)")
ax.set_xscale("log", base=2)
ax.set_xticks(queue_sizes, [str(q) for q in queue_sizes])
ax.minorticks_off()
style(ax, "Flat-out latency vs queue size", "Queue size (slots, log scale)", "Latency (µs, log scale)")
ax.legend(frameon=False, loc="upper left")
fig.tight_layout()
fig.savefig("results/latency_vs_queue.png")

# Summary table
print("Send rate     p50 (us)   p90 (us)   p99 (us)   cancel p50 (us)")
for name, a, b, c, d in zip(rates, p50, p90, p99, med(cancel_p50)):
    print(f"{name:<12}{a:>9.2f}{b:>11.2f}{c:>11.2f}{d:>15.2f}")
print(f"\nPeak throughput: {statistics.median(unlimited_throughput) / 1e6:.2f} M msgs/sec")
print("\nQueue size   p50 (us)   p99 (us)   predicted p50 (us)   throughput (M msgs/sec)")
for q, a, b, p, t in zip(queue_sizes, q50, q99, predicted, q_throughput):
    print(f"{q:<11}{a:>10.2f}{b:>11.2f}{p:>17.2f}{t / 1e6:>21.2f}")