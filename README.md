# Sax Harmonizer

**A real-time harmonizer for saxophone, written in C++ with JUCE.** It listens to a live saxophone through a microphone, detects the note being played, and adds up to four pitch-shifted harmony voices that stay in the chosen key. All of the signal processing (pitch detection, phase-vocoder pitch shifting, key-aware interval logic) is implemented from scratch on top of JUCE's FFT. There is also a benchmark suite that measures accuracy, latency and timbre against open-source libraries.

Senior capstone project for COMP490 (Senior Seminar), Occidental College, Fall 2026.

<p align="center"><img src="docs/images/gui.png" width="720" alt="Sax Harmonizer main window: key, harmony direction and transposition selectors, interval buttons, gain sliders and level meters"></p>

| | |
|---|---|
| **Language / framework** | C++17, JUCE 9 (`juce_dsp` FFT), MSVC |
| **DSP** | YIN pitch detection (FFT autocorrelation), phase vocoder with Laroche–Dolson peak locking |
| **Tooling** | Projucer + CMake/CTest builds, console test apps, C++ benchmark harness, Python/matplotlib plotting, Docker and conda for third-party comparisons |
| **Headline results** | Median pitch-detection error **0.07 cents** (98% of frames on the right note). Median pitch-shift error **0.004 cents**. **≈1.7 ms** of CPU per 10.7 ms audio block with 4 voices (Release) |

---

## Contents

- [What it does](#what-it-does)
- [Installation](#installation)
- [Usage](#usage)
- [Architecture](#architecture)
- [Results and benchmarks](#results-and-benchmarks)
- [Testing](#testing)
- [Repository layout](#repository-layout)
- [Status and known limitations](#status-and-known-limitations)
- [Acknowledgements](#acknowledgements)

---

## What it does

1. **Listens.** It takes mono microphone input through any Windows audio driver (WASAPI, ASIO, DirectSound).
2. **Detects pitch.** A YIN pitch detector estimates the fundamental frequency every 512 samples (≈10.7 ms at 48 kHz).
3. **Chooses harmonies.** You pick a major key, a direction (above or below) and up to four diatonic intervals (2nd through 7th). For each detected note, the app decides whether each interval should be major, minor, perfect, augmented or diminished so that the harmony note lands in the key. A 3rd above E in C major is a minor 3rd (G); a 3rd above F is a major 3rd (A).
4. **Shifts and mixes.** Each harmony voice is a phase-vocoder pitch shifter. The voices are summed, gain-staged and sent to stereo output.
5. **Records and logs.** One click records a stereo WAV (left = dry mic, right = processed output) or logs per-block pitch readings to CSV for later analysis.

The GUI shows the detected note, input and output level meters, dB gain sliders (dry, harmony, master) and an audio-device settings dialog whose choices persist between sessions.

---

## Installation

The app was developed and tested on **Windows 10/11 (x64)**. JUCE is cross-platform, but only the Visual Studio exporter is configured.

### Prerequisites

| Tool | Version used | Notes |
|---|---|---|
| Visual Studio 2022 Build Tools, or VS 2022/2026 | MSVC v143 | "Desktop development with C++" workload |
| [JUCE](https://juce.com/get-juce/) | 9.0.2 | Expected at `C:/Program Files/JUCE` (it provides `modules/` and `Projucer.exe`) |
| CMake (optional) | ≥ 3.22 | For the alternative CMake/CTest build |
| Python (optional) | 3.10+ | Only for regenerating benchmark plots: `pip install -r requirements.txt` |

### Option A: Projucer / MSBuild (primary build)

`sax-harmonizer.jucer` is the source of truth. It generates `Builds/VisualStudio2026/` and `JuceLibraryCode/`, and both are committed, so you can build straight away:

```powershell
git clone https://github.com/JamesCLeelayuvat/sax-harmonizer.git
cd sax-harmonizer

& "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/MSBuild/Current/Bin/amd64/MSBuild.exe" `
    Builds/VisualStudio2026/sax-harmonizer.sln `
    -p:Configuration=Release -p:Platform=x64 -p:PlatformToolset=v143 -m

./Builds/VisualStudio2026/x64/Release/App/NewProject.exe
```

> The Projucer exporter targets VS 2026 (toolset v145). `-p:PlatformToolset=v143` lets the VS 2022 Build Tools compile it. If you have VS 2026 installed, you can open the `.sln` and build directly. The executable is still named `NewProject.exe`, left over from the project template.

If JUCE is installed somewhere else, open `sax-harmonizer.jucer` in Projucer, fix the module paths, and save to regenerate the build files.

### Option B: CMake

```powershell
cmake --preset vs2022            # add -DJUCE_DIR="D:/path/to/JUCE" if JUCE isn't in C:/Program Files/JUCE
cmake --build --preset release
ctest --preset debug             # builds/runs the unit-test apps (after: cmake --build --preset debug)
```

Output: `build/SaxHarmonizer_artefacts/Release/sax-harmonizer.exe`. The CMake build also builds both test apps and both benchmark apps.

---

## Usage

1. **Pick your audio device.** Click **Audio Settings…**, choose your audio interface or microphone as the input, and set a small buffer size. Prefer **WASAPI or ASIO**; DirectSound tends to click at low buffer sizes. Your choices are saved.
2. **Set the input level.** Play and watch the input meter. A healthy, unclipped level matters: quiet input makes the pitch detector less reliable.
3. **Choose the harmony.**
   - **Key**: the major key of the tune.
   - **Key written for**: `Concert (C)`, `Bb (soprano)` (also tenor) or `Eb (alto)`, so you can enter the key exactly as it appears on your part.
   - **Harmony** (`Above` / `Below`): which side of the melody the harmonies go.
   - **Interval buttons (2nd–7th)**: toggle up to four. Each one is a separate voice. **Clear** turns them all off.
4. **Mix.** Use the **Dry**, **Harmony** and **Master** sliders (in dB). The output meter shows the final level.
5. **Capture (optional).**
   - **Record** writes `Documents/sax-harmonizer/recording <date>.wav` (32-bit float stereo: L = mic in, R = processed out).
   - **Log pitch** writes `Documents/sax-harmonizer/pitch log <date>.csv` with one row per audio block: time, input level, detected Hz, MIDI note, cents offset, voice count, and each voice's shift.

Use headphones to avoid feedback from the speakers into the microphone.

---

## Architecture

### Signal flow (audio thread)

```
 mic ─► MainComponent (juce::AudioAppComponent, 1 in / 2 out)
          │  input meter ─► HarmonizerEngine ─► master gain ─► output meter ─► copy to L/R
          │
          └─ HarmonizerEngine   (all DSP, no GUI; prepare / process / release)
               │
               ├─ PitchDetector ─────► f0 (Hz) ──┐
               │    YIN on the last 2048 samples │
               │    every 512 samples            ▼
               ├─ NoteController ◄── key, direction, intervals (from GUI, lock-free)
               │    f0 ─► pitch class ─► semitone shift per voice (diatonic)
               │                                 │
               ├─ PitchShifter × N  ◄────────────┘  (one per active voice, up to 4)
               │    STFT ─► peak-locked spectral shift ─► ISTFT / overlap-add
               │
               └─ Σ voices (+ dry) ─► gain ─► channel 0
```

`MainComponent` only routes and monitors audio. All DSP lives in `HarmonizerEngine` and the classes it owns. The engine works in place on channel 0 with `startSample/numSamples`. The GUI reaches it through only three interfaces: `getNoteController()`, `getParameters()` and `getPitchLog()`.

### Components

| Class | File | Responsibility |
|---|---|---|
| `HarmonizerEngine` | `Source/DSP/HarmonizerEngine.*` | Owns the detector, note controller and voices. Routes time-domain blocks. Holds the last valid pitch through silent gaps so harmonies don't drop out between notes. |
| `PitchDetector` | `Source/DSP/PitchDetector.*` | **YIN** fundamental-frequency estimator. Keeps its own ring buffer and analyses the last `fftSize` (2048) samples, unwindowed, every `hopSize` (512). The difference function is computed in O(N log N) through a zero-padded FFT autocorrelation plus prefix-sum energy terms, instead of the naive O(N²). Then it applies the cumulative-mean-normalised difference, an absolute threshold (0.0075, tuned on benchmark data), and parabolic interpolation for sub-sample lag accuracy. |
| `PitchShifter` | `Source/DSP/PitchShifter.*` | Hand-written **phase vocoder**: Hann-windowed STFT (2048 / 512 hop, 75% overlap). It shifts spectral peaks Laroche–Dolson style (moving each peak's whole region of influence) with **identity phase locking**, which keeps the phase relationships around each harmonic intact and avoids the "phasiness" of a basic vocoder. Then inverse FFT and overlap-add. Latency = `fftSize` samples. |
| `ReferencePitchShifter` | `Source/DSP/ReferencePitchShifter.*` | Second implementation of the same algorithm, adding frame-to-frame peak tracking. Written with an AI assistant as a reference to cross-check `PitchShifter`. Same API. Used only by the benchmarks, not by the app. |
| `NoteController` | `Source/Midi/NoteController.*` | Music-theory layer. It turns (key, transposition, direction, selected interval numbers) plus the detected pitch class into a semitone shift for each voice, choosing interval quality so the harmony stays diatonic. GUI selections are stored as a lock-free atomic bitmask. |
| `HarmonizerParameters` | `Source/DSP/HarmonizerParameters.h` | Atomics shared between threads: dry and harmony gain (GUI → audio), detected frequency (audio → GUI). |
| `PitchLog` | `Source/Utils/PitchLog.h` | Lock-free FIFO of per-block readings that the GUI drains to CSV. |
| `RingBuffer`, `TuningUtils` | `Source/Utils/` | Circular sample buffer. 12-TET helpers (`2^(n/12)` ratios, Hz ↔ MIDI). |
| `LevelMeter` | `Source/GUI/LevelMeter.h` | Peak meter component. |
| `DspConfig` | `Source/DSP/DspConfig.h` | The one place for `fftOrder`, `fftSize`, `hopSize` and `maxVoices`. The engine, detector, shifters, tests and benchmarks all read these values from here. |

### Real-time design decisions

- **No allocation on the audio thread.** FFT objects, buffers and per-voice state are sized in `prepare()`. `process()` only touches pre-allocated memory.
- **Lock-free GUI ↔ audio communication.** Atomics for parameters and interval selections, and a single-producer/single-consumer FIFO for the pitch log. WAV recording goes through `AudioFormatWriter::ThreadedWriter`, so disk I/O happens on a background thread.
- **Each DSP block owns its STFT.** The detector and every voice take plain time-domain blocks and do their own framing, so each one can be tested and benchmarked on its own.
- **Gain smoothing.** `SmoothedValue` on the master gain prevents zipper noise when sliders move.
- **One source of truth for constants.** Changing `DspConfig::fftOrder` reconfigures the whole pipeline, including the tests.

---

## Results and benchmarks

All numbers below come from the whole-application benchmark (`Benchmarks/SystemBenchmark`). Its input is a physically modelled saxophone: STK's `Saxofony` waveguide model, calibrated per note because STK plays up to 24 cents flat. Every note in the **tenor saxophone range** (concert A♭2–E5, 33 notes) is played at 48 kHz in 512-sample blocks, 8 trials per note. The raw data is in [`results/benchmark_results.csv`](results/benchmark_results.csv) and the full report is in [`results/benchmark_results.pdf`](results/benchmark_results.pdf). The paper's numbers come from git tag `paper-results-2026-12-04`.

### 1. Pitch detection

| Metric (19,663 estimates) | Result |
|---|---|
| Median absolute error | **0.07 cents** |
| 95th-percentile error (all frames) | 0.39 cents |
| Frames within 5 cents | 98.0% |
| Frames within 50 cents (right note) | 98.0% |

There are no near misses: every frame more than 5 cents off is a **harmonic error** (octave or twelfth), mostly between C4 and B4, where the modelled sax has a very strong second harmonic. One cent is 1/100 of a semitone.

<p align="center"><img src="docs/images/detector_error_by_note.png" width="560" alt="Mean pitch detection error per note"></p>

**Compared with aubio 0.4.9** (a widely used C audio-analysis library), run on exactly the same exported tones with the same window, hop and settling rules. aubio's YIN tolerance was tuned on the same data to give it a fair comparison:

| Detector | Wrong-note rate (> 50 cents off) | Median error (cents) |
|---|---|---|
| **This project (YIN)** | **2.0%** | **0.07** |
| aubio YIN (tuned) | 1.9% | 0.08 |
| aubio YIN-FFT (default) | 6.1% | 0.44 |
| aubio fast comb | 10.6% | 0.61 |
| aubio multi-comb | 21.4% | 0.71 |
| aubio Schmitt trigger | 64.8% | 1200 (octave) |
| aubio spectral ACF | 94.6% | 1466 |

<p align="center"><img src="docs/images/detector_vs_aubio.png" width="620" alt="Pitch detection comparison against aubio"></p>

The detector matches aubio's tuned YIN and is more accurate than every other aubio method on saxophone tones. An earlier comparison against [FFTune](https://github.com/fftune/fftune) (in `Benchmarks/FftuneBenchmark`, run in Docker) reached the same conclusion.

### 2. Pitch-shift accuracy

Every note × every shift from −12 to +12 semitones (792 runs per shifter). The output pitch is measured with the detector. The comparison is **signalsmith-stretch** v1.3.2, a well-regarded open-source pitch/time library, configured to the same FFT and hop size.

| Shifter | Median pitch error | 95th pct | Max | Median level change |
|---|---|---|---|---|
| **PitchShifter (this project)** | **0.004 cents** | 0.42 cents | 5.5 cents | 0.53 dB |
| ReferencePitchShifter | 0.003 cents | 0.04 cents | 0.4 cents | 0.44 dB |
| signalsmith-stretch | 4.3 cents | 20.7 cents | 697 cents | 0.23 dB |

<p align="center"><img src="docs/images/shifter_pitch_error.png" width="560" alt="Pitch-shift error by input note"></p>

### 3. Timbre preservation

The input and output are both FFT-analysed and each harmonic's interpolated peak is compared with where it should be (19,389 harmonic measurements per shifter):

| Shifter | Median harmonic frequency error | Median harmonic level error | Harmonics found |
|---|---|---|---|
| **PitchShifter** | **0.02 cents** | 0.85 dB | 99.3% |
| signalsmith-stretch | 0.70 cents | 0.66 dB | 97.4% |

`PitchShifter` keeps harmonic levels more accurately than signalsmith for shifts up to about ±8 semitones. Beyond that, signalsmith does better.

<p align="center"><img src="docs/images/shifter_timbre.png" width="560" alt="Harmonic level error by shift size"></p>

### 4. Latency and CPU cost

50 randomised trials per voice count (random note, shifts and block alignment), measured through the full `HarmonizerEngine`. Audio-driver buffering is not included.

| Build | Voices | Latency to audible onset (avg / max) | CPU time per 512-sample block (avg / worst) | Share of the 10.7 ms block |
|---|---|---|---|---|
| Release | 1 | 30.6 / 37.0 ms | 0.65 / 1.17 ms | ~6% |
| Release | 2 | 32.1 / 35.7 ms | 0.90 / 1.36 ms | ~8% |
| Release | 3 | 33.0 / 38.1 ms | 1.40 / 1.89 ms | ~13% |
| Release | 4 | 33.3 / 37.9 ms | 1.75 / 2.27 ms | ~16% |
| Debug | 4 | 40.3 / 44.8 ms | 8.75 / 11.5 ms | ~82% |

"Audible onset" means the first output sample within 40 dB of the output peak. The latency is dominated by the 2048-sample analysis window, which the frequency resolution needed for low saxophone notes requires. Four voices use about a sixth of one core in Release.

### Reproducing

```powershell
# Whole-application benchmark (Release + Debug), writes results/benchmark_results.csv and .pdf
powershell -ExecutionPolicy Bypass -File Benchmarks/SystemBenchmark/run_benchmark.ps1

# Side-by-side shifter comparison PDF
python Benchmarks/SystemBenchmark/plot_shifter_comparison.py --exclude ReferencePitchShifter

# Detector-only benchmark over the full sax family (bari low A to soprano high F#), sine / sax / sax+noise
powershell -ExecutionPolicy Bypass -File Benchmarks/DetectorBenchmark/run_benchmark.ps1
```

The aubio and FFTune comparisons need their own environments (conda and Docker). See `Benchmarks/AubioBenchmark/README.txt` and `Benchmarks/FftuneBenchmark/Dockerfile`. The original test plan is in [`docs/benchmark_plan.md`](docs/benchmark_plan.md).

---

## Testing

Two console test apps (no framework, each returns non-zero on failure). Both are also registered with CTest:

```powershell
powershell -ExecutionPolicy Bypass -File Tests/PitchDetectorTests/run_tests.ps1   # sines -> detector, within one FFT bin
powershell -ExecutionPolicy Bypass -File Tests/PitchShifterTests/run_tests.ps1    # sines and a 12-harmonic sax tone through the shifter
```

- **PitchDetectorTests** feeds sine waves at known frequencies and checks the detected frequency.
- **PitchShifterTests** runs sines and a synthetic 12-harmonic sax tone through the shifter in 512-sample blocks. It checks output pitch, RMS level, and the fraction of output energy on the expected harmonics.

---

## Repository layout

```
sax-harmonizer/
├── Source/                     Application source
│   ├── Main.cpp, MainComponent.*   App window, GUI, audio routing, recording
│   ├── DSP/                    HarmonizerEngine, PitchDetector, PitchShifter, ReferencePitchShifter, DspConfig
│   ├── Midi/                   NoteController (key / interval logic)
│   ├── GUI/                    LevelMeter
│   └── Utils/                  RingBuffer, TuningUtils, PitchLog
├── Tests/
│   ├── PitchDetectorTests/     Unit-test console app (own .jucer)
│   └── PitchShifterTests/      Unit-test console app (own .jucer)
├── Benchmarks/
│   ├── SystemBenchmark/        Whole-app benchmark (C++) + plot_results.py / plot_shifter_comparison.py
│   ├── DetectorBenchmark/      Detector-only benchmark across the whole sax family
│   ├── AubioBenchmark/         aubio detector comparison (Python, conda)
│   └── FftuneBenchmark/        FFTune detector comparison (C++, Docker)
├── results/                    Paper benchmark run (CSV + PDF report, comparison PDFs)
├── docs/                       Benchmark plan, README figures
├── ThirdParty/                 Vendored: signalsmith-stretch, signalsmith-linear, STK Saxofony subset
├── Builds/, JuceLibraryCode/   Projucer-generated (do not edit by hand)
├── sax-harmonizer.jucer        Projucer project (source of truth for the VS build)
├── CMakeLists.txt, CMakePresets.json   Alternative CMake build
└── requirements.txt            Pinned Python deps for the plot scripts
```

---

## Status and known limitations

- **Latency benchmark and the dry signal.** The paper's latency numbers were measured with the dry signal muted. With the dry mix on, mute it for that test, or the first output sample is simply the dry input.
- **Latency** of about 30–40 ms is inherent to a 2048-sample STFT. It suits practice and sustained playing but is noticeable on fast passages. A smaller FFT or a time-domain shifter (PSOLA) would cut it, at the cost of accuracy on low notes.
- **No formant preservation.** Large shifts (beyond about ±8 semitones) change the instrument's apparent tone colour.
- **Harmonic (octave) errors** in about 2% of detector frames, concentrated around C4–B4.
- **Major keys only.** Minor and modal keys would be a natural extension of `NoteController`.
- **Windows only**, as configured. The code uses only JUCE APIs, so macOS and Linux exporters could be added in Projucer.

---

## Acknowledgements

- [JUCE](https://juce.com/), the audio application framework and FFT.
- [The Synthesis ToolKit in C++ (STK)](https://github.com/thestk/stk), Perry R. Cook and Gary P. Scavone. The `Saxofony` model generates the benchmark input tones.
- [signalsmith-stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch), Geraint Luff (MIT). Used as a benchmark comparison.
- [aubio](https://aubio.org/), Paul Brossier. Used as a pitch-detection comparison.
- A. de Cheveigné and H. Kawahara, "YIN, a fundamental frequency estimator for speech and music," *JASA* 111(4), 2002.
- J. Laroche and M. Dolson, "New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects," *IEEE WASPAA*, 1999.
