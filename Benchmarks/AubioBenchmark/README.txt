aubio pitch-detector comparison (2026-11-30). Replaces the FFTune comparison (Benchmarks/FftuneBenchmark) for the figures.

Setup (once; aubio has no pip wheels for Windows, conda-forge has win-64 builds up to Python 3.11):
    conda create -y -n aubio-bench -c conda-forge python=3.11 aubio=0.4.9 numpy=1.26.4

Run (from the project root; tones come from `SystemBenchmark --export-tones=DIR`, the FFTune run's are reused):
    C:/Users/<you>/miniconda3/envs/aubio-bench/python.exe Benchmarks/AubioBenchmark/aubio_benchmark.py ^
        Benchmarks/FftuneBenchmark/tones Benchmarks/AubioBenchmark/results/tuned --tolerance yin=0.0075 --tolerance yinfast=0.0075
    copy Benchmarks/FftuneBenchmark/results/tuned/yin_ours.csv into the same folder
    python Benchmarks/AubioBenchmark/plot_aubio_comparison.py --pdf aubio_comparison.pdf [--scale 1.6 --no-subtitle --label-scale 1.5 --exclude yin --exclude yinfast --ours-label YIN]  (the current figure)
(`conda run` works too, but it can't take multi-line `python -c` scripts.)

Methods (2048 window, hop 512, 48 kHz, silence gate -90 dB, a fresh detector per tone, same settled-frame rule as the FFTune harness):
    time domain:      yin, yinfast (same algorithm as yin, FFT-computed difference function: identical results), schmitt
    frequency domain: yinfft (aubio's default), mcomb, fcomb, specacf

Tuning (on trials 0-3, checked on 4-7), % of estimates more than 50 cents off:
    yin / yinfast tolerance 0.0075 (default 0.15): 1.1 / 2.8   (default: 9.1 / 15.5; sweep 0.005-0.3, 0.0075 best, same as ours)
    yinfft tolerance: no effect anywhere in 0.3-0.99, left at default 0.85
    schmitt, mcomb, fcomb, specacf: no tunable constant in aubio's API
    ours (threshold 0.0075):                        1.1 / 2.9

Checks: on pure sines (110/220/440 Hz) fcomb, mcomb, schmitt and specacf are within ~0.4%, so the harness is right.
specacf's sax errors (2.2-2.5x, not a harmonic) and schmitt's octave errors are the algorithms on a harmonic-rich tone.
yinfft reads a 110 Hz sine ~60 cents sharp (low-frequency bias), but is fine on the sax tones (median 0.44 cents).
