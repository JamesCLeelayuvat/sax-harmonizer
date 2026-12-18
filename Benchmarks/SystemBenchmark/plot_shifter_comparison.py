"""Compares the pitch shifters in a SystemBenchmark CSV (PitchShifter, ReferencePitchShifter, Signalsmith).

Usage: python plot_shifter_comparison.py [--csv results/benchmark_results.csv] [--pdf results/shifter_comparison.pdf] [--label "..."]
Reuses plot_results.py's colours and page style. Only the Release rows of the shifter_pitch and timbre tests are used.
"""
import argparse
import csv
import statistics
from collections import defaultdict

import plot_results as pr
from plot_results import INK_SECONDARY, ROW_STRIPE, SHIFTER_COLORS, SHIFTERS, number, page_title, plt
from matplotlib.backends.backend_pdf import PdfPages


def absolute(rows, key):
    values = (abs(number(r, key)) for r in rows)
    return [v for v in values if v == v]  # drops NaN (harmonics whose peak wasn't found)


def group(rows, key_fn):
    groups = defaultdict(lambda: defaultdict(list))
    for r in rows:
        groups[r["shifter"]][key_fn(r)].append(r)
    return groups


def line_page(pdf, groups, x_values, x_labels, y_fn, ylabel, title, subtitle, log=False, label_every=1, ticks=None,
              xlabel=""):
    """One line per shifter, legend plus a direct label at the right end of each line.
    label_every=n puts an x tick (and label) on every n-th point only; ticks= picks the point indices directly."""
    fig = plt.figure(figsize=pr.PAGE_SIZE)
    ax = fig.add_axes([0.08, 0.10, 0.76, 0.70])
    ends = []

    for shifter in SHIFTERS:
        ys = [y_fn(groups[shifter][x]) for x in x_values]
        color = SHIFTER_COLORS[shifter]
        ax.plot(range(len(x_values)), ys, color=color, linewidth=2, marker="o", markersize=5,
                markeredgecolor=pr.SURFACE, markeredgewidth=1, label=shifter)
        ends.append((shifter, ys[-1]))

    if log:
        ax.set_yscale("log")

    # Direct labels at the line ends, pushed apart vertically so ones that end at the same value don't overlap
    fig.canvas.draw()
    placed = sorted((ax.transData.transform((len(x_values) - 1, y))[1], shifter, y) for shifter, y in ends)
    min_gap = 13 * fig.dpi / 72
    label_y = []
    for pixel_y, _, _ in placed:
        label_y.append(max(pixel_y, label_y[-1] + min_gap) if label_y else pixel_y)
    for (pixel_y, shifter, y), target_y in zip(placed, label_y):
        ax.annotate(shifter, (len(x_values) - 1, y), xytext=(8, (target_y - pixel_y) * 72 / fig.dpi),
                    textcoords="offset points", va="center", fontsize=10, color=INK_SECONDARY)
    ticks = ticks if ticks is not None else range(0, len(x_values), label_every)
    ax.set_xticks(list(ticks))
    ax.set_xticklabels([x_labels[i] for i in ticks], fontsize=10)
    ax.set_xlabel(xlabel)
    ax.set_ylabel(ylabel)
    ax.legend(loc="upper left", bbox_to_anchor=(0, 1.08), ncol=len(SHIFTERS), fontsize=10)
    page_title(fig, title, subtitle)
    pdf.savefig(fig)
    plt.close(fig)


def summary_page(pdf, pitch_rows, timbre_rows):
    fig = plt.figure(figsize=pr.PAGE_SIZE)
    ax = fig.add_axes([0.06, 0.30, 0.88, 0.50])
    ax.set_axis_off()
    ax.grid(False)

    heads = ["Pitch error (cents)\nmedian", "\nmean", "\nworst", "Level error (dB)\nmean", "\nworst",
             "Timbre level (dB)\nmean", "Harmonics\nfound"]
    columns_x = [0.36 + 0.105 * i for i in range(len(heads))]
    row_height = 1.0 / (len(SHIFTERS) + 2)

    def text(x, y, value, **kwargs):
        ax.text(x, y, value, transform=ax.transAxes, ha=kwargs.pop("ha", "right"), va="center", **kwargs)

    for column, head in enumerate(heads):
        text(columns_x[column], 1 - row_height * 0.6, head, fontsize=8.5, color=INK_SECONDARY)
    ax.plot([0, 1], [1 - row_height * 1.2, 1 - row_height * 1.2], transform=ax.transAxes, color=INK_SECONDARY, linewidth=0.8)

    for line, shifter in enumerate(SHIFTERS):
        y = 1 - row_height * (1.7 + line)
        if line % 2 == 0:
            ax.add_patch(plt.Rectangle((0, y - row_height / 2), 1, row_height, transform=ax.transAxes,
                                       facecolor=ROW_STRIPE, edgecolor="none", zorder=0))
        ax.plot([0.01, 0.03], [y, y], transform=ax.transAxes, color=SHIFTER_COLORS[shifter], linewidth=4,
                solid_capstyle="round")
        text(0.045, y, shifter, ha="left", fontsize=11, fontweight="bold")

        pitch = [r for r in pitch_rows if r["shifter"] == shifter]
        timbre = [r for r in timbre_rows if r["shifter"] == shifter]
        cents = absolute(pitch, "pitch_error_cents")
        level = absolute(pitch, "level_error_db")
        timbre_level = absolute(timbre, "level_error_db")
        found = sum(r["peak_found"] == "1" for r in timbre)
        values = [f"{statistics.median(cents):.2f}", f"{statistics.mean(cents):.2f}", f"{max(cents):.1f}",
                  f"{statistics.mean(level):.2f}", f"{max(level):.2f}", f"{statistics.mean(timbre_level):.2f}",
                  f"{100 * found / len(timbre):.1f}%"]
        for column, value in enumerate(values):
            text(columns_x[column], y, value, fontsize=11)

    page_title(fig, "Pitch shifter comparison: summary",
               "Absolute errors over every tenor note (Ab2 to E5) and all 24 shifts (Release build). Pitch and level: whole-output pitch "
               "and RMS (test 1).\nTimbre: per-harmonic level against the input's harmonic, and the share of harmonic peaks found "
               "in the output (test 4).\nSignalsmith runs at the same fftSize / hopSize as PitchShifter.")
    pdf.savefig(fig)
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--csv", default="results/benchmark_results.csv")
    parser.add_argument("--pdf", default="results/shifter_comparison.pdf")
    parser.add_argument("--label", default="", help="text stamped on every page")
    parser.add_argument("--scale", type=float, default=1.0, help="text size multiplier (shrinks the page, e.g. 1.5 for a poster)")
    parser.add_argument("--no-subtitle", action="store_true", help="only a large title on each page (poster)")
    parser.add_argument("--exclude", action="append", default=[], choices=SHIFTERS, help="leave a shifter out (repeatable)")
    args = parser.parse_args()
    for shifter in args.exclude:
        SHIFTERS.remove(shifter)  # same list object as plot_results.SHIFTERS, so every page follows
    pr.PAGE_LABEL = args.label
    pr.SHOW_SUBTITLE = not args.no_subtitle
    pr.PAGE_SIZE = (11 / args.scale, 8.5 / args.scale)

    with open(args.csv, newline="") as file:
        rows = [r for r in csv.DictReader(file) if r["build"] == "Release"]
    pitch_rows = [r for r in rows if r["test"] == "shifter_pitch"]
    timbre_rows = [r for r in rows if r["test"] == "timbre"]

    notes = sorted({(int(r["midi"]), r["note"]) for r in pitch_rows})
    shifts = sorted({int(r["shift_semitones"]) for r in pitch_rows})
    magnitudes = sorted({abs(s) for s in shifts})

    by_note = group(pitch_rows, lambda r: int(r["midi"]))
    by_shift = group(pitch_rows, lambda r: int(r["shift_semitones"]))
    timbre_by_magnitude = group(timbre_rows, lambda r: abs(int(r["shift_semitones"])))

    with PdfPages(args.pdf) as pdf:
        summary_page(pdf, pitch_rows, timbre_rows)
        line_page(pdf, by_note, [m for m, _ in notes], [n for _, n in notes],
                  lambda g: statistics.median(absolute(g, "pitch_error_cents")), "Median |pitch error| (cents)",
                  "Pitch error by input note",
                  "Median over the 24 shifts of each note. Signalsmith's 2048-sample window is short for its algorithm, "
                  "so its error grows on low notes.", label_every=3, xlabel="Input note")
        line_page(pdf, by_note, [m for m, _ in notes], [n for _, n in notes],
                  lambda g: max(absolute(g, "pitch_error_cents")), "Worst |pitch error| (cents, log scale)",
                  "Worst-case pitch error by input note",
                  "Largest error over the 24 shifts of each note. Errors near 700 cents (a fifth) on Ab2 to C3 are most likely the "
                  "detector\nlocking onto the wrong harmonic of a smeared output, not the shifter producing a wrong note.", log=True,
                  label_every=3, xlabel="Input note")
        line_page(pdf, by_shift, shifts, [f"{s:+d}" for s in shifts],
                  lambda g: statistics.mean(absolute(g, "level_error_db")), "Mean |level error| (dB)",
                  "Output level error by shift",
                  "Mean over every note of the output RMS against the input RMS (test 1).",
                  ticks=[i for i, s in enumerate(shifts) if s % 2 == 0], xlabel="Shift (semitones)")
        line_page(pdf, timbre_by_magnitude, magnitudes, [f"±{m}" for m in magnitudes],
                  lambda g: statistics.mean(absolute(g, "level_error_db")), "Mean |harmonic level error| (dB)",
                  "Timbre: harmonic level error by shift size",
                  "Mean over every harmonic of the 5 timbre notes, up and down shifts combined (test 4). "
                  "A rising line means the\nspectral envelope is distorted more as the shift grows.",
                  xlabel="Shift size (semitones, up or down)")

    print(f"Wrote {args.pdf}")


if __name__ == "__main__":
    main()
