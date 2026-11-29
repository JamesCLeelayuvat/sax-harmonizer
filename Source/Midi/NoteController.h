#pragma once

#include <atomic>
#include <cstdint>

//==============================================================================
/*
    Decides which interval each harmony voice plays.

    Diatonic mode: you pick a major key, a direction (above / below) and up to
    maxVoices interval numbers (2nd .. 7th). Each voice's quality (major or
    minor, perfect or augmented/diminished) is chosen so the harmony note lands
    inside the key. In C major, a 3rd above E is G (minor 3rd, +3), a 3rd above
    F is A (major 3rd, +4).

    That means the shift depends on the input note's pitch class, so it uses the
    detected pitch. Only the pitch class matters, so octave errors in the
    detector don't change the shift.

    The key is the *written* key for the selected transposition: with Eb (alto)
    selected, "C major" means the alto player's C major, which sounds as Eb
    major. The detected pitch is concert, so it's compared to the concert key.

    Everything is atomic, so the GUI and the audio thread can both use it
    without locks. Voices are numbered in ascending interval order: with a 3rd
    and a 5th selected, voice 0 plays the 3rd and voice 1 the 5th.
*/
class NoteController
{
public:
    static constexpr int lowestInterval = 2;  // 2nd
    static constexpr int highestInterval = 7; // 7th
    static constexpr int maxVoices = 4;

    enum class Transposition
    {
        concert, // written = sounding
        bFlat,   // soprano sax: sounds a major 2nd lower
        eFlat    // alto sax: sounds a major 6th lower
    };

    enum class Direction
    {
        above,
        below
    };

    // Semitones from written to concert pitch (0, -2 or -9)
    static int getConcertOffset(Transposition transposition);

    // True if MIDI note `note` is in the major key whose tonic is pitch class
    // `keyPitchClass` (0 = C, 1 = Db, ... 11 = B)
    static bool isInMajorKey(int note, int keyPitchClass);

    // Semitones (signed) for a diatonic `interval` (2..7) from MIDI note
    // `inputNote`, picking the size that lands in the (concert) key. If neither
    // size does (the input itself is outside the key) or inputNote < 0 (no
    // pitch yet), returns the major / perfect size.
    static int getDiatonicShift(int interval, int inputNote, int concertKeyPitchClass, Direction direction);

    // GUI thread. Returns false (and changes nothing) if the interval is out of
    // range or enabling it would exceed maxVoices.
    bool setIntervalEnabled(int interval, bool enabled);
    bool isIntervalEnabled(int interval) const;
    void clear();

    // Any thread
    void setKey(int writtenKeyPitchClass); // 0 = C .. 11 = B
    int getKey() const;                    // written key
    int getConcertKey() const;             // written key + transposition
    void setDirection(Direction newDirection);
    Direction getDirection() const;
    void setTransposition(Transposition newTransposition);
    Transposition getTransposition() const;
    int getNumActiveVoices() const;

    // Interval number (2..7) for voice `voiceIndex`, or 0 for an inactive voice
    int getIntervalFor(int voiceIndex) const;

    // Semitones to shift the input by for voice `voiceIndex`, given the input
    // (concert) frequency in Hz (<= 0 = unknown). Returns 0 for an inactive voice.
    float getSemitoneShiftFor(int voiceIndex, float inputFrequency) const;

private:
    static bool isInRange(int interval);
    static std::uint32_t bitFor(int interval);

    std::atomic<std::uint32_t> enabledMask{0}; // bit i = interval lowestInterval + i
    std::atomic<int> key{0};                   // written tonic pitch class, 0 = C
    std::atomic<Direction> direction{Direction::above};
    std::atomic<Transposition> transposition{Transposition::concert};
};
