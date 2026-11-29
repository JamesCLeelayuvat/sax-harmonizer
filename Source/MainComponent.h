#pragma once

#include <JuceHeader.h>
#include "DSP/HarmonizerEngine.h"
#include "GUI/LevelMeter.h"

//==============================================================================
/*
    The app window's content: opens the audio device (mono mic in, stereo out),
    forwards the audio callbacks to HarmonizerEngine, and hosts the GUI.

    Around the engine it handles only routing and monitoring: input/output
    metering, the master gain, and copying the engine's mono result to both
    speakers. All harmonizing happens inside HarmonizerEngine.
*/
class MainComponent  : public juce::AudioAppComponent,
                       private juce::Timer
{
public:
    //==============================================================================
    MainComponent();
    ~MainComponent() override;

    //==============================================================================
    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override;
    void releaseResources() override;

    //==============================================================================
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    //==============================================================================
    void timerCallback() override;
    void showAudioSettings();
    void updateVoicesLabel (float inputFrequency);
    void updateIntervalButtons();
    void startPitchLog();
    void stopPitchLog();
    void writePitchLog(); // drains the engine's PitchLog into the CSV
    void startRecording();
    void stopRecording();
    void setUpGainSlider (juce::Slider& slider, juce::Label& label, const juce::String& name,
                          double initialDb, std::function<void (float)> onGainChange);

    HarmonizerEngine engine;

    // Shared with the audio thread
    std::atomic<float> masterGain { 1.0f };
    std::atomic<float> inputPeak { 0.0f };
    std::atomic<float> outputPeak { 0.0f };

    // Audio thread only
    juce::SmoothedValue<float> smoothedMasterGain;

    // GUI
    juce::Label titleLabel, pitchLabel, voicesLabel;
    juce::TextButton settingsButton { "Audio Settings..." };
    juce::TextButton clearButton { "Clear" };
    juce::TextButton logButton { "Log pitch" };

    // Pitch log (GUI thread only)
    juce::File logFile;
    std::unique_ptr<juce::FileOutputStream> logStream;
    int logRows = 0;

    // WAV recording, left = mic input, right = output. The GUI thread starts and stops
    // it; the audio thread hands samples to a ThreadedWriter, whose FIFO is emptied to
    // disk on recordThread. (recordThread is declared first, so it outlives the writer.)
    juce::TextButton recordButton { "Record" };
    juce::TimeSliceThread recordThread { "WAV recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    juce::CriticalSection writerLock;                                          // guards activeWriter
    std::atomic<juce::AudioFormatWriter::ThreadedWriter*> activeWriter { nullptr }; // what the audio thread writes to
    juce::AudioBuffer<float> recordBuffer;                                     // audio thread only
    std::atomic<double> currentSampleRate { 44100.0 };
    juce::File recordFile;
    juce::uint32 recordStartMs = 0;
    juce::ComboBox keyBox, directionBox, transpositionBox;
    juce::Label keyLabel, directionLabel, transpositionLabel;
    // One toggle per interval number, 2nd .. 7th
    std::array<juce::TextButton, NoteController::highestInterval - NoteController::lowestInterval + 1> intervalButtons;
    juce::Slider dryGainSlider, harmonyGainSlider, masterGainSlider;
    juce::Label dryGainLabel, harmonyGainLabel, masterGainLabel;
    LevelMeter inputMeter, outputMeter;
    juce::Label inputMeterLabel, outputMeterLabel;

    juce::ApplicationProperties appProperties;
    juce::Component::SafePointer<juce::DialogWindow> settingsWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
