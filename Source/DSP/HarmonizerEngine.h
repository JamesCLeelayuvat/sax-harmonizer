#pragma once

#include <JuceHeader.h>
#include "PitchShifter.h"
#include "ReferencePitchShifter.h"
#include "HarmonizerParameters.h"
#include "PitchDetector.h"
#include "../Midi/NoteController.h"
#include "DspConfig.h"
#include "../Utils/PitchLog.h"

//==============================================================================
/*
    All audio processing, no GUI code. MainComponent owns one of these and
    forwards the audio callbacks to it.

    Channel contract with MainComponent: process() gets the mono mic signal in
    channel 0 and must leave its mono mix (dry + harmonies) in channel 0.
    MainComponent then applies the master gain, meters the result, and copies
    channel 0 to the other output channels (both speakers).

    The GUI talks to the engine only through getNoteController() (key,
    direction and which harmony intervals are selected) and getParameters() (gains in, detected
    pitch out). Both are lock-free, so they're safe to read in process().

    The detector and each voice do their own FFTs (the detector's frame is
    unwindowed, the shifters' are Hann-windowed), so the engine only routes
    audio. Latency: fftSize samples (the shifters').
*/
class HarmonizerEngine
{
public:
    void prepare(double sampleRate, int maxBlockSize);
    void process(juce::AudioBuffer<float> &buffer, int startSample, int numSamples);
    void release();

    NoteController &getNoteController() { return notes; }
    HarmonizerParameters &getParameters() { return parameters; }
    PitchLog &getPitchLog() { return pitchLog; } // per-block pitch readings, for the GUI's "Log pitch" button

private:
    PitchDetector detector;
    NoteController notes;
    HarmonizerParameters parameters;
    // ISOLATION TEST: routed through ReferencePitchShifter. Switch back to PitchShifter to compare.
    std::vector<ReferencePitchShifter> voices = std::vector<ReferencePitchShifter>(DspConfig::maxVoices);
    juce::AudioBuffer<float> input;
    juce::AudioBuffer<float> voiceOutput;    // one voice's output for this block
    juce::AudioBuffer<float> outputCombined; // all the voices summed
    float lastInputFrequency = 0.0f;         // last non-zero detected pitch (Hz)

    PitchLog pitchLog;
    double currentSampleRate = 44100.0;
    juce::int64 samplesProcessed = 0; // for the log's timestamps
};
