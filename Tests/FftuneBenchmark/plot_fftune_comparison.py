"""Compares our PitchDetector (YIN) with FFTune's detectors on the same STK Saxofony tones.

Usage (from the project root):
    python Tests/FftuneBenchmark/plot_fftune_comparison.py [--results Tests/FftuneBenchmark/results]
        [--buffer 2048] [--pdf fftune_comparison.pdf] [--scale 1.25] [--no-subtitle]
Reads results/yin_ours.csv and results/fftune_<method>_<buffer>.csv. Reuses plot_results.py's page style.
"""
import argparse
import csv
import os
import statistics
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "SystemBenchmark"))
import plot_results as pr  # noqa: E402
from plot_results import INK, INK_SECONDARY, plt  # noqa: E402
from matplotlib.backends.backend_pdf import PdfPages  # noqa: E402
from matplotlib.ticker import FuncFormatter  # noqa: E402

OURS_COLOR = pr.SHIFTER_COLORS["PitchShifter"]  # same blue as the project's own code on every other page
FFTUNE_COLOR = "#a9a8a3"
GROSS_CENTS = 50.0

METHODS = [("yin", "FFTune YIN"), ("yin_patient", "FFTune YIN (patient)"), ("schmitt", "FFTune Schmitt"),
           ("spectral", "FFTune spectral"), ("fast_comb", "FFTune fast comb"), ("double_fft", "FFTune double FFT")]


def summarise(path):
    with open(path, newline="") as file:
        errors = [abs(float(r["pitch_error_cents"])) for r in csv.DictReader(file)
                  if r["test"] == "detector" and r["pitch_error_cents"] not in ("", "nan")]
    errors = [e for e in errors if e == e]
    return 100.0 * sum(e > GROSS_CENTS for e in errors) / len(errors), statistics.median(errors)


def bar_panel(ax, names, values, colors, xlabel, fmt, log=False):
    positions = range(len(names))
    ax.barh(positions, values, height=0.6, color=colors, edgecolor=pr.SURFACE, linewidth=2)
    ax.set_yticks(list(positions), names)
    ax.set_xlabel(xlabel)
    ax.grid(axis="y", visible=False)
    ax.tick_params(axis="y", length=0)
    if log:
        ax.set_xscale("log")
        ax.set_xlim(0.03, max(values) * 4)
        ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}"))
    else:
        ax.set_xlim(0, 115)
    for y, v in zip(positions, values):
        ax.text(v * (1.12 if log else 1) + (0 if log else 1.5), y, fmt(v), va="center", fontsize=9.5, color=INK)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--results", default=os.path.join("Tests", "FftuneBenchmark", "results"))
    parser.add_argument("--buffer", type=int, default=2048, help="FFTune buffer size to compare (2048 matches DspConfig::fftSize)")
    parser.add_argument("--pdf", default="fftune_comparison.pdf")
    parser.add_argument("--scale", type=float, default=1.0, help="text size multiplier (shrinks the page)")
    parser.add_argument("--no-subtitle", action="store_true", help="only a large title (poster)")
    args = parser.parse_args()
    pr.PAGE_SIZE = (11 / args.scale, 8.5 / args.scale)
    pr.SHOW_SUBTITLE = not args.no_subtitle

    rows = [("Ours (YIN)",) + summarise(os.path.join(args.results, "yin_ours.csv"))]
    for method, label in METHODS:
        rows.append((label,) + summarise(os.path.join(args.results, f"fftune_{method}_{args.buffer}.csv")))
    rows = [rows[0]] + sorted(rows[1:], key=lambda r: r[1])  # ours first, then FFTune best to worst

    names = [r[0] for r in rows]
    colors = [OURS_COLOR] + [FFTUNE_COLOR] * (len(rows) - 1)

    with PdfPages(args.pdf) as pdf:
        fig, (left, right) = plt.subplots(1, 2, figsize=pr.PAGE_SIZE, sharey=True)
        fig.subplots_adjust(left=0.2, right=0.96, top=0.8, bottom=0.12, wspace=0.2)
        bar_panel(left, names, [r[1] for r in rows], colors, f"Estimates more than {GROSS_CENTS:g} cents off (%)",
                  lambda v: f"{v:.1f}%")
        bar_panel(right, names, [r[2] for r in rows], colors, "Median |pitch error| (cents, log scale)",
                  lambda v: f"{v:.2f}" if v < 10 else f"{v:.0f}", log=True)
        left.invert_yaxis()  # once: the panels share the y-axis, so ours ends up on top of both
        left.set_title("Wrong-note rate", loc="left", fontsize=11, color=INK)
        right.set_title("Typical accuracy", loc="left", fontsize=11, color=INK)
        pr.page_title(fig, "Pitch Detection Accuracy",
                      f"Same STK Saxofony tones (33 tenor notes, 8 trials each), FFTune at {args.buffer}-sample buffers, hop 512. "
                      "FFTune reports pitch on its lag / FFT-bin grid (no sub-sample interpolation), so even its YIN sits ~30 cents off; "
                      "its spectral methods mostly lock onto a harmonic. Non-YIN methods use FFTune's first returned note.")
        pdf.savefig(fig)
        plt.close(fig)
    print(f"Wrote {args.pdf}")


if __name__ == "__main__":
    main()
