#include <fftune.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    constexpr size_t hopSize = 512;
    constexpr size_t settleSamples = 19200;
    constexpr float sampleRate = 48000.0f;

    struct Tone
    {
        int midi, trial;
        size_t start;
        std::string note, file;
        double targetHz, inputHz;
    };

    std::vector<Tone> loadManifest (const std::string& dir)
    {
        std::vector<Tone> tones;
        std::ifstream file (dir + "/manifest.csv");
        std::string line;
        while (std::getline (file, line))
        {
            std::replace (line.begin(), line.end(), ',', ' ');
            std::istringstream fields (line);
            Tone t;
            fields >> t.midi >> t.note >> t.trial >> t.start >> t.targetHz >> t.inputHz >> t.file;
            tones.push_back (t);
        }
        return tones;
    }

    std::vector<float> loadSamples (const std::string& path)
    {
        std::ifstream in (path, std::ios::binary | std::ios::ate);
        std::vector<float> samples ((size_t) in.tellg() / sizeof (float));
        in.seekg (0);
        in.read ((char*) samples.data(), (std::streamsize) (samples.size() * sizeof (float)));
        return samples;
    }

    template <fftune::config Method>
    void run (const char* name, const std::vector<Tone>& tones,
              const std::string& inDir, const std::string& outDir, size_t bufferSize)
    {
        fftune::config conf = Method;
        conf.buffer_size = bufferSize;
        conf.hop_size = hopSize;
        conf.sample_rate = sampleRate;

        fftune::pitch_detector<Method> detector (conf);
        fftune::sample_buffer buffer (bufferSize);

        std::ofstream csv (outDir + "/fftune_" + name + "_" + std::to_string (bufferSize) + ".csv");
        csv << "test,build,shifter,note,midi,shift_semitones,voices,shifts,trial,harmonic,peak_found,"
               "target_hz,input_hz,expected_hz,output_hz,pitch_error_cents,input_level_db,output_level_db,level_error_db,"
               "first_sample_ms,onset_ms,compute_ms,max_block_compute_ms,stk_set_hz,harmonic_fraction\n";
        csv.precision (10);

        for (const auto& tone : tones)
        {
            const auto samples = loadSamples (inDir + "/" + tone.file);
            std::fill_n (buffer.data, buffer.size, 0.0f);

            for (size_t pos = tone.start; pos + hopSize <= samples.size(); pos += hopSize)
            {
                buffer.read (samples.data() + pos, hopSize);

                // Same rule as testDetector: only frames made entirely of the settled tone
                if (pos < settleSamples + bufferSize)
                    continue;

                const auto notes = detector.detect (buffer);
                double hz = 0.0;
                if (! notes.empty() && notes[0].valid())
                    hz = fftune::midi_to_freq (notes[0].note) * std::pow (2.0, notes[0].intonation / 12.0);

                csv << "detector,Release," << name << ',' << tone.note << ',' << tone.midi << ",,,,"
                    << tone.trial << ",,," << tone.targetHz << ',' << tone.inputHz << ",," << hz << ',';
                if (hz > 0.0)
                    csv << 1200.0 * std::log2 (hz / tone.inputHz);
                csv << ",,,,,,,,,\n";
            }
        }
        std::printf ("Finished %s\n", name);
    }
}

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::printf ("Usage: fftune_benchmark TONES_DIR OUT_DIR [BUFFER_SIZE]\n");
        return 1;
    }

    const std::string inDir = argv[1], outDir = argv[2];
    const size_t bufferSize = argc > 3 ? std::stoul (argv[3]) : 2048;

    const auto tones = loadManifest (inDir);
    std::printf ("%zu tones, buffer %zu\n", tones.size(), bufferSize);
    if (tones.empty())
        return 1;

    run<fftune::yin_config> ("yin", tones, inDir, outDir, bufferSize);
    run<fftune::yin_patient_config> ("yin_patient", tones, inDir, outDir, bufferSize);
    run<fftune::fftune_spectral_config> ("spectral", tones, inDir, outDir, bufferSize);
    run<fftune::fast_comb_config> ("fast_comb", tones, inDir, outDir, bufferSize);
    run<fftune::double_fft_config> ("double_fft", tones, inDir, outDir, bufferSize);
    run<fftune::schmitt_config> ("schmitt", tones, inDir, outDir, bufferSize);
    return 0;
}
