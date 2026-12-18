"""Compares our PitchDetector (YIN) with aubio's time- and frequency-domain detectors on the same STK Saxofony tones.

Usage (from the project root, any Python with matplotlib; aubio itself is not needed here):
    python Benchmarks/AubioBenchmark/plot_aubio_comparison.py [--results Benchmarks/AubioBenchmark/results/tuned]
        [--buffer 2048] [--pdf aubio_comparison.pdf] [--scale 1.6] [--no-subtitle] [--label-scale 1.5]
        [--exclude yinfast ...] [--ours-label YIN] [--accuracy]
--accuracy draws one panel instead: the share of all estimates within 50 cents (no-pitch estimates count as misses).
Reads results/yin_ours.csv and results/aubio_<method>_<buffer>.csv (written by aubio_benchmark.py).
Reuses plot_fftune_comparison.py's panels and plot_results.py's page style.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "SystemBenchmark"))
sys.path.insert(0, os.path.join(HERE, "..", "FftuneBenchmark"))
import plot_results as pr  # noqa: E402
from plot_results import INK, plt  # noqa: E402
from plot_fftune_comparison import GROSS_CENTS, OURS_COLOR, accuracy, bar_panel, summarise  # noqa: E402
from matplotlib.backends.backend_pdf import PdfPages  # noqa: E402
from matplotlib.patches import Patch  # noqa: E402

TIME_COLOR = "#a9a8a3"
FREQ_COLOR = "#d6d4cd"

# (method, label, domain)
METHODS = [("yin", "aubio YIN", "time"), ("yinfast", "aubio YIN-fast", "time"), ("schmitt", "aubio Schmitt", "time"),
           ("yinfft", "aubio YIN-FFT", "freq"), ("mcomb", "aubio multi-comb", "freq"),
           ("fcomb", "aubio fast comb", "freq"), ("specacf", "aubio spectral ACF", "freq")]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--results", default=os.path.join("Benchmarks", "AubioBenchmark", "results", "tuned"))
    parser.add_argument("--buffer", type=int, default=2048, help="aubio window size to compare (2048 matches DspConfig::fftSize)")
    parser.add_argument("--pdf", default="aubio_comparison.pdf")
    parser.add_argument("--scale", type=float, default=1.0, help="text size multiplier (shrinks the page)")
    parser.add_argument("--no-subtitle", action="store_true", help="only a large title (poster)")
    parser.add_argument("--label-scale", type=float, default=1.0, help="multiplies axis-label, tick and value text (poster)")
    parser.add_argument("--exclude", action="append", default=[], choices=[m for m, _, _ in METHODS],
                        help="leave an aubio method out (repeatable)")
    parser.add_argument("--ours-label", default="Ours (YIN)", help="bar label for our detector")
    parser.add_argument("--accuracy", action="store_true", help="one panel: %% of estimates within 50 cents")
    args = parser.parse_args()
    pr.set_label_scale(args.label_scale)
    k = args.label_scale
    pr.PAGE_SIZE = (11 / args.scale, 8.5 / args.scale)
    pr.SHOW_SUBTITLE = not args.no_subtitle

    ours = (args.ours_label, os.path.join(args.results, "yin_ours.csv"), OURS_COLOR)
    theirs = [(label, os.path.join(args.results, f"aubio_{m}_{args.buffer}.csv"), TIME_COLOR if d == "time" else FREQ_COLOR)
              for m, label, d in METHODS if m not in args.exclude]
    legend = [Patch(color=OURS_COLOR, label="Ours"), Patch(color=TIME_COLOR, label="aubio, time domain"),
              Patch(color=FREQ_COLOR, label="aubio, frequency domain")]
    detail = (f"Same STK Saxofony tones (33 tenor notes, 8 trials each), aubio 0.4.9 at {args.buffer}-sample windows, hop 512. "
              "aubio YIN tolerance tuned on trials 0-3 (0.0075, same as ours); the other aubio methods have no tunable constant.")

    with PdfPages(args.pdf) as pdf:
        if args.accuracy:
            scored = [(n, accuracy(p), c) for n, p, c in theirs]
            scored = [(ours[0], accuracy(ours[1]), ours[2])] + sorted(scored, key=lambda r: -r[1])
            fig, ax = plt.subplots(figsize=pr.PAGE_SIZE)
            fig.subplots_adjust(left=0.22 + 0.08 * (k - 1), right=0.9, top=0.8, bottom=0.2 + 0.07 * (k - 1))
            bar_panel(ax, [r[0] for r in scored], [r[1] for r in scored], [r[2] for r in scored],
                      f"% of estimates within {GROSS_CENTS:g} cents (right note)", lambda v: f"{v:.1f}%", text_scale=k)
            ax.invert_yaxis()
            pr.page_title(fig, "Pitch Detection Accuracy Rate", detail + " Estimates with no pitch count as misses.")
        else:
            rows = [(n,) + summarise(p) + (c,) for n, p, c in theirs]
            rows = [(ours[0],) + summarise(ours[1]) + (ours[2],)] + sorted(rows, key=lambda r: r[1])
            names, colors = [r[0] for r in rows], [r[3] for r in rows]
            fig, (left, right) = plt.subplots(1, 2, figsize=pr.PAGE_SIZE, sharey=True)
            fig.subplots_adjust(left=0.22 + 0.08 * (k - 1), right=0.96 - 0.04 * (k - 1), top=0.8,
                                bottom=0.2 + 0.07 * (k - 1), wspace=0.2 + 0.3 * (k - 1))
            poster = args.no_subtitle
            bar_panel(left, names, [r[1] for r in rows], colors,
                      "% more than 50 cents off" if poster else f"Estimates more than {GROSS_CENTS:g} cents off (%)",
                      lambda v: f"{v:.1f}%", text_scale=k)
            bar_panel(right, names, [r[2] for r in rows], colors,
                      "Median error (cents)" if poster else "Median |pitch error| (cents, log scale)",
                      lambda v: f"{v:.2f}" if v < 10 else f"{v:.0f}", log=True, text_scale=k)
            left.invert_yaxis()  # once: the panels share the y-axis, so ours ends up on top of both
            left.set_title("Wrong-note rate", loc="left", fontsize=11 * k, color=INK)
            right.set_title("Typical accuracy", loc="left", fontsize=11 * k, color=INK)
            pr.page_title(fig, "Pitch Detection Comparison", detail)
        fig.legend(handles=legend, loc="lower center", ncol=3, frameon=False, fontsize=9 * k)
        pdf.savefig(fig)
        plt.close(fig)
    print(f"Wrote {args.pdf}")


if __name__ == "__main__":
    main()
