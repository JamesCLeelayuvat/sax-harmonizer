#include "NoteController.h"
#include "../Utils/TuningUtils.h"
#include <cmath>
#include <initializer_list>

namespace
{
    int countBits(std::uint32_t mask)
    {
        int count = 0;
        for (; mask != 0; mask &= mask - 1) // clears the lowest set bit each time
            ++count;
        return count;
    }

    // Always 0..11, also for negative numbers (C++'s % keeps the sign)
    int pitchClassOf(int note)
    {
        return ((note % 12) + 12) % 12;
    }

    // The two sizes (in semitones) each interval number can have, preferred one
    // first: major for 2nds, 3rds, 6ths and 7ths; perfect for 4ths and 5ths
    // (the alternative being the augmented 4th / diminished 5th, both 6).
    struct IntervalSizes
    {
        int preferred, alternative;
    };

    constexpr IntervalSizes intervalSizes[] = {
        {2, 1},   // 2nd: M2 / m2
        {4, 3},   // 3rd: M3 / m3
        {5, 6},   // 4th: P4 / A4
        {7, 6},   // 5th: P5 / d5
        {9, 8},   // 6th: M6 / m6
        {11, 10}, // 7th: M7 / m7
    };
}

int NoteController::getConcertOffset(Transposition transposition)
{
    switch (transposition)
    {
    case Transposition::bFlat:
        return -2;
    case Transposition::eFlat:
        return -9;
    case Transposition::concert:
        break;
    }

    return 0;
}

bool NoteController::isInMajorKey(int note, int keyPitchClass)
{
    // Scale degrees of a major scale, in semitones above the tonic: 0 2 4 5 7 9 11
    constexpr std::uint32_t majorScaleMask = (1u << 0) | (1u << 2) | (1u << 4) | (1u << 5)
                                           | (1u << 7) | (1u << 9) | (1u << 11);

    return (majorScaleMask & (1u << pitchClassOf(note - keyPitchClass))) != 0;
}

int NoteController::getDiatonicShift(int interval, int inputNote, int concertKeyPitchClass, Direction direction)
{
    if (!isInRange(interval))
        return 0;

    const auto sizes = intervalSizes[interval - lowestInterval];
    const int sign = direction == Direction::above ? 1 : -1;

    if (inputNote >= 0)
        for (const int size : {sizes.preferred, sizes.alternative}) // braces = std::initializer_list
            if (isInMajorKey(inputNote + sign * size, concertKeyPitchClass))
                return sign * size;

    return sign * sizes.preferred;
}

bool NoteController::isInRange(int interval)
{
    return interval >= lowestInterval && interval <= highestInterval;
}

std::uint32_t NoteController::bitFor(int interval)
{
    return std::uint32_t{1} << (interval - lowestInterval);
}

bool NoteController::setIntervalEnabled(int interval, bool enabled)
{
    if (!isInRange(interval))
        return false;

    const auto mask = enabledMask.load();

    if (enabled)
    {
        if ((mask & bitFor(interval)) == 0 && countBits(mask) >= maxVoices)
            return false;

        enabledMask = mask | bitFor(interval);
    }
    else
    {
        enabledMask = mask & ~bitFor(interval);
    }

    return true;
}

bool NoteController::isIntervalEnabled(int interval) const
{
    return isInRange(interval) && (enabledMask.load() & bitFor(interval)) != 0;
}

void NoteController::clear()
{
    enabledMask = 0;
}

void NoteController::setKey(int writtenKeyPitchClass)
{
    key = pitchClassOf(writtenKeyPitchClass);
}

int NoteController::getKey() const
{
    return key.load();
}

int NoteController::getConcertKey() const
{
    return pitchClassOf(getKey() + getConcertOffset(getTransposition()));
}

void NoteController::setDirection(Direction newDirection)
{
    direction = newDirection;
}

NoteController::Direction NoteController::getDirection() const
{
    return direction.load();
}

void NoteController::setTransposition(Transposition newTransposition)
{
    transposition = newTransposition;
}

NoteController::Transposition NoteController::getTransposition() const
{
    return transposition.load();
}

int NoteController::getNumActiveVoices() const
{
    return countBits(enabledMask.load());
}

int NoteController::getIntervalFor(int voiceIndex) const
{
    const auto mask = enabledMask.load();
    int voice = 0;

    for (int interval = lowestInterval; interval <= highestInterval; ++interval)
    {
        if ((mask & bitFor(interval)) == 0)
            continue;

        if (voice == voiceIndex)
            return interval;

        ++voice;
    }

    return 0;
}

float NoteController::getSemitoneShiftFor(int voiceIndex, float inputFrequency) const
{
    const int interval = getIntervalFor(voiceIndex);
    if (interval == 0)
        return 0.0f;

    const int inputNote = inputFrequency > 0.0f
                              ? (int)std::lround(TuningUtils::frequencyToMidiNote(inputFrequency))
                              : -1;

    return (float)getDiatonicShift(interval, inputNote, getConcertKey(), getDirection());
}
