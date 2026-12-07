#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>

#include "NoteSet.h"
#include "SamplePlayer.h"

//==============================================================================
/**
    A small built-in synth for hearing the transcribed MIDI: a soft, slightly
    bell-like electric-piano tone, 24 voices.

    Real-time safe: fixed voices, a pre-built wavetable, no allocation or locks.
*/
class PreviewSynth
{
public:
    PreviewSynth();

    void prepare (double sampleRate) noexcept;

    // Audio thread
    void noteOn (int pitch, float velocity) noexcept;
    void noteOff (int pitch) noexcept;
    void allNotesOff() noexcept;

    /** ADDS the synth's sound to `output` (all channels), scaled by `gain`. */
    void render (juce::AudioBuffer<float>& output, int startSample, int numSamples, float gainStart, float gainEnd) noexcept;

private:
    struct Voice
    {
        int    pitch = -1;          // -1 = free
        bool   released = false;
        double phase = 0.0, increment = 0.0;   // in wavetable cycles
        float  level = 0.0f;        // envelope value
        float  velocityGain = 0.0f;
        int    age = 0;             // samples since note-on (for voice stealing / decay)
    };

    float nextEnvelope (Voice& v) noexcept;

    static constexpr int numVoices = 24;
    static constexpr int tableSize = 2048;

    std::array<Voice, numVoices> voices {};
    std::array<float, tableSize + 1> wavetable {};
    double sampleRate = 44100.0;

    // Envelope coefficients (per sample), set in prepare()
    float attackStep = 0.0f, decayCoeff = 0.0f, releaseCoeff = 0.0f;
    static constexpr float sustainLevel = 0.30f;
};

//==============================================================================
/**
    Plays a NoteSet in sync with SamplePlayer's transport: for every stretch of
    the sample played in a block it finds the notes that start or end there,
    sends them to the preview synth and (optionally) to the host as MIDI.

    Audio thread only (except setVolume / setSendToHost).
*/
class MidiPreview
{
public:
    /** Called from prepareToPlay (may allocate). */
    void prepare (double hostSampleRate, int maximumBlockSize);

    void setVolume (float newVolume) noexcept    { volumeTarget.store (newVolume); }
    void setSendToHost (bool shouldSend) noexcept { sendToHost.store (shouldSend); }
    bool isSendingToHost() const noexcept         { return sendToHost.load(); }

    /** Call after SamplePlayer::render() for the same block.
        `notes` may be nullptr. `sampleRate` is the loaded sample's own rate.
        ADDS the synth to `output` and appends MIDI to `hostMidi` if enabled. */
    void process (const SamplePlayer& player, const NoteSet* notes, double sampleRate,
                  juce::AudioBuffer<float>& output, juce::MidiBuffer& hostMidi) noexcept;

private:
    void noteOff (int pitch, int sampleOffset) noexcept;
    void allNotesOff (int sampleOffset) noexcept;

    PreviewSynth synth;
    juce::MidiBuffer blockEvents;            // this block's events, capacity reserved in prepare()
    std::array<bool, 128> active {};         // notes currently on
    const NoteSet* lastNotes = nullptr;

    std::atomic<float> volumeTarget { 0.0f };
    std::atomic<bool>  sendToHost   { true };
    float volume = 0.0f;
    bool  wasSendingToHost = true;
};
