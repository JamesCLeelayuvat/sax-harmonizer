"""Runs aubio's pitch detectors on the tones SystemBenchmark exports and writes SystemBenchmark-format CSVs.

Usage (from the project root, in the aubio-bench conda env, see README.txt):
    conda run -n aubio-bench python Benchmarks/AubioBenchmark/aubio_benchmark.py TONES_DIR OUT_DIR
        [--buffer 2048] [--method yinfft --method mcomb ...] [--tolerance yin=0.15 ...] [--trials 0-3]
TONES_DIR is what `SystemBenchmark --export-tones=DIR` writes (manifest.csv + raw float32 files).
Mirrors Benchmarks/FftuneBenchmark/fftune_benchmark.cpp: a fresh detector per tone, fed hop-sized blocks from the
tone's start, and only frames made entirely of the settled tone are scored. Writes OUT_DIR/aubio_<method>_<buffer>.csv.
"""
import argparse
import csv
import math
import os
import time

import aubio
import numpy as np

HOP_SIZE = 512
SETTLE_SAMPLES = 19200
SAMPLE_RATE = 48000

# time domain: yin, yinfast, schmitt. frequency domain: yinfft, mcomb, fcomb, specacf.
METHODS = ["yin", "yinfast", "schmitt", "yinfft", "mcomb", "fcomb", "specacf"]

HEADER = ("test,build,shifter,note,midi,shift_semitones,voices,shifts,trial,harmonic,peak_found,"
          "target_hz,input_hz,expected_hz,output_hz,pitch_error_cents,input_level_db,output_level_db,level_error_db,"
          "first_sample_ms,onset_ms,compute_ms,max_block_compute_ms,stk_set_hz,harmonic_fraction").split(",")


def load_manifest(tones_dir):
    with open(os.path.join(tones_dir, "manifest.csv"), newline="") as f:
        return [dict(midi=int(r[0]), note=r[1], trial=int(r[2]), start=int(r[3]),
                     target_hz=float(r[4]), input_hz=float(r[5]), file=r[6]) for r in csv.reader(f) if r]


def parse_trials(text):
    if not text:
        return None
    lo, _, hi = text.partition("-")
    return set(range(int(lo), int(hi or lo) + 1))


def run(method, tones, tones_dir, out_dir, buffer_size, tolerance, silence):
    name = f"aubio_{method}"
    path = os.path.join(out_dir, f"{name}_{buffer_size}.csv")
    compute = 0.0
    frames = 0
    with open(path, "w", newline="") as f:
        out = csv.writer(f)
        out.writerow(HEADER)
        for tone in tones:
            samples = np.fromfile(os.path.join(tones_dir, tone["file"]), dtype=np.float32)
            detector = aubio.pitch(method, buffer_size, HOP_SIZE, SAMPLE_RATE)
            detector.set_unit("Hz")
            detector.set_silence(silence)
            if tolerance is not None:
                detector.set_tolerance(tolerance)

            pos = tone["start"]
            while pos + HOP_SIZE <= len(samples):
                block = samples[pos:pos + HOP_SIZE]
                t0 = time.perf_counter()
                hz = float(detector(block)[0])
                compute += time.perf_counter() - t0
                frames += 1
                settled = pos >= SETTLE_SAMPLES + buffer_size  # same rule as testDetector / the FFTune harness
                pos += HOP_SIZE
                if not settled:
                    continue
                row = dict.fromkeys(HEADER, "")
                row.update(test="detector", build="Release", shifter=name, note=tone["note"], midi=tone["midi"],
                           trial=tone["trial"], target_hz=tone["target_hz"], input_hz=tone["input_hz"],
                           output_hz=hz)
                if hz > 0.0:
                    row["pitch_error_cents"] = 1200.0 * math.log2(hz / tone["input_hz"])
                out.writerow([row[k] for k in HEADER])
    print(f"Finished {name} (tolerance {tolerance if tolerance is not None else 'default'}, "
          f"{1e6 * compute / max(frames, 1):.1f} us per hop) -> {path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("tones_dir")
    parser.add_argument("out_dir")
    parser.add_argument("--buffer", type=int, default=2048, help="window size (2048 matches DspConfig::fftSize)")
    parser.add_argument("--method", action="append", choices=METHODS, help="repeatable; default all")
    parser.add_argument("--tolerance", action="append", default=[], metavar="METHOD=VALUE",
                        help="override aubio's default tolerance for a method (repeatable)")
    parser.add_argument("--silence", type=float, default=-90.0, help="aubio silence gate in dB (aubio default -90)")
    parser.add_argument("--trials", help="only these trials, e.g. 0-3 (for tuning)")
    args = parser.parse_args()

    tolerances = {m: float(v) for m, v in (t.split("=") for t in args.tolerance)}
    trials = parse_trials(args.trials)
    tones = [t for t in load_manifest(args.tones_dir) if trials is None or t["trial"] in trials]
    print(f"{len(tones)} tones, buffer {args.buffer}, hop {HOP_SIZE}, aubio {aubio.version}")
    os.makedirs(args.out_dir, exist_ok=True)
    for method in args.method or METHODS:
        run(method, tones, args.tones_dir, args.out_dir, args.buffer, tolerances.get(method), args.silence)


if __name__ == "__main__":
    main()
