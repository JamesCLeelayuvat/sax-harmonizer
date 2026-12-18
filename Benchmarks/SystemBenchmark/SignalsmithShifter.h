
#pragma once
#include <JuceHeader.h>
#include <signalsmith-stretch/signalsmith-stretch.h>
#include "../../Source/DSP/DspConfig.h"

// Wraps signalsmith-stretch in the same interface as PitchShifter so the benchmark can use it.
class SignalsmithShifter
{
public:
    void prepare(double sampleRate, int numChannels)
    {
        juce::ignoreUnused(sampleRate);
        // Same window and hop as our shifters, so the comparison is fair (and the latency is the same)
        stretch.configure(numChannels, DspConfig::fftSize, DspConfig::hopSize);
        stretch.reset();
    }

    void reset() { stretch.reset(); }

    void setSemitones(float semitones) { stretch.setTransposeSemitones(semitones); }

    void process(const juce::AudioBuffer<float>& input, juce::AudioBuffer<float>& output, int numSamples)
    {
        // Same number of samples in and out = pitch shift only, no time stretch
        stretch.process(input.getArrayOfReadPointers(), numSamples,
                        output.getArrayOfWritePointers(), numSamples);
    }

    int getLatencySamples() const { return stretch.inputLatency() + stretch.outputLatency(); }

private:
    signalsmith::stretch::SignalsmithStretch<float> stretch { 42L }; // fixed seed so runs are repeatable
};