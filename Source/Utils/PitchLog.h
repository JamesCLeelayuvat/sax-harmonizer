#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include "../Midi/NoteController.h"

//==============================================================================
/*
    Hands pitch readings from the audio thread to the GUI thread for logging.

    The audio thread can't write files (it might block and cause dropouts), so
    HarmonizerEngine push()es one Entry per block into a lock-free FIFO, and
    the GUI timer drain()s them and writes them to disk. While disabled, push()
    does nothing. If the GUI falls behind and the FIFO fills up, new entries
    are dropped (counted in getNumDropped()).
*/
class PitchLog
{
public:
    struct Entry
    {
        double timeSeconds = 0.0;  // since the engine was prepared
        float inputRmsDb = -100.0f; // input level of the block, dBFS
        float frequency = 0.0f;     // detector output, Hz (0 = nothing detected)
        int numVoices = 0;
        std::array<float, NoteController::maxVoices> shifts{}; // semitones applied to each voice
    };

    void setEnabled(bool shouldBeEnabled)
    {
        if (shouldBeEnabled)
            dropped = 0; // count per log
        enabled = shouldBeEnabled;
    }
    bool isEnabled() const { return enabled.load(); }
    int getNumDropped() const { return dropped.load(); }

    // Audio thread
    void push(const Entry &entry)
    {
        if (!isEnabled())
            return;

        const auto scope = fifo.write(1);
        if (scope.blockSize1 + scope.blockSize2 == 0)
        {
            ++dropped;
            return;
        }

        entries[(size_t)(scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)] = entry;
    }

    // GUI thread: calls handler(const Entry&) for every waiting entry, oldest first
    template <typename Handler>
    void drain(Handler &&handler)
    {
        const auto scope = fifo.read(fifo.getNumReady());
        scope.forEach([&](int index) { handler(entries[(size_t)index]); });
    }

private:
    static constexpr int capacity = 4096; // ~40 s of 512-sample blocks at 48 kHz
    juce::AbstractFifo fifo{capacity};
    std::array<Entry, capacity> entries;
    std::atomic<bool> enabled{false};
    std::atomic<int> dropped{0};
};
