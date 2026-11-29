#include "MainComponent.h"
#include "Utils/TuningUtils.h"

namespace
{
    constexpr int numInputChannels = 1; // mono mic
    constexpr int numOutputChannels = 2;
    constexpr float minGainDb = -60.0f; // slider bottom = silence
    const char* const deviceStateKey = "audioDeviceState";

    // Raises target to value if value is bigger. Lets the audio thread report a
    // peak that the GUI timer later reads and resets.
    void storeMax (std::atomic<float>& target, float value)
    {
        auto current = target.load();
        while (value > current && ! target.compare_exchange_weak (current, value))
        {
        }
    }

    const char* const keyNames[] { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    const char* const intervalNames[] { "2nd", "3rd", "4th", "5th", "6th", "7th" };

    juce::String describePitch (float hz)
    {
        if (hz <= 0.0f)
            return "--";

        const auto midi = TuningUtils::frequencyToMidiNote (hz);
        const auto nearest = juce::roundToInt (midi);
        const auto cents = juce::roundToInt ((midi - (float) nearest) * 100.0f);

        return juce::MidiMessage::getMidiNoteName (nearest, true, true, 4)
             + "   " + juce::String (hz, 1) + " Hz   "
             + (cents >= 0 ? "+" : "") + juce::String (cents) + " cents";
    }
}

//==============================================================================
MainComponent::MainComponent()
{
    juce::PropertiesFile::Options options;
    options.applicationName = "sax-harmonizer";
    options.folderName = "sax-harmonizer";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);

    titleLabel.setText ("Sax Harmonizer", juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    addAndMakeVisible (titleLabel);

    pitchLabel.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    pitchLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (pitchLabel);

    settingsButton.onClick = [this] { showAudioSettings(); };
    addAndMakeVisible (settingsButton);

    auto& notes = engine.getNoteController();

    // Combo box item IDs below are value + 1 (JUCE reserves ID 0 for "nothing selected")
    for (int pitchClass = 0; pitchClass < 12; ++pitchClass)
        keyBox.addItem (keyNames[pitchClass] + juce::String (" major"), pitchClass + 1);
    keyBox.onChange = [this]
    {
        engine.getNoteController().setKey (keyBox.getSelectedId() - 1);
        updateVoicesLabel (engine.getParameters().detectedFrequency);
    };
    keyBox.setSelectedId (notes.getKey() + 1, juce::dontSendNotification);

    directionBox.addItem ("Above", (int) NoteController::Direction::above + 1);
    directionBox.addItem ("Below", (int) NoteController::Direction::below + 1);
    directionBox.onChange = [this]
    {
        engine.getNoteController().setDirection ((NoteController::Direction) (directionBox.getSelectedId() - 1));
        updateVoicesLabel (engine.getParameters().detectedFrequency);
    };
    directionBox.setSelectedId ((int) notes.getDirection() + 1, juce::dontSendNotification);

    transpositionBox.addItem ("Concert (C)", (int) NoteController::Transposition::concert + 1);
    transpositionBox.addItem ("Bb (soprano)", (int) NoteController::Transposition::bFlat + 1);
    transpositionBox.addItem ("Eb (alto)", (int) NoteController::Transposition::eFlat + 1);
    transpositionBox.onChange = [this]
    {
        const auto transposition = (NoteController::Transposition) (transpositionBox.getSelectedId() - 1);
        engine.getNoteController().setTransposition (transposition);
        updateVoicesLabel (engine.getParameters().detectedFrequency);
    };
    transpositionBox.setSelectedId ((int) notes.getTransposition() + 1, juce::dontSendNotification);

    for (auto [box, label, text] : { std::tuple { &keyBox, &keyLabel, "Key" },
                                     std::tuple { &directionBox, &directionLabel, "Harmony" },
                                     std::tuple { &transpositionBox, &transpositionLabel, "Key written for" } })
    {
        addAndMakeVisible (box);
        label->setText (text, juce::dontSendNotification);
        label->setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (label);
    }

    for (int i = 0; i < (int) intervalButtons.size(); ++i)
    {
        const int interval = NoteController::lowestInterval + i;
        auto& button = intervalButtons[(size_t) i];
        button.setButtonText (intervalNames[i]);
        button.setClickingTogglesState (true);
        button.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff9f1c));
        button.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        button.onClick = [this, interval, &button]
        {
            // Refused (already maxVoices on): undo the toggle
            if (! engine.getNoteController().setIntervalEnabled (interval, button.getToggleState()))
                button.setToggleState (false, juce::dontSendNotification);

            updateIntervalButtons();
            updateVoicesLabel (engine.getParameters().detectedFrequency);
        };
        addAndMakeVisible (button);
    }

    voicesLabel.setFont (juce::FontOptions (16.0f));
    addAndMakeVisible (voicesLabel);

    clearButton.onClick = [this]
    {
        engine.getNoteController().clear();
        updateIntervalButtons();
        updateVoicesLabel (engine.getParameters().detectedFrequency);
    };
    addAndMakeVisible (clearButton);

    logButton.setTooltip ("Write the detected pitch of every audio block to a CSV in your Documents folder");
    logButton.onClick = [this] { if (logStream != nullptr) stopPitchLog(); else startPitchLog(); };
    addAndMakeVisible (logButton);

    recordButton.setTooltip ("Record a stereo WAV to your Documents folder: left = mic input, right = output");
    recordButton.onClick = [this] { if (threadedWriter != nullptr) stopRecording(); else startRecording(); };
    addAndMakeVisible (recordButton);

    auto& parameters = engine.getParameters();
    setUpGainSlider (dryGainSlider, dryGainLabel, "Dry", 0.0, [&parameters] (float g) { parameters.dryGain = g; });
    setUpGainSlider (harmonyGainSlider, harmonyGainLabel, "Harmony", 0.0, [&parameters] (float g) { parameters.harmonyGain = g; });
    setUpGainSlider (masterGainSlider, masterGainLabel, "Master", 0.0, [this] (float g) { masterGain = g; });

    for (auto* label : { &inputMeterLabel, &outputMeterLabel })
        addAndMakeVisible (label);
    inputMeterLabel.setText ("Input", juce::dontSendNotification);
    outputMeterLabel.setText ("Output", juce::dontSendNotification);
    addAndMakeVisible (inputMeter);
    addAndMakeVisible (outputMeter);

    updateVoicesLabel (0.0f);
    pitchLabel.setText (describePitch (0.0f), juce::dontSendNotification);

    setSize (900, 430);

    // Restore the device (mic, speakers, buffer size) chosen last time, if any
    auto savedDeviceState = appProperties.getUserSettings()->getXmlValue (deviceStateKey);

    // Some platforms require permissions to open input channels so request that here
    if (juce::RuntimePermissions::isRequired (juce::RuntimePermissions::recordAudio)
        && ! juce::RuntimePermissions::isGranted (juce::RuntimePermissions::recordAudio))
    {
        juce::RuntimePermissions::request (juce::RuntimePermissions::recordAudio,
                                           [&] (bool granted) { setAudioChannels (granted ? numInputChannels : 0, numOutputChannels); });
    }
    else
    {
        setAudioChannels (numInputChannels, numOutputChannels, savedDeviceState.get());
    }

    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    if (logStream != nullptr)
    {
        engine.getPitchLog().setEnabled (false);
        writePitchLog(); // keep what was recorded, but don't pop up Explorer while quitting
    }
    if (threadedWriter != nullptr)
    {
        const juce::ScopedLock lock (writerLock);
        activeWriter = nullptr;
    }
    threadedWriter.reset(); // finishes writing the WAV
    settingsWindow.deleteAndZero(); // it points at our deviceManager

    if (auto deviceState = deviceManager.createStateXml())
    {
        appProperties.getUserSettings()->setValue (deviceStateKey, deviceState.get());
        appProperties.saveIfNeeded();
    }

    // This shuts down the audio device and clears the audio source.
    shutdownAudio();
}

//==============================================================================
void MainComponent::prepareToPlay (int samplesPerBlockExpected, double sampleRate)
{
    smoothedMasterGain.reset (sampleRate, 0.05); // 50 ms ramps, so slider moves don't click
    smoothedMasterGain.setCurrentAndTargetValue (masterGain);

    engine.prepare (sampleRate, samplesPerBlockExpected);

    // Room for bigger blocks than promised (some drivers vary), so recording never allocates
    currentSampleRate = sampleRate;
    recordBuffer.setSize (2, juce::jmax (samplesPerBlockExpected, 16384));
}

void MainComponent::getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill)
{
    auto& buffer = *bufferToFill.buffer;
    const auto start = bufferToFill.startSample;
    const auto numSamples = bufferToFill.numSamples;

    if (buffer.getNumChannels() == 0)
        return;

    storeMax (inputPeak, buffer.getMagnitude (0, start, numSamples));

    // The engine works in place, so keep a copy of the input for the recording
    const bool recording = activeWriter.load() != nullptr && numSamples <= recordBuffer.getNumSamples();
    if (recording)
        recordBuffer.copyFrom (0, 0, buffer, 0, start, numSamples);

    engine.process (buffer, start, numSamples);

    // Master gain on the engine's mono result (channel 0), ramped to avoid clicks
    smoothedMasterGain.setTargetValue (masterGain);
    const auto gainStart = smoothedMasterGain.getCurrentValue();
    smoothedMasterGain.skip (numSamples);
    buffer.applyGainRamp (0, start, numSamples, gainStart, smoothedMasterGain.getCurrentValue());

    storeMax (outputPeak, buffer.getMagnitude (0, start, numSamples));

    if (recording)
    {
        recordBuffer.copyFrom (1, 0, buffer, 0, start, numSamples);

        // The lock is only ever held briefly (by stopRecording() clearing activeWriter), and
        // write() just copies into the writer's FIFO, so this doesn't block on the disk
        const juce::ScopedLock lock (writerLock);
        if (auto* writer = activeWriter.load())
            writer->write (recordBuffer.getArrayOfReadPointers(), numSamples);
    }

    // Mono -> every output channel
    for (int channel = 1; channel < buffer.getNumChannels(); ++channel)
        buffer.copyFrom (channel, start, buffer, 0, start, numSamples);
}

void MainComponent::releaseResources()
{
    engine.release();
}

//==============================================================================
void MainComponent::timerCallback()
{
    inputMeter.setLevel (inputPeak.exchange (0.0f));
    outputMeter.setLevel (outputPeak.exchange (0.0f));

    const float frequency = engine.getParameters().detectedFrequency;
    pitchLabel.setText (describePitch (frequency), juce::dontSendNotification);
    updateVoicesLabel (frequency);

    if (logStream != nullptr)
    {
        writePitchLog();
        logButton.setButtonText ("Stop log (" + juce::String (logRows) + ")");
    }

    if (threadedWriter != nullptr)
        recordButton.setButtonText ("Stop rec (" + juce::String ((juce::Time::getMillisecondCounter() - recordStartMs) / 1000) + " s)");
}

//==============================================================================
void MainComponent::startRecording()
{
    const auto name = "recording " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".wav";
    recordFile = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("sax-harmonizer").getChildFile (name);
    recordFile.getParentDirectory().createDirectory();

    auto fileStream = std::make_unique<juce::FileOutputStream> (recordFile);
    if (! fileStream->openedOk())
    {
        recordButton.setButtonText ("Rec failed");
        return;
    }

    // 32-bit float, so nothing clips in the file even if the output goes past 0 dBFS
    const auto options = juce::AudioFormatWriterOptions {}
                             .withSampleRate (currentSampleRate)
                             .withNumChannels (2)
                             .withBitsPerSample (32)
                             .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);

    std::unique_ptr<juce::OutputStream> stream = std::move (fileStream);
    auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
    if (writer == nullptr)
    {
        recordButton.setButtonText ("Rec failed");
        return;
    }

    recordThread.startThread();
    threadedWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), recordThread, 32768);
    recordStartMs = juce::Time::getMillisecondCounter();

    const juce::ScopedLock lock (writerLock);
    activeWriter = threadedWriter.get();
}

void MainComponent::stopRecording()
{
    {
        const juce::ScopedLock lock (writerLock);
        activeWriter = nullptr; // after this, the audio thread no longer touches the writer
    }

    threadedWriter.reset(); // flushes the FIFO and finishes the WAV header
    recordButton.setButtonText ("Record");
    recordFile.revealToUser();
}

//==============================================================================
void MainComponent::startPitchLog()
{
    const auto name = "pitch log " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".csv";
    logFile = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("sax-harmonizer").getChildFile (name);
    logFile.getParentDirectory().createDirectory();

    logStream = std::make_unique<juce::FileOutputStream> (logFile);
    if (! logStream->openedOk())
    {
        logStream.reset();
        logButton.setButtonText ("Log failed");
        return;
    }

    const auto& notes = engine.getNoteController();
    *logStream << "# key (written) " << keyNames[notes.getKey()] << " major, concert key " << keyNames[notes.getConcertKey()]
               << ", " << transpositionBox.getText() << ", harmony " << directionBox.getText() << "\n"
               << "time_s,input_rms_db,frequency_hz,midi_note,note,cents,num_voices";
    for (int voice = 1; voice <= NoteController::maxVoices; ++voice)
        *logStream << ",shift_" << voice;
    *logStream << "\n";

    logRows = 0;
    engine.getPitchLog().drain ([] (const PitchLog::Entry&) {}); // throw away anything left from an earlier log
    engine.getPitchLog().setEnabled (true);
    logButton.setButtonText ("Stop log (0)");
}

void MainComponent::stopPitchLog()
{
    engine.getPitchLog().setEnabled (false);
    writePitchLog();

    if (engine.getPitchLog().getNumDropped() > 0)
        *logStream << "# " << engine.getPitchLog().getNumDropped() << " blocks dropped (GUI fell behind)\n";

    logStream.reset(); // flushes and closes the file
    logButton.setButtonText ("Log pitch");
    logFile.revealToUser(); // open Explorer with the file selected
}

void MainComponent::writePitchLog()
{
    engine.getPitchLog().drain ([this] (const PitchLog::Entry& entry)
    {
        auto& out = *logStream;
        out << juce::String (entry.timeSeconds, 4) << "," << juce::String (entry.inputRmsDb, 1) << ",";

        if (entry.frequency > 0.0f)
        {
            const auto midi = TuningUtils::frequencyToMidiNote (entry.frequency);
            const auto nearest = juce::roundToInt (midi);
            out << juce::String (entry.frequency, 2) << "," << juce::String (midi, 3) << ","
                << juce::MidiMessage::getMidiNoteName (nearest, true, true, 4) << ","
                << juce::String ((midi - (float) nearest) * 100.0f, 1);
        }
        else
        {
            out << "0,,,"; // nothing detected
        }

        out << "," << entry.numVoices;
        for (int voice = 0; voice < NoteController::maxVoices; ++voice)
        {
            out << ",";
            if (voice < entry.numVoices)
                out << juce::String (entry.shifts[(size_t) voice], 0);
        }
        out << "\n";
        ++logRows;
    });

    logStream->flush(); // so the file is readable while still recording
}

void MainComponent::updateVoicesLabel (float inputFrequency)
{
    const auto& notes = engine.getNoteController();
    const int numVoices = notes.getNumActiveVoices();

    juce::String text;
    text << "Harmony voices " << numVoices << "/" << NoteController::maxVoices << ":  ";

    if (numVoices == 0)
        text << "none (click an interval to add)";

    for (int voice = 0; voice < numVoices; ++voice)
    {
        text << (voice > 0 ? ",   " : "") << intervalNames[notes.getIntervalFor (voice) - NoteController::lowestInterval];

        // The quality (major/minor) depends on the input note, so only show it with a detected note
        if (inputFrequency > 0.0f)
        {
            const int shift = juce::roundToInt (notes.getSemitoneShiftFor (voice, inputFrequency));
            const int inputNote = juce::roundToInt (TuningUtils::frequencyToMidiNote (inputFrequency));
            text << " " << TuningUtils::getIntervalName (shift) << " " << (shift > 0 ? "+" : "") << shift
                 << " = " << juce::MidiMessage::getMidiNoteName (inputNote + shift, true, true, 4);
        }
    }

    voicesLabel.setText (text, juce::dontSendNotification);
}

void MainComponent::updateIntervalButtons()
{
    const auto& notes = engine.getNoteController();
    const bool full = notes.getNumActiveVoices() >= NoteController::maxVoices;

    for (int i = 0; i < (int) intervalButtons.size(); ++i)
    {
        auto& button = intervalButtons[(size_t) i];
        const bool on = notes.isIntervalEnabled (NoteController::lowestInterval + i);
        button.setToggleState (on, juce::dontSendNotification);
        button.setEnabled (on || ! full); // can always turn one off; can't add a 5th voice
    }
}

void MainComponent::setUpGainSlider (juce::Slider& slider, juce::Label& label, const juce::String& name,
                                     double initialDb, std::function<void (float)> onGainChange)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
    slider.setRange (minGainDb, 6.0, 0.1);
    slider.textFromValueFunction = [] (double db)
    {
        return db <= minGainDb ? juce::String ("-inf dB") : juce::String (db, 1) + " dB";
    };
    slider.onValueChange = [&slider, onGainChange]
    {
        onGainChange (juce::Decibels::decibelsToGain ((float) slider.getValue(), minGainDb));
    };
    slider.setDoubleClickReturnValue (true, initialDb);
    slider.setValue (initialDb, juce::sendNotificationSync);
    slider.updateText(); // apply textFromValueFunction to the current value
    addAndMakeVisible (slider);

    label.setText (name, juce::dontSendNotification);
    label.attachToComponent (&slider, true);
}

void MainComponent::showAudioSettings()
{
    if (settingsWindow != nullptr)
    {
        settingsWindow->toFront (true);
        return;
    }

    // Exactly one input channel (the mic) and a stereo output pair
    auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (deviceManager,
                                                                          numInputChannels, numInputChannels,
                                                                          numOutputChannels, numOutputChannels,
                                                                          false, false, true, false);
    selector->setSize (520, 420);

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (selector.release());
    options.dialogTitle = "Audio Settings";
    options.dialogBackgroundColour = getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = false;
    settingsWindow = options.launchAsync();
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    // (Our component is opaque, so we must completely fill the background with a solid colour)
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto top = area.removeFromTop (44);
    settingsButton.setBounds (top.removeFromRight (150).withSizeKeepingCentre (150, 30));
    titleLabel.setBounds (top.removeFromLeft (220));
    pitchLabel.setBounds (top);

    area.removeFromTop (8);
    auto settingsRow = area.removeFromTop (28);
    for (auto [box, label, labelWidth] : { std::tuple { &keyBox, &keyLabel, 40 },
                                           std::tuple { &directionBox, &directionLabel, 80 },
                                           std::tuple { &transpositionBox, &transpositionLabel, 120 } })
    {
        label->setBounds (settingsRow.removeFromLeft (labelWidth));
        settingsRow.removeFromLeft (6);
        box->setBounds (settingsRow.removeFromLeft (140));
        settingsRow.removeFromLeft (16);
    }

    area.removeFromTop (12);
    auto intervalRow = area.removeFromTop (70);
    const int buttonWidth = intervalRow.getWidth() / (int) intervalButtons.size();
    for (auto& button : intervalButtons)
        button.setBounds (intervalRow.removeFromLeft (buttonWidth).reduced (4, 0));

    area.removeFromTop (8);
    auto voicesRow = area.removeFromTop (30);
    recordButton.setBounds (voicesRow.removeFromRight (110));
    voicesRow.removeFromRight (8);
    logButton.setBounds (voicesRow.removeFromRight (120));
    voicesRow.removeFromRight (8);
    clearButton.setBounds (voicesRow.removeFromRight (80));
    voicesLabel.setBounds (voicesRow);

    area.removeFromTop (16);
    auto meters = area.removeFromRight (area.getWidth() / 2 - 20);
    auto sliders = area;

    constexpr int labelWidth = 70;
    for (auto* slider : { &dryGainSlider, &harmonyGainSlider, &masterGainSlider })
    {
        slider->setBounds (sliders.removeFromTop (32).withTrimmedLeft (labelWidth));
        sliders.removeFromTop (8);
    }

    for (auto [meter, label] : { std::pair { &inputMeter, &inputMeterLabel },
                                 std::pair { &outputMeter, &outputMeterLabel } })
    {
        auto row = meters.removeFromTop (32);
        label->setBounds (row.removeFromLeft (labelWidth));
        meter->setBounds (row.reduced (0, 8));
        meters.removeFromTop (8);
    }
}
